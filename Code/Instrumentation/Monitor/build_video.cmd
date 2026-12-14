@echo off
setlocal
if "%~1"=="" exit /b 2
if not exist "%~1" mkdir "%~1" || exit /b 1
cl.exe /nologo /std:c++17 /EHsc /utf-8 /O2 /MT /W3 /Fo"%~1\Capture.obj" /Fe"%~1\Capture.exe" "%~dp0Capture.cpp" /link windowsapp.lib d3d11.lib mfplat.lib mfuuid.lib mfreadwrite.lib ole32.lib oleaut32.lib user32.lib strmiids.lib
exit /b %errorlevel%
