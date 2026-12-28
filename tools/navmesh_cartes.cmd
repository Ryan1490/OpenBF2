@echo off
rem [CHOSEN, not recovered] docs/navmesh.md. Gives the levels of a mod a navigation mesh of their own, in their server.zip:
rem AIPathFinding\Navmesh.bin. One that lies beside the archives already goes in there, too. The game must be closed.
rem
rem   navmesh_cartes.cmd                       asks which mod
rem   navmesh_cartes.cmd <mod>                 the levels of that mod that have none
rem   navmesh_cartes.cmd <mod> <level> ...     these alone; one that has a mesh gets another
rem
rem The game is the folder this is run from, BF2_GAME_DIR, or where Windows has it installed. The server is the one beside this file,
rem in x64, or freshly compiled; BF2_SERVER names another. No labels here: this repository stores .cmd files with LF line ends.
setlocal EnableDelayedExpansion
set "MOD="
set "ASKED="
set "LEVELS="
for %%A in (%*) do if not defined MOD (set "MOD=%%~A") else if defined LEVELS (set "LEVELS=!LEVELS!,%%~A") else set "LEVELS=%%~A"

set "GAME="
if exist "%CD%\mods\bf2\*.con" set "GAME=%CD%"
if defined BF2_GAME_DIR set "GAME=%BF2_GAME_DIR%"
for %%K in ("HKLM\SOFTWARE\WOW6432Node" "HKLM\SOFTWARE") do for %%N in ("Electronic Arts\EA Games\Battlefield 2" "EA Games\Battlefield 2") do (
    if not defined GAME for /f "tokens=2,*" %%I in ('%SystemRoot%\System32\reg.exe query "%%~K\%%~N" /v InstallDir 2^>nul ^| %SystemRoot%\System32\find.exe "InstallDir"') do if exist "%%~J\mods\bf2" set "GAME=%%~J"
)
if not defined GAME set /p "GAME=Folder of Battlefield 2: "
if defined GAME set "GAME=!GAME:"=!"
if not exist "!GAME!\mods\bf2" (
    echo There is no Battlefield 2 in "!GAME!".
    exit /b 2
)

set "SERVER=%BF2_SERVER%"
for %%F in ("%~dp0bf2_w64ded.exe" "%~dp0..\x64\bf2_w64ded.exe" "%~dp0..\bf2_w64ded.exe" "%~dp0..\out\build\local-x64\bin_w64ded\bf2_w64ded.exe" "!GAME!\bf2_w64ded.exe") do (
    if not defined SERVER if exist "%%~fF" "%SystemRoot%\System32\findstr.exe" /m /c:"prepareNavmeshes" "%%~fF" >nul 2>&1 && set "SERVER=%%~fF"
)
rem An older server would not know what to do, and open for players instead.
set "KNOWS="
if exist "!SERVER!" "%SystemRoot%\System32\findstr.exe" /m /c:"prepareNavmeshes" "!SERVER!" >nul 2>&1 && set "KNOWS=1"
if not defined KNOWS (
    echo The dedicated server of OpenBF2, bf2_w64ded.exe, is not here or is too old. Put it beside this file with its DLLs, or set BF2_SERVER.
    exit /b 2
)

rem The full names: with Git ahead in the PATH, "find" is another program.
"%SystemRoot%\System32\tasklist.exe" /fi "imagename eq BF2.exe" 2>nul | "%SystemRoot%\System32\find.exe" /i "BF2.exe" >nul
if not errorlevel 1 (
    echo Battlefield 2 is running: close it first.
    exit /b 2
)

if not defined MOD (
    echo Mods in "!GAME!\mods":
    for /d %%M in ("!GAME!\mods\*") do if exist "%%~M\Levels" echo   %%~nxM
    set /p "MOD=Which one? "
    set "ASKED=1"
)
if not defined MOD exit /b 2
if not exist "!GAME!\mods\!MOD!\Levels" (
    echo There is no mod "!MOD!" with levels in "!GAME!\mods".
    exit /b 2
)
if not defined LEVELS set "LEVELS=all"

echo Game:   !GAME!
echo Server: !SERVER!
pushd "!GAME!"
"!SERVER!" +modPath "mods/!MOD!" +noStatusMonitor 1 +prepareNavmeshes "!LEVELS!"
set "CODE=!ERRORLEVEL!"
popd
if defined ASKED pause
exit /b !CODE!
