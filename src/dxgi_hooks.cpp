#include "dxgi_hooks.h"
#include "ludex_dx12/config.h"
#include "ludex_dx12/log.h"
#include "vtable.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <windows.h>
#include <immintrin.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <mutex>

namespace ldx {
namespace {

using Clock = std::chrono::steady_clock;

// Vtable slots, verified against Windows SDK 10.0.26100 dxgi.h / dxgi1_2.h.
// IUnknown = 0..2, IDXGIObject = 3..6, IDXGIDeviceSubObject = 7.
constexpr int kFactoryCreateSwapChain = 10;                // IDXGIFactory
constexpr int kFactoryCreateSwapChainForHwnd = 15;         // IDXGIFactory2
constexpr int kFactoryCreateSwapChainForComposition = 24;  // IDXGIFactory2
constexpr int kSwapChainPresent = 8;                       // IDXGISwapChain
constexpr int kSwapChainPresent1 = 22;                     // IDXGISwapChain1
constexpr int kSwapChainSetMaximumFrameLatency = 31;       // IDXGISwapChain2

using CreateFactoryFn = HRESULT(STDMETHODCALLTYPE*)(REFIID, void**);
using CreateFactory2Fn = HRESULT(STDMETHODCALLTYPE*)(UINT, REFIID, void**);
using CreateSwapChainFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*,
                                                      IDXGISwapChain**);
using CreateSwapChainForHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND,
                                                             const DXGI_SWAP_CHAIN_DESC1*,
                                                             const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*,
                                                             IDXGIOutput*, IDXGISwapChain1**);
using CreateSwapChainForCompositionFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*,
                                                                    const DXGI_SWAP_CHAIN_DESC1*,
                                                                    IDXGIOutput*, IDXGISwapChain1**);
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using SetLatencyFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain2*, UINT);

CreateFactoryFn g_realCreateFactory = nullptr;
CreateFactoryFn g_realCreateFactory1 = nullptr;
CreateFactory2Fn g_realCreateFactory2 = nullptr;

void EnsureInit() {
    static std::once_flag once;
    std::call_once(once, [] {
        GetConfig(); // loads the ini on first use and logs it
        Log("ludex-dx12 dxgi proxy attached (pid %lu)", static_cast<unsigned long>(GetCurrentProcessId()));
    });
}

// ---------------------------------------------------------------------------
// Waiting helpers
// ---------------------------------------------------------------------------

HANDLE GetWaitTimer() {
    static HANDLE timer =
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    static bool warned = false;
    if (!timer && !warned) {
        warned = true;
        Log("high-resolution waitable timer unavailable, waits fall back to Sleep()");
    }
    return timer;
}

void TimerSleepUs(LONGLONG us) {
    if (us <= 0) return;
    HANDLE timer = GetWaitTimer();
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(us * 10); // relative time in 100 ns units
        if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(timer, INFINITE);
            return;
        }
    }
    Sleep(static_cast<DWORD>((us + 999) / 1000));
}

// Waits until `target`. Sleeps with a high-resolution timer while far away,
// yields briefly, then busy-spins for the last `spin_us` microseconds.
// Returns how late the wake-up was, in microseconds (0 = on time or early).
double WaitUntil(Clock::time_point target, int spin_us) {
    for (;;) {
        const auto now = Clock::now();
        if (now >= target) {
            const double late_us = std::chrono::duration<double, std::micro>(now - target).count();
            return late_us > 0.0 ? late_us : 0.0;
        }
        const auto remaining_us =
            std::chrono::duration_cast<std::chrono::microseconds>(target - now).count();
        if (remaining_us > spin_us + 200) {
            TimerSleepUs(remaining_us - spin_us - 100);
        } else if (remaining_us > spin_us) {
            SwitchToThread();
        } else {
            _mm_pause();
        }
    }
}

enum class FenceWait { Ready, Timeout };

