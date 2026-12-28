@echo off
setlocal
rem [CHOSEN, not recovered] docs/visions.md: nothing warm shines through a wall, and a thing is warm on all of itself. Needs a graphics card.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_heat_depth"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS "%~dp0heat_depth.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\heat_depth.exe" d3d9.lib d3dcompiler.lib user32.lib
if errorlevel 1 exit /b 1
cd /d "%~dp0..\.."
"%BF2_BUILD_OUT%\heat_depth.exe" %*
exit /b %errorlevel%
