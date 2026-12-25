@echo off
setlocal
cd /d "%~dp0"
if exist "WarframeRelicPlanner.exe" (
  start "" "WarframeRelicPlanner.exe"
  exit /b 0
)
if exist "cpp\WarframeRelicPlanner.exe" (
  start "" "cpp\WarframeRelicPlanner.exe"
  exit /b 0
)
set "PY=python"
where python >nul 2>nul
if errorlevel 1 (
  where py >nul 2>nul
  if not errorlevel 1 set "PY=py -3"
)
%PY% run.py serve
if errorlevel 1 (
  echo.
  echo Failed to start. Python 3.11 or newer is required.
  pause
)
endlocal
