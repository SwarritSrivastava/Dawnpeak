@echo off
rem Builds the game from your own extracted copy: build.bat [folder with exefs and romfs]
rem (or drop that folder on this file). Installs the build tools first when they are missing.
setlocal
cd /d "%~dp0"
if exist "tools\venv\Scripts\python.exe" if exist "C:\msys64\ucrt64\bin\clang.exe" goto build
echo The build tools are missing: MSYS2 (compiler and libraries, about 3 GB) and Python 3.12.
echo They are installed with winget and pacman, the usual way.
choice /m "Install them now"
if errorlevel 2 exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\setup_windows.ps1
if errorlevel 1 goto failed
:build
"tools\venv\Scripts\python.exe" -u tools\build_game.py %*
if errorlevel 1 goto failed
if not defined DAWNPEAK_NO_PAUSE pause
exit /b 0
:failed
if not defined DAWNPEAK_NO_PAUSE pause
exit /b 1
