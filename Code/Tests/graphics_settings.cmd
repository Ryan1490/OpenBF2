@echo off
setlocal
rem [CHOSEN, not recovered] The list of graphics settings, the player's file and the texts of the page.
call "%~dp0..\Build\vsdevcmd.cmd" x64
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_graphics_settings"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
cl /nologo /EHsc /std:c++14 /W3 /O2 "%~dp0graphics_settings.cpp" "%~dp0..\BF2\Game\GraphicsSettings.cpp" /Fo"%BF2_BUILD_OUT%\\" /Fe"%BF2_BUILD_OUT%\graphics_settings.exe"
if errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\graphics_settings.exe" "%~dp0..\BF2\Menu\Modern\pages\texts"
exit /b %errorlevel%
