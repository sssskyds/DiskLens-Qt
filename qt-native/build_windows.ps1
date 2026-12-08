#Requires -Version 5.1
param(
    [string]$QtPrefix = "C:\Qt\6.8.3\mingw_64",
    [string]$BuildDir = "build-release",
    [string]$Generator = "MinGW Makefiles"
)

$ErrorActionPreference = "Stop"

Write-Host "=== Configuring DiskLens Pro (Qt 6 C++20 Native Windows) ===" -ForegroundColor Cyan
cmake -S . -B $BuildDir -G $Generator `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_PREFIX_PATH="$QtPrefix" `
    -DDISKLENS_BUILD_TESTS=ON `
    -DDISKLENS_BUILD_GUI=ON

Write-Host "=== Building in Parallel ===" -ForegroundColor Cyan
cmake --build $BuildDir --config Release --parallel

Write-Host "=== Running C++20 Core Unit Tests ===" -ForegroundColor Cyan
ctest --test-dir $BuildDir --output-on-failure

$ExePath = Join-Path $BuildDir "DiskLensPro.exe"
$WinDeployQt = Join-Path $QtPrefix "bin\windeployqt.exe"

if (Test-Path $WinDeployQt) {
    Write-Host "=== Deploying Qt6 Runtime DLLs via windeployqt ===" -ForegroundColor Cyan
    & $WinDeployQt --release --no-translations --no-opengl-sw $ExePath
}

Write-Host "Build complete: $ExePath" -ForegroundColor Green
