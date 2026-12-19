# Copies the proxy dxgi.dll (the latency layer) and, optionally, the pass-through
# proxy d3d12.dll into a game folder.
# Persona 3 Reload: use -DxgiOnly. P3R fails with "DX12 is not supported on your
# system" when any d3d12.dll is next to P3R.exe, even a copy of the Windows one.
# Example:
#   .\tools\install.ps1 -GameDir "D:\Games\Persona 3 Reload\P3R\Binaries\Win64" -DxgiOnly
# Uninstall: delete dxgi.dll, d3d12.dll (if copied), ludex-dx12.ini and ludex-dx12.log.
param(
    [Parameter(Mandatory = $true)][string]$GameDir,
    [string]$Config = "",
    [switch]$DxgiOnly
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "build\bin\Release"
if (-not (Test-Path (Join-Path $bin "dxgi.dll"))) { $bin = Join-Path $root "build\bin" }
$dxgiSrc = Join-Path $bin "dxgi.dll"
$d3d12Src = Join-Path $bin "d3d12.dll"
if (-not (Test-Path $dxgiSrc)) {
    throw "dxgi.dll not built. Run: cmake --build `"$root\build`" --config Release"
}
if (-not (Test-Path $GameDir)) { throw "Game folder not found: $GameDir" }

Copy-Item $dxgiSrc (Join-Path $GameDir "dxgi.dll") -Force
$d3d12Dst = Join-Path $GameDir "d3d12.dll"

if ($DxgiOnly) {
    # Remove an old copy of our proxy d3d12.dll, if present. Other files stay.
    if ((Test-Path $d3d12Src) -and (Test-Path $d3d12Dst) -and
        ((Get-FileHash $d3d12Dst).Hash -eq (Get-FileHash $d3d12Src).Hash)) {
        Remove-Item $d3d12Dst -Force
        Write-Host "Removed old proxy d3d12.dll from $GameDir"
    } elseif (Test-Path $d3d12Dst) {
        Write-Warning "$d3d12Dst exists and is not our proxy. Remove it if the game fails to start DX12."
    }
} else {
    if (-not (Test-Path $d3d12Src)) {
        throw "d3d12.dll not built. Run: cmake --build `"$root\build`" --config Release"
    }
    Copy-Item $d3d12Src $d3d12Dst -Force
}

$ini = Join-Path $GameDir "ludex-dx12.ini"
if ($Config) {
    Copy-Item $Config $ini -Force
} elseif (-not (Test-Path $ini)) {
    Copy-Item (Join-Path $root "config\ludex-dx12.ini") $ini -Force
}

if ($DxgiOnly) {
    Write-Host "Installed dxgi.dll only into $GameDir (latency layer active, no d3d12.dll)"
} else {
    Write-Host "Installed dxgi.dll and d3d12.dll into $GameDir"
}
Write-Host "Config: $ini"
Write-Host "Uninstall: delete dxgi.dll, d3d12.dll (if copied), ludex-dx12.ini and ludex-dx12.log from $GameDir"
