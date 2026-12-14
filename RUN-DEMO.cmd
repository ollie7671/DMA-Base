@echo off
setlocal
cd /d "%~dp0"
if not exist dma_base.exe (
  echo Extract the complete Windows test package first.
  pause
  exit /b 1
)
dma_base.exe --demo profiles\demo.json
if errorlevel 1 pause
