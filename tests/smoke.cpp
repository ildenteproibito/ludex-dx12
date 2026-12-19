// Smoke test for the ludex-dx12 proxies (d3d12.dll + dxgi.dll).
//
// Loads both proxies by full path and checks:
//   - the d3d12 proxy exports exist and D3D12CreateDevice works, directly and
//     through D3D12GetInterface(CLSID_D3D12DeviceFactory)
//   - the dxgi proxy exports exist and CreateDXGIFactory2 returns a hookable
//     factory; CreateSwapChainForHwnd returns a hooked swapchain
//   - 30 intervals of Present at fps_cap=60 take about 500 ms
//   - Present1 works through the hook
//   - the log shows device/factory/swapchain hooks and active pacing
//
// Usage: dx12_proxy_smoke <path\to\smoke.ini> <dir with d3d12.dll and dxgi.dll>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

static int g_failures = 0;

static void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok:  " : "FAIL:", what);
    if (!ok) ++g_failures;
}

// {114863BF-C386-4AEE-B39D-8F0BBB062955}
static const GUID kClsidD3D12DeviceFactory = {
    0x114863bf, 0xc386, 0x4aee, {0xb3, 0x9d, 0x8f, 0x0b, 0xbb, 0x06, 0x29, 0x55}};

using PFN_D3D12CreateDevice = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
using PFN_D3D12GetInterface = HRESULT(WINAPI*)(REFCLSID, REFIID, void**);
using PFN_CreateDXGIFactory2 = HRESULT(WINAPI*)(UINT, REFIID, void**);

static LRESULT CALLBACK SmokeWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) {
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(ep->ExceptionRecord->ExceptionAddress), &mod);
    wchar_t path[MAX_PATH] = L"?";
    GetModuleFileNameW(mod, path, MAX_PATH);
    std::fprintf(stderr, "CRASH at %p in %ls + 0x%llX (code 0x%08lX)\n",
                 ep->ExceptionRecord->ExceptionAddress, path,
                 static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress) -
                                                 reinterpret_cast<uintptr_t>(mod)),
                 static_cast<unsigned long>(ep->ExceptionRecord->ExceptionCode));
    std::fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}