// Polls the fence. No events are used, so a stale signal can never leak into
// the next frame. Gives up after `timeout_ms` and never blocks the game.
FenceWait WaitFence(ID3D12Fence* fence, UINT64 value, int timeout_ms, int spin_us) {
    const auto start = Clock::now();
    const auto spin_end = start + std::chrono::microseconds(spin_us);
    const auto hard_end = start + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        if (fence->GetCompletedValue() >= value) return FenceWait::Ready;
        const auto now = Clock::now();
        if (now >= hard_end) return FenceWait::Timeout;
        if (now >= spin_end) TimerSleepUs(100);
        else _mm_pause();
    }
}

// ---------------------------------------------------------------------------
// Swapchain and factory hooks
// ---------------------------------------------------------------------------

bool EnsurePacing(ObjectState* state, IDXGISwapChain* swapchain) {
    if (state->pacing_ready) return true;
    if (state->pacing_failed || !state->queue) return false;

    ID3D12Device* device = nullptr;
    if (FAILED(state->queue->GetDevice(IID_PPV_ARGS(&device))) || !device) {
        state->pacing_failed = true;
        Log("swapchain %p: queue GetDevice failed, pacing off", static_cast<void*>(swapchain));
        return false;
    }
    ID3D12Fence* fence = nullptr;
    const HRESULT hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    device->Release();
    if (FAILED(hr) || !fence) {
        state->pacing_failed = true;
        Log("swapchain %p: CreateFence failed (0x%08lX), pacing off", static_cast<void*>(swapchain),
            static_cast<unsigned long>(hr));
        return false;
    }
    state->fence = fence;
    state->fence_value = 0;
    state->pacing_ready = true;
    Log("swapchain %p: pacing ready (queue %p)", static_cast<void*>(swapchain), static_cast<void*>(state->queue));
    return true;
}

// Frame cap in use: explicit fps_cap, else display refresh - margin when
// auto_fps_cap is on, else 0 (off).
double EffectiveFpsCap(const Config& cfg, const ObjectState* state) {
    if (cfg.fps_cap > 0) return static_cast<double>(cfg.fps_cap);
    if (cfg.auto_fps_cap && state->refresh_hz > 0.0) {
        const int cap = static_cast<int>(std::lround(state->refresh_hz)) - cfg.auto_fps_cap_margin;
        if (cap >= 20) return static_cast<double>(cap);
    }
    return 0.0;
}

// Cap of the adaptive spin: spin_max_us, and never more than 5% of the real
// frame period, so a high frame rate does not burn CPU in the spin tail.
// Never below the fixed base spin_us.
constexpr double kAdaptiveSpinFrameFraction = 0.05;
int AdaptiveSpinCapUs(const Config& cfg, const ObjectState* state) {
    int cap = std::max(0, cfg.spin_max_us);
    if (state->ema_frame_ms > 0.0) {
        const int period_us = static_cast<int>(state->ema_frame_ms * 1000.0);
        cap = std::min(cap, static_cast<int>(period_us * kAdaptiveSpinFrameFraction));
    }
    return std::max(cap, std::max(0, cfg.spin_us));
}

