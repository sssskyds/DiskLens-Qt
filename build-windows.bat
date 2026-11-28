@echo off
REM DiskLens-Qt v2 - Windows build (Qt 6.8 LTS, MSVC 2022 64-bit).
REM Honours QT_DIR (folder containing lib\cmake\Qt6Config.cmake) or
REM CMAKE_PREFIX_PATH. Example:
REM   set QT_DIR=C:\Qt\6.8.3\msvc2022_64
REM   build-windows.bat
setlocal
if defined QT_DIR (
  if not defined CMAKE_PREFIX_PATH set CMAKE_PREFIX_PATH=%QT_DIR%
)
if not defined CMAKE_PREFIX_PATH (
  echo ERROR: set QT_DIR to your Qt install, e.g. C:\Qt\6.8.3\msvc2022_64
  exit /b 1
)
cmake -S . -B build -DCMAKE_PREFIX_PATH="%CMAKE_PREFIX_PATH%" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build build --config Release --parallel
if errorlevel 1 exit /b 1
where windeployqt >nul 2>nul
if not errorlevel 1 (
  windeployqt --release build\Release\DiskLens.exe
) else (
  echo WARNING: windeployqt not on PATH - run it manually from %CMAKE_PREFIX_PATH%\bin
)
echo Build finished. See build\Release\DiskLens.exe
endlocal
