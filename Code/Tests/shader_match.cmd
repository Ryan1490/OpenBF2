@echo off
setlocal
rem [CHOSEN, not recovered] docs/engine-shaders.md: the shaders of trees, grass, roads and water against those of a mod. Needs a graphics card.
rem   shader_match.cmd <folder of the mod's shaders> <1: it writes a logarithmic depth> [name ...]
call "%~dp0..\Build\vsdevcmd.cmd" x64
call "%~dp0..\Build\dxsdk.cmd" x64 fallback
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_shader_match"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
set "HEADERS="
if defined BF2_D3DX_FALLBACK set "HEADERS=/I"%~dp0..\RendDX9Abi\D3dxFallbackInclude""
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS %HEADERS% "%~dp0shader_match.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\shader_match.exe" d3d9.lib user32.lib
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\shader_match.exe" "%~dp0..\Shaders" %1 %2 %3 %4 %5 %6 %7 %8 %9
exit /b %errorlevel%
