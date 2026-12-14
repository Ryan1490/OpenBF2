# Windows x64 integration checks. Uses only the synthetic probe.
param([Parameter(Mandatory=$true)][string]$Monitor,[Parameter(Mandatory=$true)][string]$Probe)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root=Join-Path $env:TEMP ('obf2-check-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $root | Out-Null
function Assert-MonitorResult($condition,$name){
    if (-not $condition) { throw $name }
    Write-Output "OK $name"
}
function Invoke-MonitorCase($name,$enabled,$hud,$mode) {
    $dir=Join-Path $root $name
    New-Item -ItemType Directory $dir | Out-Null
    $conf=Join-Path $dir Diagnostics.con
    @("diagnostics.enabled $enabled","diagnostics.hud $hud","diagnostics.hotkey 0","diagnostics.historySeconds 5","diagnostics.afterSeconds 0") | Set-Content $conf -Encoding ASCII
    & $Monitor --config $conf --probe $Probe $mode
    Assert-MonitorResult ($LASTEXITCODE -eq 0) "$name exit"
    $files=@(Get-ChildItem $dir -Filter *.zip -Recurse)
    if (!$enabled) {
        Assert-MonitorResult ($files.Count -eq 0) 'disabled: no archive'
        return
    }
    if ($mode -eq 'marker') {
        Assert-MonitorResult ($files.Count -eq 2) 'one marker and one exit archive'
        $marked=Join-Path $dir 'marked'
        [IO.Compression.ZipFile]::ExtractToDirectory(($files | Sort-Object Name)[0].FullName,$marked)
        $rows=@(Get-Content (Join-Path $marked 'events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
        Assert-MonitorResult (@($rows | Where-Object e -eq 'marker').Count -eq 1) 'single marker'
        return
    }
    Assert-MonitorResult ($files.Count -eq 1) "$name archive"
    $out=Join-Path $dir 'read'
    [IO.Compression.ZipFile]::ExtractToDirectory($files[0].FullName,$out)
    $info=Get-Content (Join-Path $out 'manifest.json') -Raw | ConvertFrom-Json
    $events=@(Get-Content (Join-Path $out 'events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    $frames=@(Import-Csv (Join-Path $out 'frames.csv'))
    Assert-MonitorResult ($info.source -eq 'probe') 'clearly labeled data'
    Assert-MonitorResult ($info.invalid -eq 0) 'valid records'
    if ($mode -eq 'burst') {
        Assert-MonitorResult ($info.overwritten -eq 11808 -and $frames.Count -eq 8192) 'bounded buffer, exact losses'
        Assert-MonitorResult ($frames[0].f -eq 11809 -and $frames[-1].f -eq 20000) 'ring order'
    } else {
        Assert-MonitorResult ($frames.Count -eq 120) '120 frames'
        $h=@($events | Where-Object c -eq 'hud')
        if ($hud) {
            Assert-MonitorResult (($h.e -join ',') -eq 'spawn,health,hit,hit,health,death,spawn,hit,health') 'ordered HUD changes'
            Assert-MonitorResult ($h[4].blink -and !$h[-1].blink -and $h[-1].ratio -eq 1) 'health restored'
        } else { Assert-MonitorResult ($h.Count -eq 0) 'HUD disabled' }
    }
}
Invoke-MonitorCase disabled 0 1 normal
Invoke-MonitorCase normal 1 1 normal
Invoke-MonitorCase frames 1 0 normal
Invoke-MonitorCase overflow 1 1 burst
Invoke-MonitorCase marker 1 1 marker
Write-Output "Test data: $root"
