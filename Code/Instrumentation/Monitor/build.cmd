@echo off
setlocal
if "%~1"=="" exit /b 2
if not exist "%~1" mkdir "%~1" || exit /b 1
"%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /platform:x64 /optimize+ /r:System.IO.Compression.dll /out:"%~1\Monitor.exe" "%~dp0Monitor.cs" "%~dp0Video.cs" "%~dp0Settings.cs" "%~dp0Sound.cs" || exit /b 1
"%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /codepage:65001 /platform:x64 /optimize+ /r:System.Web.Extensions.dll /r:System.IO.Compression.dll /out:"%~1\MonitorMcp.exe" "%~dp0MonitorMcp.cs" "%~dp0Settings.cs" || exit /b 1
if not exist "%~1\Diagnostics.con" copy /y "%~dp0Diagnostics.con" "%~1\Diagnostics.con" >nul
if not exist "%~1\ArmorComponent.con" copy "%~dp0ArmorComponent.con" "%~1\ArmorComponent.con" >nul || exit /b 1
if not exist "%~1\HitDirection.con" copy "%~dp0HitDirection.con" "%~1\HitDirection.con" >nul || exit /b 1
exit /b 0
