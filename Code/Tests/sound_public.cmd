@echo off
setlocal
rem Run from a Visual Studio developer prompt. No game files needed.
set "work=%TEMP%\OpenBF2-sound-policy-%RANDOM%-%RANDOM%"
mkdir "%work%" || exit /b 1
pushd "%work%" || exit /b 1
cl /nologo /std:c++14 /W4 /EHsc /O2 /MD /Fe:test.exe "%~dp0sound_public.cpp" "%~dp0..\BF2\Game\Functions\FunctionBook.cpp" || exit /b 1
test.exe
set "result=%errorlevel%"
popd
exit /b %result%
