@echo off
setlocal
cd /d "%~dp0"
if not exist GojiWare.exe (
  echo Extract the complete Windows test package first.
  pause
  exit /b 1
)
GojiWare.exe --preview
if errorlevel 1 pause