// Latency work done before handing the frame to DXGI.
void PaceFrame(ObjectState* state, IDXGISwapChain* swapchain) {
    const Config& cfg = GetConfig();
    if (!cfg.enabled || !EnsurePacing(state, swapchain)) return;

    if (cfg.boost_present_thread && !state->thread_boosted) {
        if (SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST)) {
            state->thread_boosted = true;
            Log("swapchain %p: presenting thread boosted to THREAD_PRIORITY_HIGHEST",
                static_cast<void*>(swapchain));
        }
    }

    // 1) Frame limiter: spaces presents to steady the frame time (1% lows).
    const double cap = EffectiveFpsCap(cfg, state);
    if (cap > 0.0) {
        const auto period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(1.0 / cap));
        const auto now = Clock::now();
        if (state->next_present.time_since_epoch().count() == 0) {
            state->next_present = now;
        } else {
            state->next_present += period;
            // After a long stall, resync instead of bursting frames.
            if (state->next_present + period < now) state->next_present = now;
        }
        if (state->current_spin_us <= 0) state->current_spin_us = std::max(0, cfg.spin_us);
        if (cfg.adaptive_spin) {
            // A smaller cap (e.g. after a jump to a higher frame rate) applies at once.
            const int spin_cap = AdaptiveSpinCapUs(cfg, state);
            state->current_spin_us =
                std::clamp(state->current_spin_us, std::min(std::max(0, cfg.spin_us), spin_cap), spin_cap);
        }
        const int spin = state->current_spin_us;
        const double late_us = WaitUntil(state->next_present, spin);

        // Adaptive spin: when the timer wakes up late, grow the busy-spin window
        // (up to the cap) so the next frames land on time. When wakes are clean,
        // decay slowly back to the configured spin_us.
        if (cfg.adaptive_spin) {
            const int spin_cap = AdaptiveSpinCapUs(cfg, state);
            if (late_us > 300.0) state->current_spin_us = std::min(spin_cap, spin + 100);
            else if (late_us < 80.0) state->current_spin_us = std::max(std::max(0, cfg.spin_us), spin - 25);
        }
    }

    // 2) In-flight limit: waits for an older frame so the CPU never runs more
    //    than `max_frames_in_flight` frames ahead of the GPU.
    if (cfg.max_frames_in_flight > 0) {
        const UINT64 value = ++state->fence_value;
        if (SUCCEEDED(state->queue->Signal(state->fence, value))) {
            UINT64 target = 0;
            if (value + 1 > static_cast<UINT64>(cfg.max_frames_in_flight))
                target = value + 1 - static_cast<UINT64>(cfg.max_frames_in_flight);
            if (target > 0) {
                const FenceWait result = WaitFence(state->fence, target, cfg.fence_timeout_ms, cfg.spin_us);
                if (result == FenceWait::Timeout && state->fence_timeouts++ == 0) {
                    Log("swapchain %p: fence wait timeout after %d ms (frame %llu), continuing without wait",
                        static_cast<void*>(swapchain), cfg.fence_timeout_ms,
                        static_cast<unsigned long long>(value));
                }
            }
        }
    }
}

// Hitch threshold in ms: explicit value, else 1.5x the real frame period
// (measured, not the cap), else 25 ms when no frame has been measured yet.
double HitchThresholdMs(const Config& cfg, double frame_period_ms) {
    if (cfg.hitch_ms > 0) return static_cast<double>(cfg.hitch_ms);
    if (frame_period_ms > 0.0) return std::max(1.0, 1.5 * frame_period_ms);
    return 25.0;
}

// Frame time at percentile p (0..1) from the 0.25 ms histogram.
double PercentileMs(const ObjectState* state, double p) {
    if (state->stat_frames == 0) return 0.0;
    const UINT64 need = static_cast<UINT64>(std::ceil(p * static_cast<double>(state->stat_frames)));
    UINT64 cum = 0;
    for (int i = 0; i < kHistBuckets; ++i) {
        cum += state->hist_buckets[i];
        if (cum >= need) return (static_cast<double>(i) + 0.5) * kHistBucketMs;
    }
    return state->stat_max_ms;
}

