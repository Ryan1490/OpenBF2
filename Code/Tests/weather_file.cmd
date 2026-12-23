@echo off
setlocal
rem [CHOSEN, not recovered] docs/weather.md: what a mod says in its weather/weather.txt.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_weather_file"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /W3 /O2 "%~dp0weather_file.cpp" "%~dp0..\BF2\Game\Weather\Weather.cpp" "%~dp0..\BF2\Game\Weather\WeatherFile.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\weather_file.exe"
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\weather_file.exe"
exit /b %errorlevel%
