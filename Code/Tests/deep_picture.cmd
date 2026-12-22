@echo off
setlocal
rem [CHOSEN, not recovered] docs/steady-image.md, "Fine colours": the picture with 16 bits for each colour. Needs a graphics card.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_deep_picture"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS "%~dp0deep_picture.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\deep_picture.exe" d3d9.lib user32.lib
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\deep_picture.exe"
exit /b %errorlevel%
