// Proxy dxgi.dll - forwards every export to System32\dxgi.dll and hooks the
// three factory creation exports to install the low-latency swapchain hooks.

#include "dxgi_hooks.h"

#include <windows.h>

#include <string>

extern "C" {
extern void* g_fn_dxgi_ApplyCompatResolutionQuirking;
extern void* g_fn_dxgi_CompatString;
extern void* g_fn_dxgi_CompatValue;
extern void* g_fn_dxgi_CreateDXGIFactory;
extern void* g_fn_dxgi_CreateDXGIFactory1;
extern void* g_fn_dxgi_CreateDXGIFactory2;
extern void* g_fn_dxgi_DXGID3D10CreateDevice;
extern void* g_fn_dxgi_DXGID3D10CreateLayeredDevice;
extern void* g_fn_dxgi_DXGID3D10GetLayeredDeviceSize;
extern void* g_fn_dxgi_DXGID3D10RegisterLayers;
extern void* g_fn_dxgi_DXGIDeclareAdapterRemovalSupport;
extern void* g_fn_dxgi_DXGIDumpJournal;
extern void* g_fn_dxgi_DXGIGetDebugInterface1;
extern void* g_fn_dxgi_DXGIReportAdapterConfiguration;
extern void* g_fn_dxgi_PIXBeginCapture;
extern void* g_fn_dxgi_PIXEndCapture;
extern void* g_fn_dxgi_PIXGetCaptureState;
extern void* g_fn_dxgi_SetAppCompatStringPointer;
extern void* g_fn_dxgi_UpdateHMDEmulationStatus;
}

namespace {

HMODULE g_real_dxgi = nullptr;

bool InitProxy() {
    wchar_t sys[MAX_PATH];
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;

    std::wstring path(sys, n);
    path += L"\\dxgi.dll";

    // Full path + SYSTEM32 search: always the real inbox runtime, never this DLL.
    g_real_dxgi = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_real_dxgi) return false;

    struct Slot {
        void** entry;
        const char* name;
    };
    const Slot table[] = {
        {&g_fn_dxgi_ApplyCompatResolutionQuirking, "ApplyCompatResolutionQuirking"},
        {&g_fn_dxgi_CompatString, "CompatString"},
        {&g_fn_dxgi_CompatValue, "CompatValue"},
        {&g_fn_dxgi_CreateDXGIFactory, "CreateDXGIFactory"},
        {&g_fn_dxgi_CreateDXGIFactory1, "CreateDXGIFactory1"},
        {&g_fn_dxgi_CreateDXGIFactory2, "CreateDXGIFactory2"},
        {&g_fn_dxgi_DXGID3D10CreateDevice, "DXGID3D10CreateDevice"},
        {&g_fn_dxgi_DXGID3D10CreateLayeredDevice, "DXGID3D10CreateLayeredDevice"},
        {&g_fn_dxgi_DXGID3D10GetLayeredDeviceSize, "DXGID3D10GetLayeredDeviceSize"},
        {&g_fn_dxgi_DXGID3D10RegisterLayers, "DXGID3D10RegisterLayers"},
        {&g_fn_dxgi_DXGIDeclareAdapterRemovalSupport, "DXGIDeclareAdapterRemovalSupport"},
        {&g_fn_dxgi_DXGIDumpJournal, "DXGIDumpJournal"},
        {&g_fn_dxgi_DXGIGetDebugInterface1, "DXGIGetDebugInterface1"},
        {&g_fn_dxgi_DXGIReportAdapterConfiguration, "DXGIReportAdapterConfiguration"},
        {&g_fn_dxgi_PIXBeginCapture, "PIXBeginCapture"},
        {&g_fn_dxgi_PIXEndCapture, "PIXEndCapture"},
        {&g_fn_dxgi_PIXGetCaptureState, "PIXGetCaptureState"},
        {&g_fn_dxgi_SetAppCompatStringPointer, "SetAppCompatStringPointer"},
        {&g_fn_dxgi_UpdateHMDEmulationStatus, "UpdateHMDEmulationStatus"},
    };

    for (const Slot& s : table) {
        const FARPROC p = GetProcAddress(g_real_dxgi, s.name);
        if (!p) return false;
        *s.entry = reinterpret_cast<void*>(p);
    }

    // Replace the three factory creation exports with our hooks.
    void* real_create_factory = g_fn_dxgi_CreateDXGIFactory;
    void* real_create_factory1 = g_fn_dxgi_CreateDXGIFactory1;
    void* real_create_factory2 = g_fn_dxgi_CreateDXGIFactory2;
    ldx::SetRealDxgiEntryPoints(real_create_factory, real_create_factory1, real_create_factory2);
    g_fn_dxgi_CreateDXGIFactory = reinterpret_cast<void*>(&ldx::Hook_CreateDXGIFactory);
    g_fn_dxgi_CreateDXGIFactory1 = reinterpret_cast<void*>(&ldx::Hook_CreateDXGIFactory1);
    g_fn_dxgi_CreateDXGIFactory2 = reinterpret_cast<void*>(&ldx::Hook_CreateDXGIFactory2);
    return true;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        if (!InitProxy()) {
            if (g_real_dxgi) FreeLibrary(g_real_dxgi);
            g_real_dxgi = nullptr;
            return FALSE;
        }
    }
    return TRUE;
}