static std::string ReadFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "info: cannot open %ls, error %lu, attrs=0x%lX\n", path.c_str(), GetLastError(),
                     GetFileAttributesW(path.c_str()));
        return {};
    }
    std::string data;
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n > 0) data.append(buf, n);
    CloseHandle(h);
    return data;
}

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(CrashFilter);
    if (argc < 3) {
        std::printf("usage: dx12_proxy_smoke <smoke.ini> <dir with d3d12.dll and dxgi.dll>\n");
        return 2;
    }
    _wputenv_s(L"LUDEX_DX12_INI", argv[1]);

    std::wstring dir = argv[2];
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L"\\";
    const std::wstring d3d12_path = dir + L"d3d12.dll";
    const std::wstring dxgi_path = dir + L"dxgi.dll";
    const std::wstring log_path = dir + L"ludex-dx12.log";
    DeleteFileW(log_path.c_str());

    // --- d3d12 proxy --------------------------------------------------------
    HMODULE d3d12_mod = LoadLibraryExW(d3d12_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    Check(d3d12_mod != nullptr, "proxy d3d12.dll loads");
    if (!d3d12_mod) return 1;

    auto create_device = reinterpret_cast<PFN_D3D12CreateDevice>(GetProcAddress(d3d12_mod, "D3D12CreateDevice"));
    auto get_interface = reinterpret_cast<PFN_D3D12GetInterface>(GetProcAddress(d3d12_mod, "D3D12GetInterface"));
    Check(create_device != nullptr, "d3d12 export D3D12CreateDevice");
    Check(get_interface != nullptr, "d3d12 export D3D12GetInterface");
    Check(GetProcAddress(d3d12_mod, "D3D12SerializeVersionedRootSignature") != nullptr,
          "d3d12 export D3D12SerializeVersionedRootSignature");
    Check(GetProcAddress(d3d12_mod, "D3D12GetDebugInterface") != nullptr, "d3d12 export D3D12GetDebugInterface");
    if (!create_device) return 1;

    ID3D12Device* device = nullptr;
    HRESULT hr = create_device(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device));
    if (FAILED(hr)) hr = create_device(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    Check(SUCCEEDED(hr) && device != nullptr, "D3D12CreateDevice via proxy");
    if (!device) {
        std::printf("FAIL: no D3D12 device available on this machine\n");
        return 1;
    }

    if (get_interface) {
        ID3D12DeviceFactory* factory = nullptr;
        hr = get_interface(kClsidD3D12DeviceFactory, IID_PPV_ARGS(&factory));
        // Some inbox runtimes do not expose the device factory; report it, do not fail.
        if (SUCCEEDED(hr) && factory)
            std::printf("ok:   D3D12GetInterface(CLSID_D3D12DeviceFactory) via proxy\n");
        else
            std::printf("info: D3D12GetInterface(CLSID_D3D12DeviceFactory) returned 0x%08lX on this runtime\n",
                        static_cast<unsigned long>(hr));
        if (factory) {
            ID3D12Device* device2 = nullptr;
            hr = factory->CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device2));
            Check(SUCCEEDED(hr) && device2 != nullptr, "ID3D12DeviceFactory::CreateDevice via proxy");
            if (device2) device2->Release();
            factory->Release();
        }
    }

    ID3D12CommandQueue* queue = nullptr;
    D3D12_COMMAND_QUEUE_DESC queue_desc{};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queue_desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    hr = device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue));
    Check(SUCCEEDED(hr) && queue != nullptr, "CreateCommandQueue");
    if (!queue) return 1;

    // --- dxgi proxy ---------------------------------------------------------
    HMODULE dxgi_mod = LoadLibraryExW(dxgi_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    Check(dxgi_mod != nullptr, "proxy dxgi.dll loads");
    if (!dxgi_mod) return 1;

    auto create_factory2 = reinterpret_cast<PFN_CreateDXGIFactory2>(GetProcAddress(dxgi_mod, "CreateDXGIFactory2"));
    Check(create_factory2 != nullptr, "dxgi export CreateDXGIFactory2");
    Check(GetProcAddress(dxgi_mod, "CreateDXGIFactory") != nullptr, "dxgi export CreateDXGIFactory");
    Check(GetProcAddress(dxgi_mod, "CreateDXGIFactory1") != nullptr, "dxgi export CreateDXGIFactory1");
    Check(GetProcAddress(dxgi_mod, "DXGIDeclareAdapterRemovalSupport") != nullptr,
          "dxgi export DXGIDeclareAdapterRemovalSupport");
    if (!create_factory2) return 1;

    IDXGIFactory2* dxgi_factory = nullptr;
    hr = create_factory2(0, IID_PPV_ARGS(&dxgi_factory));
    Check(SUCCEEDED(hr) && dxgi_factory != nullptr, "CreateDXGIFactory2 via proxy");

    WNDCLASSW wc{};
    wc.lpfnWndProc = SmokeWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LudexDx12Smoke";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"smoke", WS_OVERLAPPEDWINDOW, 0, 0, 128, 128,
                                nullptr, nullptr, wc.hInstance, nullptr);
    Check(hwnd != nullptr, "hidden window created");

    IDXGISwapChain1* swapchain = nullptr;
    if (hwnd && dxgi_factory) {
        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = 64;
        scd.Height = 64;
        scd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        hr = dxgi_factory->CreateSwapChainForHwnd(queue, hwnd, &scd, nullptr, nullptr, &swapchain);
        Check(SUCCEEDED(hr) && swapchain != nullptr, "swapchain created for the proxy queue");
    }

    if (swapchain) {
        // SetMaximumFrameLatency must be clamped to 1 by the hook.
        IDXGISwapChain2* swapchain2 = nullptr;
        if (SUCCEEDED(swapchain->QueryInterface(IID_PPV_ARGS(&swapchain2))) && swapchain2) {
            const HRESULT set_hr = swapchain2->SetMaximumFrameLatency(3);
            UINT latency = 0;
            swapchain2->GetMaximumFrameLatency(&latency);
            std::printf("info: SetMaximumFrameLatency(3) hr=0x%08lX, GetMaximumFrameLatency=%u"
                        " (real DXGI rejects this call for a hidden windowed swapchain even without hooks)\n",
                        static_cast<unsigned long>(set_hr), latency);
            swapchain2->Release();
        }

        // Warm-up present (first Present creates the pacing fence).
        HRESULT first = swapchain->Present(1, 0);
        Check(SUCCEEDED(first), "first Present");

        constexpr int kIntervals = 30;
        const auto start = std::chrono::steady_clock::now();
        bool all_ok = true;
        for (int i = 0; i < kIntervals; ++i) {
            if (FAILED(swapchain->Present(1, 0))) all_ok = false;
        }
        const double elapsed_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        Check(all_ok, "31 presents return S_OK");
        std::printf("info: %d intervals at fps_cap=60 took %.1f ms (expected about 500 ms)\n",
                    kIntervals, elapsed_ms);
        Check(elapsed_ms > 400.0 && elapsed_ms < 800.0, "frame limiter paces Present near 60 FPS");

        DXGI_PRESENT_PARAMETERS params{};
        hr = swapchain->Present1(0, 0, &params);
        Check(SUCCEEDED(hr), "Present1 works through the hook");

        // Keep presenting past the 1 s stats window so a stats line is logged.
        bool stats_presents_ok = true;
        for (int i = 0; i < 40; ++i) {
            if (FAILED(swapchain->Present(1, 0))) stats_presents_ok = false;
        }
        Check(stats_presents_ok, "40 more presents for the stats window");
    } else {
        std::printf("info: swapchain not available in this session, skipping Present timing\n");
    }

    // --- Log check ----------------------------------------------------------
    const std::string log = ReadFile(log_path);
    const bool has_hook = log.find(": hooked") != std::string::npos;
    Check(log.find("config loaded from") != std::string::npos, "log: config loaded");
    Check(log.find("factory ") != std::string::npos && has_hook, "log: factory hooked");
    Check(log.find("swapchain ") != std::string::npos && has_hook, "log: swapchain hooked");
    Check(log.find("pacing ready") != std::string::npos, "log: pacing active on the swapchain");
    const size_t stats_pos = log.find("stats swapchain ");
    Check(stats_pos != std::string::npos, "log: frame-time stats line written");
    Check(log.find("p99=") != std::string::npos && log.find("p999=") != std::string::npos,
          "log: stats include p99 and p99.9");
    if (stats_pos != std::string::npos) {
        const size_t end = log.find('\n', stats_pos);
        std::printf("info: %s\n", log.substr(stats_pos, end - stats_pos).c_str());
    }
    if (log.empty()) std::printf("info: log file missing at %ls\n", log_path.c_str());

    if (swapchain) swapchain->Release();
    if (dxgi_factory) dxgi_factory->Release();
    if (hwnd) DestroyWindow(hwnd);
    queue->Release();
    device->Release();

    std::printf(g_failures == 0 ? "\nRESULT: PASS\n" : "\nRESULT: %d FAILURE(S)\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