// Measures the time between presents and logs one summary line per window.
// Runs on every frame, also when pacing is off: it is the built-in way to
// compare hitch counts before and after enabling the latency options.
void RecordPresentStats(ObjectState* state, IDXGISwapChain* swapchain) {
    const Config& cfg = GetConfig();
    const auto now = Clock::now();
    if (state->last_present.time_since_epoch().count() == 0) {
        state->last_present = now;
        state->stats_window_start = now;
        return;
    }
    const double dt_ms = std::chrono::duration<double, std::milli>(now - state->last_present).count();
    state->last_present = now;

    // Real frame period estimate: EMA of the measured intervals. Outliers
    // (hitches) do not move it, so a stall cannot hide the next one.
    constexpr double kPeriodEmaAlpha = 0.05;
    const double prior_period_ms = state->ema_frame_ms;
    if (state->ema_frame_ms <= 0.0) state->ema_frame_ms = dt_ms;
    else if (dt_ms <= 2.5 * state->ema_frame_ms)
        state->ema_frame_ms += kPeriodEmaAlpha * (dt_ms - state->ema_frame_ms);

    state->stat_frames++;
    state->stat_sum_ms += dt_ms;
    state->stat_sum_sq_ms += dt_ms * dt_ms;
    if (dt_ms > state->stat_max_ms) state->stat_max_ms = dt_ms;
    const int bucket = std::clamp(static_cast<int>(dt_ms / kHistBucketMs), 0, kHistBuckets - 1);
    state->hist_buckets[bucket]++;
    const double frame_threshold = HitchThresholdMs(cfg, prior_period_ms > 0.0 ? prior_period_ms : dt_ms);
    if (dt_ms > frame_threshold) state->stat_hitches++;

    if (cfg.stats_interval_s <= 0) return;
    const double window_s = std::chrono::duration<double>(now - state->stats_window_start).count();
    if (window_s < static_cast<double>(cfg.stats_interval_s)) return;

    const double frames = static_cast<double>(state->stat_frames);
    const double avg = state->stat_sum_ms / frames;
    const double variance = std::max(0.0, state->stat_sum_sq_ms / frames - avg * avg);
    const double sd = std::sqrt(variance);
    const double hitch_pct = 100.0 * static_cast<double>(state->stat_hitches) / frames;
    const double p99 = PercentileMs(state, 0.99);
    const double p999 = PercentileMs(state, 0.999);
    // Threshold shown in the line: the auto value for the real period of this window.
    const double cap = EffectiveFpsCap(cfg, state);
    const double threshold = HitchThresholdMs(cfg, avg);
    Log("stats swapchain %p: window=%.1fs frames=%llu avg=%.2fms sd=%.2fms p99=%.2fms p999=%.2fms "
        "max=%.2fms hitch>%.1fms=%llu (%.2f%%) cap=%.1ffps spin=%dus",
        static_cast<void*>(swapchain), window_s, static_cast<unsigned long long>(state->stat_frames), avg, sd,
        p99, p999, state->stat_max_ms, threshold, static_cast<unsigned long long>(state->stat_hitches), hitch_pct,
        cap, state->current_spin_us > 0 ? state->current_spin_us : cfg.spin_us);

    state->stats_window_start = now;
    state->stat_frames = 0;
    state->stat_hitches = 0;
    state->stat_sum_ms = 0.0;
    state->stat_sum_sq_ms = 0.0;
    state->stat_max_ms = 0.0;
    std::fill(std::begin(state->hist_buckets), std::end(state->hist_buckets), 0u);
}

HRESULT STDMETHODCALLTYPE Hook_SetMaximumFrameLatency(IDXGISwapChain2* self, UINT max_latency) {
    ObjectState* state = FindObject(self);
    auto original = reinterpret_cast<SetLatencyFn>(RealMethod(state, kSwapChainSetMaximumFrameLatency));
    if (!state || !original) return E_FAIL;
    const Config& cfg = GetConfig();
    UINT value = max_latency;
    if (cfg.enabled && cfg.clamp_swapchain_latency && value > 1) value = 1;
    return original(self, value);
}

// Applies the present overrides before the real Present call.
void AdjustPresent(const Config& cfg, UINT& sync_interval, UINT& flags) {
    if (!cfg.enabled) return;
    // Flags follow the sync interval requested by the game, then the override applies.
    if (cfg.force_tearing && sync_interval == 0) flags |= DXGI_PRESENT_ALLOW_TEARING;
    if (cfg.present_sync_interval >= 0) sync_interval = static_cast<UINT>(cfg.present_sync_interval);
}

HRESULT STDMETHODCALLTYPE Hook_Present(IDXGISwapChain* self, UINT sync_interval, UINT flags) {
    ObjectState* state = FindObject(self);
    auto original = reinterpret_cast<PresentFn>(RealMethod(state, kSwapChainPresent));
    if (!original) return E_FAIL;
    PaceFrame(state, self);
    RecordPresentStats(state, self);
    AdjustPresent(GetConfig(), sync_interval, flags);
    return original(self, sync_interval, flags);
}

