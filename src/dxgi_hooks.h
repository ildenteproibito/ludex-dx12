#pragma once

#include <windows.h>

namespace ldx {

// Real exports of System32\dxgi.dll. Filled once by the proxy loader.
void SetRealDxgiEntryPoints(void* create_factory, void* create_factory1, void* create_factory2);

// Exports of our proxy dxgi.dll that need custom behaviour. The MASM stubs in
// dxgi_exports.asm jump to these through the g_fn_dxgi_* table.
HRESULT WINAPI Hook_CreateDXGIFactory(REFIID riid, void** factory);
HRESULT WINAPI Hook_CreateDXGIFactory1(REFIID riid, void** factory);
HRESULT WINAPI Hook_CreateDXGIFactory2(UINT flags, REFIID riid, void** factory);

} // namespace ldx
