# Windows x64 integration checks. Uses only the synthetic probe.
param([Parameter(Mandatory=$true)][string]$Monitor,[Parameter(Mandatory=$true)][string]$Probe,[switch]$Video)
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
    if ($mode -eq 'video') { Add-Content $conf 'diagnostics.video.enabled 1' -Encoding ASCII }
    if ($mode -eq 'marker') {
        Add-Content $conf @('diagnostics.sound 1','diagnostics.soundObject test','diagnostics.soundFamily heavy') -Encoding ASCII
    }
    if ($mode -in 'visibility','video') { Add-Content $conf @('diagnostics.visibility 1','diagnostics.terrain 1','diagnostics.control 1','diagnostics.camera 1') -Encoding ASCII }
    if ($mode -eq 'bots') {
        Add-Content $conf @('diagnostics.bots 1','diagnostics.bots.behaviour 1','diagnostics.frames 0','diagnostics.process 0','diagnostics.focus 0') -Encoding ASCII
    }
    if ($mode -eq 'terrain') { Add-Content $conf 'diagnostics.terrain 1' -Encoding ASCII }
    $extra=@()
    if ($name -in 'watch','frames','off') {
        $profileFile=Join-Path $dir 'Probe.con'
        $extra=@('--profile',$profileFile)
        Set-Content $profileFile @('diagnostics.watchHUD DemoAngle','diagnostics.watchHUD DemoAngle',
            'diagnostics.watchHUD DemoFlag','diagnostics.watchHUD DemoInt','diagnostics.watchHUD Missing',
            'diagnostics.watchHz 60','diagnostics.changesOnly 1') -Encoding ASCII
        if ($name -eq 'watch') { Add-Content $conf 'diagnostics.visibility 1' -Encoding ASCII }
        if ($name -eq 'off') { Add-Content $conf 'diagnostics.watchEnabled 0' -Encoding ASCII }
    }
    if ($mode -in 'quad','video') { Add-Content $conf 'diagnostics.quadtree 1' -Encoding ASCII }
    & $Monitor --config $conf --probe $Probe $mode @extra
    Assert-MonitorResult ($LASTEXITCODE -eq 0) "$name exit"
    $files=@(Get-ChildItem $dir -Filter *.zip -Recurse)
    if (!$enabled) {
        Assert-MonitorResult ($files.Count -eq 0) 'disabled: no archive'
        return
    }
    if ($mode -eq 'marker' -or $mode -eq 'video') {
        Assert-MonitorResult ($files.Count -eq 2) 'one marker and one exit archive'
        $marked=Join-Path $dir 'marked'
        [IO.Compression.ZipFile]::ExtractToDirectory(($files | Sort-Object Name)[0].FullName,$marked)
        $rows=@(Get-Content (Join-Path $marked 'events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
        Assert-MonitorResult (@($rows | Where-Object e -eq 'marker').Count -eq 1) 'single marker'
        if ($mode -eq 'marker') {
            $catalog=@(Import-Csv (Join-Path $marked 'SoundClasses.csv'))
            $sounds=@(Import-Csv (Join-Path $marked 'SoundEvents.csv'))
            $warnings=Get-Content (Join-Path $marked 'SoundWarnings.log') -Raw -Encoding UTF8
            $manifest=Get-Content (Join-Path $marked 'manifest.json') -Raw | ConvertFrom-Json
            Assert-MonitorResult ($manifest.sound -and $manifest.soundRows -eq $sounds.Count) 'sound manifest'
            Assert-MonitorResult ($catalog.Count -eq 1 -and $catalog[0].template -eq 'Test_Fire1P' -and $warnings.Contains('1P et 3P')) 'sound filters retain sibling evidence'
            Assert-MonitorResult ($catalog[0].requests -eq 2 -and $catalog[0].voices -eq 1 -and $catalog[0].positive_levels -eq 1) 'sound counts'
            Assert-MonitorResult (($sounds.stage -join ',') -eq 'request,no_voice,request,voice,level' -and $sounds[4].distance_m -eq 25) 'sound voice refusal and measured level'
            return
        }
        $incident=Get-Content (Join-Path $marked 'manifest.json') -Raw | ConvertFrom-Json
        Assert-MonitorResult ($incident.videoFrames -gt 0 -and $incident.reason -eq 'marker') 'video on marker'
        Assert-MonitorResult ($incident.visibilityRows -gt 0 -and (Test-Path (Join-Path $marked 'visibility.csv'))) 'visibility and video together on marker'
        $files=@(($files | Sort-Object Name)[-1])
    }
    Assert-MonitorResult ($files.Count -eq 1) "$name archive"
    $out=Join-Path $dir 'read'
    [IO.Compression.ZipFile]::ExtractToDirectory($files[0].FullName,$out)
    $info=Get-Content (Join-Path $out 'manifest.json') -Raw | ConvertFrom-Json
    Assert-MonitorResult (!(Test-Path (Join-Path $out 'Sound*.csv')) -and !(Test-Path (Join-Path $out 'SoundWarnings.log'))) 'sound disabled by default'
    if ($name -eq 'watch') {
        $catalog=@(Import-Csv (Join-Path $out 'variables.csv'))
        $values=@(Import-Csv (Join-Path $out 'watch.csv'))
        Assert-MonitorResult ($catalog.Count -eq 4 -and ($catalog | Where-Object type -eq unknown).variable -eq 'hud.Missing') 'unknown reported and text excluded'
        Assert-MonitorResult (($values | Where-Object variable -eq hud.DemoAngle).value -join ',' -eq '0.25,1.5,1.5') 'changes and registry reset'
        Assert-MonitorResult (($values | Where-Object variable -eq hud.DemoFlag).value -join ',' -eq '0,1,1') 'boolean history'
        Assert-MonitorResult ($values.Count -eq 8 -and $values[2].value -eq '-16777217' -and !$info.invalid) 'exact integer and no duplicate'
        return
    }
    Assert-MonitorResult (!(Test-Path (Join-Path $out 'watch.csv'))) 'watch inactive'
    if ($mode -in 'quad','video') {
        $tree=@(Import-Csv (Join-Path $out 'quadtree.csv'))
        $planes=@(Import-Csv (Join-Path $out 'planes.csv'))
        $edge=@(Import-Csv (Join-Path $out 'frustum.csv'))
        Assert-MonitorResult ($edge[0].dirty -eq 1 -and $edge[0].a -eq 4 -and $edge[0].b -eq 5 -and $edge[0].far -eq 500) 'source edge and dirty flag'
        $tracked=@(Import-Csv (Join-Path $out 'tracked.csv'))
        Assert-MonitorResult ($info.monitorVersion -eq '5.1.1' -and $tree.Count -eq 1 -and $tree[0].pruned -eq 2 -and $tree[0].registered -eq 17) 'tree totals'
        Assert-MonitorResult ($planes.Count -eq 1 -and $planes[0].d -eq -50 -and $planes[0].pruned -eq 2) 'projection and rejection plane'
        Assert-MonitorResult ($tracked[0].object_id -eq 43 -and $tracked[0].state -eq 'pruned' -and $tracked[0].margin -eq 12 -and $tracked[0].node_x -eq 70 -and $tracked[0].pass -eq 2) 'vehicle branch and margin'
        if ($mode -eq 'quad') {
            Assert-MonitorResult (!(Test-Path (Join-Path $out 'visibility.csv')) -and !(Test-Path (Join-Path $out 'stages.csv'))) 'independent quadtree switch'
            return
        }
    } else { Assert-MonitorResult (!(Test-Path (Join-Path $out 'quadtree.csv'))) 'quadtree off' }
    $events=@(Get-Content (Join-Path $out 'events.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    if ($mode -eq 'bots') {
        $bots=@(Import-Csv (Join-Path $out 'bots.csv'))
        Assert-MonitorResult ($bots.Count -eq 3 -and $bots[0].behaviour -eq 7 -and $bots[0].player_id -eq 9) 'local AI decision'
        Assert-MonitorResult ($bots[1].speed -gt 0 -and $bots[2].alive -eq 0 -and !$bots[2].speed -and !$bots[2].behaviour) 'motion and death'
        foreach($file in 'frames.csv','process.csv','stages.csv','visibility.csv','rejections.csv','capture.mp4') {
            Assert-MonitorResult (!(Test-Path (Join-Path $out $file))) "disabled $file"
        }
        Assert-MonitorResult (!$events.Count) 'no focus or HUD in bots only mode'
        return
    }
    Assert-MonitorResult (!(Test-Path (Join-Path $out 'bots.csv'))) 'bot monitoring off'
    if ($mode -eq 'terrain') {
        $s=@(Import-Csv (Join-Path $out 'stages.csv'))
        Assert-MonitorResult ($s.Count -eq 1 -and $s[0].kind -eq 'terrain' -and !(Test-Path (Join-Path $out 'visibility.csv'))) 'independent terrain switch'
        return
    }
    $frames=@(Import-Csv (Join-Path $out 'frames.csv'))
    Assert-MonitorResult ($info.source -eq 'probe') 'clearly labeled data'
    Assert-MonitorResult ($info.invalid -eq 0) 'valid records'
    if ($mode -in 'visibility','video') {
        $vis=@(Import-Csv (Join-Path $out 'visibility.csv'))
        Assert-MonitorResult ($info.schema -eq 3 -and $vis.Count -eq $info.visibilityRows) 'visibility schema'
        Assert-MonitorResult ($vis[0].kind -eq 'camera' -and $vis[0].distance -eq 5) 'controlled object distance'
        Assert-MonitorResult ($vis[1].kind -eq 'grid' -and $vis[1].far -eq 500) 'grid far plane'
        Assert-MonitorResult ($vis[2].decision -eq 'fade_zero' -and $vis[2].distance -eq 10 -and $vis[2].object_id -eq 42 -and $vis[2].template -eq 'test_pco') 'vehicle decision'
        Assert-MonitorResult ($vis[3].decision -eq 'accepted' -and $vis[3].fade -eq '0.5' -and $vis[3].f -eq 1) 'partial fade and frame alignment'
        Assert-MonitorResult ($info.visibilityOmitted -eq 2) 'bounded visibility'
        $stages=@(Import-Csv (Join-Path $out 'stages.csv'))
        $rejects=@(Import-Csv (Join-Path $out 'rejections.csv'))
        Assert-MonitorResult ($rejects[0].object_id -eq 99 -and $rejects[0].reason -eq 'binary_predicate') 'pre-fade rejection'
        Assert-MonitorResult ($stages[0].kind -eq 'control' -and $stages[0].object_id -eq 25 -and $stages[0].template -eq 'sample') 'controlled identity'
        Assert-MonitorResult ($stages[1].kind -eq 'spatial' -and $stages[1].binary -eq 62 -and $stages[1].quad -eq 7 -and $stages[1].outside -eq 3) 'spatial accounting'
        Assert-MonitorResult ($stages[-2].kind -eq 'terrain' -and $stages[-2].batches -eq 19) 'terrain counter'
        Assert-MonitorResult ($stages[-1].kind -eq 'control' -and $stages[-1].object_id -eq '' -and @($stages | Where-Object kind -eq 'control').Count -eq 2) 'control loss without duplicates'
    } else { Assert-MonitorResult (!(Test-Path (Join-Path $out 'visibility.csv'))) 'visibility disabled' }
    if ($mode -eq 'video') {
        Assert-MonitorResult ($info.video -eq 'recorded') 'hardware encoding active'
        $stamps=@(Import-Csv (Join-Path $out 'video.csv'))
        Assert-MonitorResult ($stamps.Count -eq $info.videoFrames -and $stamps.Count -gt 0) 'one timestamp per picture'
        Assert-MonitorResult ($stamps[0].key -eq 1 -and [double]$stamps[0].video_s -eq 0 -and [double]$stamps[-1].t -le $info.end) 'keyframe and common timebase'
        Assert-MonitorResult ((Get-Item (Join-Path $out 'capture.mp4')).Length -gt 0) 'non-empty MP4'
    } else { Assert-MonitorResult ($info.video -eq 'disabled') 'no video by default' }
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
Invoke-MonitorCase watch 1 1 normal
Invoke-MonitorCase off 1 1 normal
Invoke-MonitorCase quad 1 0 quad
Invoke-MonitorCase normal 1 1 normal
Invoke-MonitorCase frames 1 0 normal
Invoke-MonitorCase visibility 1 0 visibility
Invoke-MonitorCase bots 1 0 bots
Invoke-MonitorCase terrain 1 0 terrain
Invoke-MonitorCase overflow 1 1 burst
Invoke-MonitorCase marker 1 1 marker
if ($Video) { Invoke-MonitorCase video 1 1 video }
Write-Output "Test data: $root"