HRESULT STDMETHODCALLTYPE Hook_Present1(IDXGISwapChain1* self, UINT sync_interval, UINT flags,
                                        const DXGI_PRESENT_PARAMETERS* params) {
    ObjectState* state = FindObject(self);
    auto original = reinterpret_cast<Present1Fn>(RealMethod(state, kSwapChainPresent1));
    if (!original) return E_FAIL;
    PaceFrame(state, self);
    RecordPresentStats(state, self);
    AdjustPresent(GetConfig(), sync_interval, flags);
    return original(self, sync_interval, flags, params);
}

// Current refresh of the monitor that shows the swapchain. 0 = unknown.
double QueryRefreshHz(IDXGISwapChain* swapchain) {
    IDXGIOutput* output = nullptr;
    if (FAILED(swapchain->GetContainingOutput(&output)) || !output) return 0.0;
    double hz = 0.0;
    DXGI_OUTPUT_DESC od{};
    if (SUCCEEDED(output->GetDesc(&od))) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(od.DeviceName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
            hz = static_cast<double>(dm.dmDisplayFrequency);
        }
    }
    output->Release();
    return hz;
}

void HookSwapChain(IUnknown* device, void** ppSwapChain) {
    if (!ppSwapChain || !*ppSwapChain || !GetConfig().enabled) return;
    void* swapchain = *ppSwapChain;
    if (FindObject(swapchain)) return;

    ObjectState* state = RegisterHookedObject(
        swapchain,
        {{kSwapChainPresent, reinterpret_cast<void*>(&Hook_Present)},
         {kSwapChainPresent1, reinterpret_cast<void*>(&Hook_Present1)},
         {kSwapChainSetMaximumFrameLatency, reinterpret_cast<void*>(&Hook_SetMaximumFrameLatency)}},
        256);
    if (!state) {
        Log("swapchain %p: NOT hooked", swapchain);
        return;
    }

    // Display refresh at creation time: feeds auto_fps_cap when fps_cap is 0.
    state->refresh_hz = QueryRefreshHz(static_cast<IDXGISwapChain*>(swapchain));
    if (state->refresh_hz > 0.0) Log("swapchain %p: display %.2f Hz", swapchain, state->refresh_hz);
    else Log("swapchain %p: display refresh unknown, auto_fps_cap inactive", swapchain);

    if (device) {
        // D3D12 passes the command queue as pDevice. Keep it only if it really
        // is a D3D12 command queue (the same DXGI hook can see D3D11 devices).
        ID3D12CommandQueue* queue = nullptr;
        if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&queue))) && queue) {
            state->queue = queue;
            Log("swapchain %p: hooked (queue %p)", swapchain, static_cast<void*>(queue));
        } else {
            Log("swapchain %p: hooked, pDevice is not a D3D12 command queue, pacing off", swapchain);
        }
    } else {
        Log("swapchain %p: hooked without device", swapchain);
    }
}

HRESULT STDMETHODCALLTYPE Hook_CreateSwapChain(IDXGIFactory* self, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                               IDXGISwapChain** ppSwapChain);
HRESULT STDMETHODCALLTYPE Hook_CreateSwapChainForHwnd(IDXGIFactory2* self, IUnknown* device, HWND hwnd,
                                                      const DXGI_SWAP_CHAIN_DESC1* desc,
                                                      const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                                      IDXGIOutput* restrict_to_output,
                                                      IDXGISwapChain1** ppSwapChain);
HRESULT STDMETHODCALLTYPE Hook_CreateSwapChainForComposition(IDXGIFactory2* self, IUnknown* device,
                                                             const DXGI_SWAP_CHAIN_DESC1* desc,
                                                             IDXGIOutput* restrict_to_output,
                                                             IDXGISwapChain1** ppSwapChain);

