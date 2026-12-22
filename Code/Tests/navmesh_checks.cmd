@echo off
rem Builds and runs navmesh_checks.cpp: the bots' navigation mesh (docs/navmesh.md) on small scenes. Needs no game data.
rem   usage:  navmesh_checks.cmd [x64]        default: x86
setlocal
set ARCH=%~1
if not defined ARCH set ARCH=x86
call "%~dp0..\Build\vsdevcmd.cmd" %ARCH% >nul
set ROOT=%~dp0..\BF2
set NAV=%ROOT%\AI\AIDLL\AI\Navmesh
set LIBS=%ROOT%\External\recastnavigation
set OUT=%TEMP%\openbf2_navmesh_checks_%ARCH%
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /O2 /W3 /MD /EHsc /MP /std:c++14 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /I"%LIBS%\Recast\Include" /I"%LIBS%\Detour\Include" ^
   /Fo"%OUT%\\" /Fe"%OUT%\navmesh_checks.exe" "%~dp0navmesh_checks.cpp" ^
   "%NAV%\NavmeshSettings.cpp" "%NAV%\NavmeshScene.cpp" "%NAV%\NavmeshBuilder.cpp" "%NAV%\NavmeshStore.cpp" ^
   "%NAV%\NavmeshWays.cpp" "%NAV%\NavmeshJobs.cpp" "%NAV%\NavmeshMemory.cpp" "%NAV%\NavmeshFile.cpp" "%NAV%\NavmeshEdits.cpp" "%NAV%\NavmeshDrive.cpp" "%NAV%\NavmeshPilot.cpp" ^
   "%NAV%\NavmeshModel.cpp" "%ROOT%\Game\NavmeshProgress.cpp" "%NAV%\NavmeshOwn.cpp" "%NAV%\NavmeshLeaps.cpp" "%LIBS%\Recast\Source\*.cpp" "%LIBS%\Detour\Source\*.cpp"
if errorlevel 1 exit /b 1
"%OUT%\navmesh_checks.exe"
exit /b %errorlevel%
