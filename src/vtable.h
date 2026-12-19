#pragma once

#include <d3d12.h>
#include <windows.h>

#include <chrono>
#include <cstddef>
#include <initializer_list>
#include <utility>

namespace ldx {

// Frame-time histogram: one bucket per kHistBucketMs, up to 200 ms.
constexpr int kHistBuckets = 800;
constexpr double kHistBucketMs = 0.25;

// One hooked COM object. The object pointer itself never changes: only its
// vtable pointer is redirected to a private copy with a few slots replaced.
// Every other interface, QueryInterface and reference count stay native.
struct ObjectState {
    void** real_vtable = nullptr;
    void** hooked_vtable = nullptr;
    size_t slot_count = 0;

    // Swapchain pacing state (null queue for factories).
    ID3D12CommandQueue* queue = nullptr; // owning reference, may be null
    ID3D12Fence* fence = nullptr;
    UINT64 fence_value = 0;
    bool pacing_ready = false;
    bool pacing_failed = false;
    std::chrono::steady_clock::time_point next_present{};
    UINT64 fence_timeouts = 0;

    // Frame-time statistics (all frames, also when pacing is off).
    std::chrono::steady_clock::time_point last_present{};
    std::chrono::steady_clock::time_point stats_window_start{};
    UINT64 stat_frames = 0;
    UINT64 stat_hitches = 0;
    double stat_sum_ms = 0.0;
    double stat_sum_sq_ms = 0.0;
    double stat_max_ms = 0.0;
    UINT32 hist_buckets[kHistBuckets]{};
    double ema_frame_ms = 0.0; // real frame period estimate, shared across windows

    // Extras: display refresh of the swapchain, adaptive spin, thread boost.
    double refresh_hz = 0.0;
    int current_spin_us = 0;
    bool thread_boosted = false;
};

// Creates the private vtable copy for `obj`, replaces the listed slots
// (slot index -> replacement function pointer) and swaps the vtable pointer.
// `slots_to_copy` is the number of slots copied (clamped to readable memory).
// Returns nullptr when the object cannot be hooked.
ObjectState* RegisterHookedObject(void* obj, std::initializer_list<std::pair<int, void*>> hooks,
                                  int slots_to_copy);

// Returns the state of a hooked object, or nullptr. The pointer stays valid
// for the lifetime of the process.
ObjectState* FindObject(void* obj);

// Original (unhooked) method pointer of a hooked object.
void* RealMethod(const ObjectState* state, int slot);

} // namespace ldx
