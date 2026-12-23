@echo off
rem Starts the game built by build.bat. "play.bat --config" opens the configuration screen instead.
setlocal
cd /d "%~dp0"
if not exist "build\swgame.dll" (
    echo The game is not built yet: run build.bat first.
    pause
    exit /b 1
)
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
if "%~1"=="" (build\dawnpeak.exe extracted --play) else (build\dawnpeak.exe extracted %*)
if errorlevel 1 (
    echo.
    echo The game stopped with an error. The lines above say why.
    pause
)
