@echo off
setlocal
rem [CHOSEN, not recovered] docs/weather.md: what a client says about the weather, byte by byte beside the block of the original game.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_weather_wire"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /permissive /W3 /O2 /DDEDICATED=1 /FI"%~dp0..\BF2\Core\BuildConfig.h" "%~dp0weather_wire.cpp" "%~dp0..\BF2\Game\GameServer\ClientInfo.cpp" "%~dp0..\BF2\IO\BitStream.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\weather_wire.exe"
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\weather_wire.exe"
exit /b %errorlevel%
