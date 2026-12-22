@echo off
setlocal
rem [CHOSEN, not recovered] docs/weather.md: the weather of a match without the engine, and the climate file that is shipped.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_weather_state"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /W3 /O2 "%~dp0weather_state.cpp" "%~dp0..\BF2\Game\Weather\Weather.cpp" "%~dp0..\BF2\Game\Weather\WeatherFile.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\weather_state.exe"
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\weather_state.exe" "%~dp0..\BF2\Game\Weather\openbf2_climates.txt"
exit /b %errorlevel%
