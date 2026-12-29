@echo off
setlocal
rem Run from a Visual Studio developer prompt. Keep generated files out of the sources.
set "work=%TEMP%\OpenBF2-sound-environment-%RANDOM%-%RANDOM%"
mkdir "%work%" || exit /b 1
cl /nologo /std:c++14 /W4 /WX /EHsc /O2 /MD /Fo"%work%\test.obj" /Fe"%work%\test.exe" "%~dp0sound_environment.cpp" || exit /b 1
"%work%\test.exe"
exit /b %errorlevel%
