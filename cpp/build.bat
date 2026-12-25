@echo off
setlocal
cd /d "%~dp0"
g++ -std=c++17 -O2 -municode -mwindows -s -static -static-libgcc -static-libstdc++ -finput-charset=UTF-8 -fexec-charset=UTF-8 main.cpp engine.cpp ui_report.cpp -o WarframeRelicPlanner.exe -lcomctl32 -luser32 -lgdi32 -lshell32 -lole32 -lmsimg32 -lgdiplus
if errorlevel 1 pause
endlocal
