# [CHOSEN, not recovered] Runs the <number>.cmd files of a folder, several at a time, and prints the log of each that fails: the compile
# lines of renddx9.cmd. As many as CMAKE_BUILD_PARALLEL_LEVEL says, else one for each processor. The exit code is the number of failures.
param([Parameter(Mandatory = $true)][string]$Folder)
$most = 0
[void][int]::TryParse($env:CMAKE_BUILD_PARALLEL_LEVEL, [ref]$most)
if ($most -lt 1) { $most = [Environment]::ProcessorCount }
$files = @(Get-ChildItem -LiteralPath $Folder -Filter '*.cmd' | Sort-Object { [int]$_.BaseName } | ForEach-Object { $_.FullName })
$next = 0
$bad = 0
$running = @{}
while ($next -lt $files.Count -or $running.Count) {
    while ($next -lt $files.Count -and $running.Count -lt $most) {
        $start = New-Object System.Diagnostics.ProcessStartInfo 'cmd.exe', ('/d /c "{0}"' -f $files[$next])
        $start.UseShellExecute = $false
        $running[$files[$next]] = [System.Diagnostics.Process]::Start($start)
        $next++
    }
    foreach ($file in @($running.Keys)) {
        if (-not $running[$file].HasExited) { continue }
        if ($running[$file].ExitCode -ne 0) {
            $bad++
            Write-Host "  COMPILE FAIL $([IO.Path]::GetFileNameWithoutExtension($file))"
            $log = [IO.Path]::ChangeExtension($file, '.log')
            if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log | ForEach-Object { Write-Host $_ } }
        }
        $running[$file].Dispose()
        $running.Remove($file)
    }
    Start-Sleep -Milliseconds 15
}
exit $bad
