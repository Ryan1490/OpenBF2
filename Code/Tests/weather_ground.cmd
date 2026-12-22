@echo off
setlocal
rem [CHOSEN, not recovered] docs/weather.md: the ground under the weather without the game, as bitmaps. Needs a graphics card.
rem   weather_ground.cmd [folder for the pictures] [detail 1-4] [-paints <folder>] [name ...]
call "%~dp0..\Build\vsdevcmd.cmd" x64
call "%~dp0..\Build\dxsdk.cmd" x64 fallback
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_weather_ground"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
set "HEADERS="
if defined BF2_D3DX_FALLBACK set "HEADERS=/I"%~dp0..\RendDX9Abi\D3dxFallbackInclude""
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS %HEADERS% "%~dp0weather_ground.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\weather_ground.exe" d3d9.lib user32.lib
if errorlevel 1 exit /b 1
set "PICTURES=%~1"
if "%PICTURES%"=="" set "PICTURES=%BF2_BUILD_OUT%"
shift /1
set "REST="
:more
if "%~1"=="" goto draw
set REST=%REST% %1
shift /1
goto more
:draw
if "%REST%"=="" set "REST= 3"
"%BF2_BUILD_OUT%\weather_ground.exe" "%~dp0..\Shaders" "%PICTURES%"%REST%
exit /b %errorlevel%
