; Ludex DX12 proxy - export trampolines.
; Every export is a single indirect jump through a slot that dllmain.cpp fills
; with the matching function of the system d3d12.dll (or with a hook).

OPTION CASEMAP:NONE

.data
PUBLIC g_fn_D3D12CoreCreateLayeredDevice
g_fn_D3D12CoreCreateLayeredDevice QWORD 0
PUBLIC g_fn_D3D12CoreGetLayeredDeviceSize
g_fn_D3D12CoreGetLayeredDeviceSize QWORD 0
PUBLIC g_fn_D3D12CoreRegisterLayers
g_fn_D3D12CoreRegisterLayers QWORD 0
PUBLIC g_fn_D3D12CreateDevice
g_fn_D3D12CreateDevice QWORD 0
PUBLIC g_fn_D3D12CreateRootSignatureDeserializer
g_fn_D3D12CreateRootSignatureDeserializer QWORD 0
PUBLIC g_fn_D3D12CreateVersionedRootSignatureDeserializer
g_fn_D3D12CreateVersionedRootSignatureDeserializer QWORD 0
PUBLIC g_fn_D3D12DeviceRemovedExtendedData
g_fn_D3D12DeviceRemovedExtendedData QWORD 0
PUBLIC g_fn_D3D12EnableExperimentalFeatures
g_fn_D3D12EnableExperimentalFeatures QWORD 0
PUBLIC g_fn_D3D12GetDebugInterface
g_fn_D3D12GetDebugInterface QWORD 0
PUBLIC g_fn_D3D12GetInterface
g_fn_D3D12GetInterface QWORD 0
PUBLIC g_fn_D3D12PIXEventsReplaceBlock
g_fn_D3D12PIXEventsReplaceBlock QWORD 0
PUBLIC g_fn_D3D12PIXGetThreadInfo
g_fn_D3D12PIXGetThreadInfo QWORD 0
PUBLIC g_fn_D3D12PIXNotifyWakeFromFenceSignal
g_fn_D3D12PIXNotifyWakeFromFenceSignal QWORD 0
PUBLIC g_fn_D3D12PIXReportCounter
g_fn_D3D12PIXReportCounter QWORD 0
PUBLIC g_fn_D3D12SerializeRootSignature
g_fn_D3D12SerializeRootSignature QWORD 0
PUBLIC g_fn_D3D12SerializeVersionedRootSignature
g_fn_D3D12SerializeVersionedRootSignature QWORD 0
PUBLIC g_fn_GetBehaviorValue
g_fn_GetBehaviorValue QWORD 0
PUBLIC g_fn_SetAppCompatStringPointer
g_fn_SetAppCompatStringPointer QWORD 0

.code

D3D12CoreCreateLayeredDevice PROC
    jmp qword ptr [g_fn_D3D12CoreCreateLayeredDevice]
D3D12CoreCreateLayeredDevice ENDP

D3D12CoreGetLayeredDeviceSize PROC
    jmp qword ptr [g_fn_D3D12CoreGetLayeredDeviceSize]
D3D12CoreGetLayeredDeviceSize ENDP

D3D12CoreRegisterLayers PROC
    jmp qword ptr [g_fn_D3D12CoreRegisterLayers]
D3D12CoreRegisterLayers ENDP

D3D12CreateDevice PROC
    jmp qword ptr [g_fn_D3D12CreateDevice]
D3D12CreateDevice ENDP

D3D12CreateRootSignatureDeserializer PROC
    jmp qword ptr [g_fn_D3D12CreateRootSignatureDeserializer]
D3D12CreateRootSignatureDeserializer ENDP

D3D12CreateVersionedRootSignatureDeserializer PROC
    jmp qword ptr [g_fn_D3D12CreateVersionedRootSignatureDeserializer]
D3D12CreateVersionedRootSignatureDeserializer ENDP

D3D12DeviceRemovedExtendedData PROC
    jmp qword ptr [g_fn_D3D12DeviceRemovedExtendedData]
D3D12DeviceRemovedExtendedData ENDP

D3D12EnableExperimentalFeatures PROC
    jmp qword ptr [g_fn_D3D12EnableExperimentalFeatures]
D3D12EnableExperimentalFeatures ENDP

D3D12GetDebugInterface PROC
    jmp qword ptr [g_fn_D3D12GetDebugInterface]
D3D12GetDebugInterface ENDP

D3D12GetInterface PROC
    jmp qword ptr [g_fn_D3D12GetInterface]
D3D12GetInterface ENDP

D3D12PIXEventsReplaceBlock PROC
    jmp qword ptr [g_fn_D3D12PIXEventsReplaceBlock]
D3D12PIXEventsReplaceBlock ENDP

D3D12PIXGetThreadInfo PROC
    jmp qword ptr [g_fn_D3D12PIXGetThreadInfo]
D3D12PIXGetThreadInfo ENDP

D3D12PIXNotifyWakeFromFenceSignal PROC
    jmp qword ptr [g_fn_D3D12PIXNotifyWakeFromFenceSignal]
D3D12PIXNotifyWakeFromFenceSignal ENDP

D3D12PIXReportCounter PROC
    jmp qword ptr [g_fn_D3D12PIXReportCounter]
D3D12PIXReportCounter ENDP

D3D12SerializeRootSignature PROC
    jmp qword ptr [g_fn_D3D12SerializeRootSignature]
D3D12SerializeRootSignature ENDP

D3D12SerializeVersionedRootSignature PROC
    jmp qword ptr [g_fn_D3D12SerializeVersionedRootSignature]
D3D12SerializeVersionedRootSignature ENDP

GetBehaviorValue PROC
    jmp qword ptr [g_fn_GetBehaviorValue]
GetBehaviorValue ENDP

SetAppCompatStringPointer PROC
    jmp qword ptr [g_fn_SetAppCompatStringPointer]
SetAppCompatStringPointer ENDP

END
