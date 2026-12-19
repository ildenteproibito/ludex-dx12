; Ludex DX12 proxy (dxgi.dll) - export trampolines.
; Every export is a single indirect jump through a slot that dxgi_main.cpp fills
; with the matching function of the system dxgi.dll (or with a hook).

OPTION CASEMAP:NONE

.data
PUBLIC g_fn_dxgi_ApplyCompatResolutionQuirking
g_fn_dxgi_ApplyCompatResolutionQuirking QWORD 0
PUBLIC g_fn_dxgi_CompatString
g_fn_dxgi_CompatString QWORD 0
PUBLIC g_fn_dxgi_CompatValue
g_fn_dxgi_CompatValue QWORD 0
PUBLIC g_fn_dxgi_CreateDXGIFactory
g_fn_dxgi_CreateDXGIFactory QWORD 0
PUBLIC g_fn_dxgi_CreateDXGIFactory1
g_fn_dxgi_CreateDXGIFactory1 QWORD 0
PUBLIC g_fn_dxgi_CreateDXGIFactory2
g_fn_dxgi_CreateDXGIFactory2 QWORD 0
PUBLIC g_fn_dxgi_DXGID3D10CreateDevice
g_fn_dxgi_DXGID3D10CreateDevice QWORD 0
PUBLIC g_fn_dxgi_DXGID3D10CreateLayeredDevice
g_fn_dxgi_DXGID3D10CreateLayeredDevice QWORD 0
PUBLIC g_fn_dxgi_DXGID3D10GetLayeredDeviceSize
g_fn_dxgi_DXGID3D10GetLayeredDeviceSize QWORD 0
PUBLIC g_fn_dxgi_DXGID3D10RegisterLayers
g_fn_dxgi_DXGID3D10RegisterLayers QWORD 0
PUBLIC g_fn_dxgi_DXGIDeclareAdapterRemovalSupport
g_fn_dxgi_DXGIDeclareAdapterRemovalSupport QWORD 0
PUBLIC g_fn_dxgi_DXGIDumpJournal
g_fn_dxgi_DXGIDumpJournal QWORD 0
PUBLIC g_fn_dxgi_DXGIGetDebugInterface1
g_fn_dxgi_DXGIGetDebugInterface1 QWORD 0
PUBLIC g_fn_dxgi_DXGIReportAdapterConfiguration
g_fn_dxgi_DXGIReportAdapterConfiguration QWORD 0
PUBLIC g_fn_dxgi_PIXBeginCapture
g_fn_dxgi_PIXBeginCapture QWORD 0
PUBLIC g_fn_dxgi_PIXEndCapture
g_fn_dxgi_PIXEndCapture QWORD 0
PUBLIC g_fn_dxgi_PIXGetCaptureState
g_fn_dxgi_PIXGetCaptureState QWORD 0
PUBLIC g_fn_dxgi_SetAppCompatStringPointer
g_fn_dxgi_SetAppCompatStringPointer QWORD 0
PUBLIC g_fn_dxgi_UpdateHMDEmulationStatus
g_fn_dxgi_UpdateHMDEmulationStatus QWORD 0

.code

ApplyCompatResolutionQuirking PROC
    jmp qword ptr [g_fn_dxgi_ApplyCompatResolutionQuirking]
ApplyCompatResolutionQuirking ENDP

CompatString PROC
    jmp qword ptr [g_fn_dxgi_CompatString]
CompatString ENDP

CompatValue PROC
    jmp qword ptr [g_fn_dxgi_CompatValue]
CompatValue ENDP

CreateDXGIFactory PROC
    jmp qword ptr [g_fn_dxgi_CreateDXGIFactory]
CreateDXGIFactory ENDP

CreateDXGIFactory1 PROC
    jmp qword ptr [g_fn_dxgi_CreateDXGIFactory1]
CreateDXGIFactory1 ENDP

CreateDXGIFactory2 PROC
    jmp qword ptr [g_fn_dxgi_CreateDXGIFactory2]
CreateDXGIFactory2 ENDP

DXGID3D10CreateDevice PROC
    jmp qword ptr [g_fn_dxgi_DXGID3D10CreateDevice]
DXGID3D10CreateDevice ENDP

DXGID3D10CreateLayeredDevice PROC
    jmp qword ptr [g_fn_dxgi_DXGID3D10CreateLayeredDevice]
DXGID3D10CreateLayeredDevice ENDP

DXGID3D10GetLayeredDeviceSize PROC
    jmp qword ptr [g_fn_dxgi_DXGID3D10GetLayeredDeviceSize]
DXGID3D10GetLayeredDeviceSize ENDP

DXGID3D10RegisterLayers PROC
    jmp qword ptr [g_fn_dxgi_DXGID3D10RegisterLayers]
DXGID3D10RegisterLayers ENDP

DXGIDeclareAdapterRemovalSupport PROC
    jmp qword ptr [g_fn_dxgi_DXGIDeclareAdapterRemovalSupport]
DXGIDeclareAdapterRemovalSupport ENDP

DXGIDumpJournal PROC
    jmp qword ptr [g_fn_dxgi_DXGIDumpJournal]
DXGIDumpJournal ENDP

DXGIGetDebugInterface1 PROC
    jmp qword ptr [g_fn_dxgi_DXGIGetDebugInterface1]
DXGIGetDebugInterface1 ENDP

DXGIReportAdapterConfiguration PROC
    jmp qword ptr [g_fn_dxgi_DXGIReportAdapterConfiguration]
DXGIReportAdapterConfiguration ENDP

PIXBeginCapture PROC
    jmp qword ptr [g_fn_dxgi_PIXBeginCapture]
PIXBeginCapture ENDP

PIXEndCapture PROC
    jmp qword ptr [g_fn_dxgi_PIXEndCapture]
PIXEndCapture ENDP

PIXGetCaptureState PROC
    jmp qword ptr [g_fn_dxgi_PIXGetCaptureState]
PIXGetCaptureState ENDP

SetAppCompatStringPointer PROC
    jmp qword ptr [g_fn_dxgi_SetAppCompatStringPointer]
SetAppCompatStringPointer ENDP

UpdateHMDEmulationStatus PROC
    jmp qword ptr [g_fn_dxgi_UpdateHMDEmulationStatus]
UpdateHMDEmulationStatus ENDP

END
