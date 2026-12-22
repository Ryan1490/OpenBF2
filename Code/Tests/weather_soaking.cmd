@echo off
setlocal
rem [CHOSEN, not recovered] docs/weather.md: how fast things get wet and dry.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_weather_soaking"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 "%~dp0weather_soaking.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\weather_soaking.exe"
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\weather_soaking.exe"
exit /b %errorlevel%
