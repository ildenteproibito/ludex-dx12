// Proxy d3d12.dll - pure pass-through to the real inbox runtime.
//
// Every export is a one-instruction jump through a slot in exports.asm. The
// slots are filled here with the matching exports of System32\d3d12.dll, so the
// full D3D12 API surface behaves exactly like the system DLL.

#include <windows.h>

#include <string>

extern "C" {
extern void* g_fn_D3D12CoreCreateLayeredDevice;
extern void* g_fn_D3D12CoreGetLayeredDeviceSize;
extern void* g_fn_D3D12CoreRegisterLayers;
extern void* g_fn_D3D12CreateDevice;
extern void* g_fn_D3D12CreateRootSignatureDeserializer;
extern void* g_fn_D3D12CreateVersionedRootSignatureDeserializer;
extern void* g_fn_D3D12DeviceRemovedExtendedData;
extern void* g_fn_D3D12EnableExperimentalFeatures;
extern void* g_fn_D3D12GetDebugInterface;
extern void* g_fn_D3D12GetInterface;
extern void* g_fn_D3D12PIXEventsReplaceBlock;
extern void* g_fn_D3D12PIXGetThreadInfo;
extern void* g_fn_D3D12PIXNotifyWakeFromFenceSignal;
extern void* g_fn_D3D12PIXReportCounter;
extern void* g_fn_D3D12SerializeRootSignature;
extern void* g_fn_D3D12SerializeVersionedRootSignature;
extern void* g_fn_GetBehaviorValue;
extern void* g_fn_SetAppCompatStringPointer;
}

namespace {

HMODULE g_real_d3d12 = nullptr;

bool InitProxy() {
    wchar_t sys[MAX_PATH];
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;

    std::wstring path(sys, n);
    path += L"\\d3d12.dll";

    // Full path + SYSTEM32 search: always the real inbox runtime, never this DLL.
    g_real_d3d12 = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_real_d3d12) return false;

    struct Slot {
        void** entry;
        const char* name;
    };
    const Slot table[] = {
        {&g_fn_D3D12CoreCreateLayeredDevice, "D3D12CoreCreateLayeredDevice"},
        {&g_fn_D3D12CoreGetLayeredDeviceSize, "D3D12CoreGetLayeredDeviceSize"},
        {&g_fn_D3D12CoreRegisterLayers, "D3D12CoreRegisterLayers"},
        {&g_fn_D3D12CreateDevice, "D3D12CreateDevice"},
        {&g_fn_D3D12CreateRootSignatureDeserializer, "D3D12CreateRootSignatureDeserializer"},
        {&g_fn_D3D12CreateVersionedRootSignatureDeserializer, "D3D12CreateVersionedRootSignatureDeserializer"},
        {&g_fn_D3D12DeviceRemovedExtendedData, "D3D12DeviceRemovedExtendedData"},
        {&g_fn_D3D12EnableExperimentalFeatures, "D3D12EnableExperimentalFeatures"},
        {&g_fn_D3D12GetDebugInterface, "D3D12GetDebugInterface"},
        {&g_fn_D3D12GetInterface, "D3D12GetInterface"},
        {&g_fn_D3D12PIXEventsReplaceBlock, "D3D12PIXEventsReplaceBlock"},
        {&g_fn_D3D12PIXGetThreadInfo, "D3D12PIXGetThreadInfo"},
        {&g_fn_D3D12PIXNotifyWakeFromFenceSignal, "D3D12PIXNotifyWakeFromFenceSignal"},
        {&g_fn_D3D12PIXReportCounter, "D3D12PIXReportCounter"},
        {&g_fn_D3D12SerializeRootSignature, "D3D12SerializeRootSignature"},
        {&g_fn_D3D12SerializeVersionedRootSignature, "D3D12SerializeVersionedRootSignature"},
        {&g_fn_GetBehaviorValue, "GetBehaviorValue"},
        {&g_fn_SetAppCompatStringPointer, "SetAppCompatStringPointer"},
    };

    for (const Slot& s : table) {
        const FARPROC p = GetProcAddress(g_real_d3d12, s.name);
        if (!p) return false;
        *s.entry = reinterpret_cast<void*>(p);
    }
    return true;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        if (!InitProxy()) {
            if (g_real_d3d12) FreeLibrary(g_real_d3d12);
            g_real_d3d12 = nullptr;
            return FALSE;
        }
    }
    return TRUE;
}
