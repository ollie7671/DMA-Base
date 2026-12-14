@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>nul
if errorlevel 1 (
  echo Install CMake and Visual Studio C++ build tools first.
  exit /b 1
)
cmake -S . -B build -A x64 %*
if errorlevel 1 exit /b 1
cmake --build build --config Release
if errorlevel 1 exit /b 1
ctest --test-dir build -C Release --output-on-failure
if errorlevel 1 exit /b 1
echo Demo built: build\Release\dma_base.exe
echo Optional live DMA and MAKCU targets require the SDK options in docs\BUILD.md.
