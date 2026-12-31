@echo off
rem Shortcuts for everyday work: tools\dev.cmd <command> [preset]
rem Run from an "x64 Native Tools Command Prompt for VS 2022", which provides cl, cmake and ninja.
setlocal
cd /d "%~dp0.."
set "command=%~1"
set "preset=%~2"
if "%preset%"=="" set "preset=windows-debug"
if "%command%"=="package" if "%~2"=="" set "preset=windows-release"
rem To play, not to debug: an unoptimized build reaches a fraction of the frame rate.
if "%command%"=="run" if "%~2"=="" set "preset=windows-release"

if "%command%"=="configure" cmake --preset %preset% & exit /b
if "%command%"=="build" goto build
if "%command%"=="run" goto build
if "%command%"=="test" goto build
if "%command%"=="package" goto build
echo tools\dev.cmd configure ^| build ^| run ^| test ^| package [preset]
exit /b 2

:build
if not exist "build\%preset%\build.ninja" (cmake --preset %preset% || exit /b 1)
cmake --build --preset %preset% || exit /b 1
if "%command%"=="run" "build\%preset%\game\Circuit.exe"
if "%command%"=="test" ctest --preset %preset%
if "%command%"=="package" cpack --preset %preset%
exit /b
