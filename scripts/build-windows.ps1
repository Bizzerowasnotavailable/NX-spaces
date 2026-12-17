# Build the NX-spaces Switch client on Windows with devkitPro.
# Usage (from the repo root):
#   powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$devkit = "C:/devkitPro"

if (-not (Test-Path "$devkit/libnx/switch_rules")) {
    Write-Error "devkitPro was not found at $devkit. Install devkitA64, libnx and the Switch portlibs."
    exit 1
}

$env:DEVKITPRO = $devkit
$env:PORTLIBS = "$devkit/portlibs/switch"
$env:LIBNX = "$devkit/libnx"
$env:Path = "C:\devkitPro\devkitA64\bin;C:\devkitPro\tools\bin;C:\devkitPro\portlibs\switch\bin;C:\devkitPro\msys2\usr\bin;" + $env:Path

Push-Location (Join-Path $root "client")
try {
    & "C:\devkitPro\msys2\usr\bin\make.exe" -j4 `
        "DEVKITPRO=$devkit" `
        "PORTLIBS=$devkit/portlibs/switch" `
        "LIBNX=$devkit/libnx"
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
} finally {
    Pop-Location
}

$nro = Join-Path $root "client/NX-spaces.nro"
if (Test-Path $nro) {
    Write-Host "Built: $nro"
} else {
    Write-Error "Build finished without producing $nro"
    exit 1
}