void HookFactory(void* factory) {
    if (!factory || !GetConfig().enabled || FindObject(factory)) return;
    ObjectState* state = RegisterHookedObject(
        factory,
        {{kFactoryCreateSwapChain, reinterpret_cast<void*>(&Hook_CreateSwapChain)},
         {kFactoryCreateSwapChainForHwnd, reinterpret_cast<void*>(&Hook_CreateSwapChainForHwnd)},
         {kFactoryCreateSwapChainForComposition, reinterpret_cast<void*>(&Hook_CreateSwapChainForComposition)}},
        256);
    Log("factory %p: %s", factory, state ? "hooked" : "NOT hooked");
}

HRESULT STDMETHODCALLTYPE Hook_CreateSwapChain(IDXGIFactory* self, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc,
                                               IDXGISwapChain** ppSwapChain) {
    ObjectState* state = FindObject(self);
    auto original = reinterpret_cast<CreateSwapChainFn>(RealMethod(state, kFactoryCreateSwapChain));
    if (!original) return E_FAIL;
    const HRESULT hr = original(self, device, desc, ppSwapChain);
    if (SUCCEEDED(hr) && ppSwapChain) HookSwapChain(device, reinterpret_cast<void**>(ppSwapChain));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_CreateSwapChainForHwnd(IDXGIFactory2* self, IUnknown* device, HWND hwnd,
                                                      const DXGI_SWAP_CHAIN_DESC1* desc,
                                                      const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                                      IDXGIOutput* restrict_to_output,
                                                      IDXGISwapChain1** ppSwapChain) {
    ObjectState* state = FindObject(self);
    auto original = reinterpret_cast<CreateSwapChainForHwndFn>(RealMethod(state, kFactoryCreateSwapChainForHwnd));
    if (!original) return E_FAIL;
    const HRESULT hr = original(self, device, hwnd, desc, fullscreen, restrict_to_output, ppSwapChain);
    if (SUCCEEDED(hr) && ppSwapChain) HookSwapChain(device, reinterpret_cast<void**>(ppSwapChain));
    return hr;
}

HRESULT STDMETHODCALLTYPE Hook_CreateSwapChainForComposition(IDXGIFactory2* self, IUnknown* device,
                                                             const DXGI_SWAP_CHAIN_DESC1* desc,
                                                             IDXGIOutput* restrict_to_output,
                                                             IDXGISwapChain1** ppSwapChain) {
    ObjectState* state = FindObject(self);
    auto original =
        reinterpret_cast<CreateSwapChainForCompositionFn>(RealMethod(state, kFactoryCreateSwapChainForComposition));
    if (!original) return E_FAIL;
    const HRESULT hr = original(self, device, desc, restrict_to_output, ppSwapChain);
    if (SUCCEEDED(hr) && ppSwapChain) HookSwapChain(device, reinterpret_cast<void**>(ppSwapChain));
    return hr;
}

HRESULT FinishFactoryCreation(HRESULT hr, void** factory) {
    if (SUCCEEDED(hr) && factory && *factory) HookFactory(*factory);
    return hr;
}

} // namespace

void SetRealDxgiEntryPoints(void* create_factory, void* create_factory1, void* create_factory2) {
    g_realCreateFactory = reinterpret_cast<CreateFactoryFn>(create_factory);
    g_realCreateFactory1 = reinterpret_cast<CreateFactoryFn>(create_factory1);
    g_realCreateFactory2 = reinterpret_cast<CreateFactory2Fn>(create_factory2);
}

HRESULT WINAPI Hook_CreateDXGIFactory(REFIID riid, void** factory) {
    EnsureInit();
    if (!g_realCreateFactory) return E_FAIL;
    return FinishFactoryCreation(g_realCreateFactory(riid, factory), factory);
}

HRESULT WINAPI Hook_CreateDXGIFactory1(REFIID riid, void** factory) {
    EnsureInit();
    if (!g_realCreateFactory1) return E_FAIL;
    return FinishFactoryCreation(g_realCreateFactory1(riid, factory), factory);
}

HRESULT WINAPI Hook_CreateDXGIFactory2(UINT flags, REFIID riid, void** factory) {
    EnsureInit();
    if (!g_realCreateFactory2) return E_FAIL;
    return FinishFactoryCreation(g_realCreateFactory2(flags, riid, factory), factory);
}

} // namespace ldx
