<#
.SYNOPSIS
Measure the packaged UE trail route at 1600x900 using real frame intervals.
.EXAMPLE
.\Tools\MeasureLurePerformance.ps1 -Label River -GameExe 'D:\LureGame\Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe' -CompareTo .\Docs\Trails-Performance.csv
.EXAMPLE
.\Tools\MeasureLurePerformance.ps1 -CheckExisting .\Saved\Performance\River-20261213-120000-000
.NOTES
Pass the inner Development exe. -Quality 0, 1 or 2 selects a trail profile
and sets UE scalability for legacy builds. Omit it to use the game default.
Use -FixedResolution for a like-for-like comparison against the old package.
DynamicPct is UE's estimated primary 3D screen percentage, blank without
valid dynamic resolution telemetry. The output stays 1600x900. Power mode,
GPU contention, shader cache, the frame cap and other apps affect results.
Use the same machine/settings. Repeat runs when comparing small differences.
RenderOffscreen has no display present or controller latency measurement.
Keep Run.json, Game.log, Screens and Saved/Profiling/CSV together for replay.
RouteRaw includes PNG stalls. Other windows exclude the frame requesting each
PNG and frame intervals starting within the next 0.6 s. Over33ms means slower
than 30 fps (>1000/30 ms). FPS is total frames divided by total measured time.
OtherUEAtStart counts matching processes including launcher stubs. They may
exit at any point, so this is a warning flag and not a GPU utilisation metric.
#>
[CmdletBinding()]
param(
    [string]$GameExe,
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Label = 'Trails',
    [ValidateRange(-1,2)][int]$Quality = -1,
    [switch]$FixedResolution,
    [string]$OutputRoot,
    [string]$CheckExisting,
    [string]$CompareTo
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$culture = [Globalization.CultureInfo]::InvariantCulture
$csvOptions = @{ Encoding='UTF8' }
if ($PSVersionTable.PSVersion.Major -lt 6) { $csvOptions.NoTypeInformation = $true }

function Get-LureExternalLoad {
    Get-Process -Name 'LureGame*','UnrealEditor*','ShaderCompileWorker*' -ErrorAction SilentlyContinue |
        Select-Object Name,Id,CPU,WorkingSet64
}

if (!$CheckExisting) {
    if (!$GameExe) { $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe' }
    $exe = (Get-Item -LiteralPath $GameExe).FullName
    if ($exe -notmatch '[\\/]Binaries[\\/]Win64[\\/]LureGame[^\\/]*\.exe$') {
        throw 'Provide the inner packaged LureGame/Binaries/Win64 executable.'
    }
    if (!$OutputRoot) { $OutputRoot = Join-Path $root 'Saved\Performance' }
    $dirName = $Label + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
    $run = (New-Item -ItemType Directory -Path (Join-Path $OutputRoot $dirName)).FullName
    $screens = Join-Path $run 'Screens'
    [void][IO.Directory]::CreateDirectory($screens)
    $log = Join-Path $run 'Game.log'
    $commands = 'csv.FramesToBuffer 32,csvprofile START'
    if ($Quality -ge 0) { $commands = "Scalability $Quality," + $commands }
    # UE's UserDir also moves GameUserSettings.ini and Profiling/CSV. The
    # capture flag gates game save I/O, and LureTrailOutput separates the PNGs.
    $arguments = '-LureTrailCapture -RenderOffscreen -windowed -ResX=1600 -ResY=900 -ForceRes -unattended -nosplash -nop4 -nosound -csvCompression=0' +
        ' -ExecCmds="' + $commands + '" -UserDir="' + $run + '" -LureTrailOutput="' + $screens + '" -abslog="' + $log + '"'
    if ($Quality -ge 0) { $arguments += " -LureQuality=$Quality" }
    if ($FixedResolution) { $arguments += ' -LureFixedResolution' }
    $meta = [ordered]@{
        Exe=$exe; Hash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
        Arguments=$arguments; Start=(Get-Date).ToString('o'); External=@(Get-LureExternalLoad)
    }
    if ($meta.External.Count) { Write-Warning 'Other game or UE processes detected. They will be left running.' }
    $process = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $meta.Process = $process.Id
    $manifest = Join-Path $run 'Run.json'
    $meta | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifest -Encoding UTF8
    Write-Host "Capture PID $($process.Id)  $run"
    if (!$process.WaitForExit(300000)) {
        # Only the process handle returned by this invocation. Never stop by name.
        if (!$process.HasExited) { $process.Kill() }
        throw "Capture exceeded five minutes. Inspect $log"
    }
    [string]$process.ExitCode | Set-Content -LiteralPath (Join-Path $run 'ExitCode.txt') -Encoding ASCII
    $meta.ExternalAtExit = @(Get-LureExternalLoad)
    $meta | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifest -Encoding UTF8
} else {
    $run = (Get-Item -LiteralPath $CheckExisting).FullName
    $screens = Join-Path $run 'Screens'
    $log = Join-Path $run 'Game.log'
}
$manifest = Get-Content -LiteralPath (Join-Path $run 'Run.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$exitCode = (Get-Content -LiteralPath (Join-Path $run 'ExitCode.txt') -Raw).Trim()
$logText = Get-Content -LiteralPath $log -Raw -Encoding UTF8
if ($exitCode -ne '0' -or $logText -notmatch 'TRAIL_CAPTURE COMPLETE count=9\b' -or
    $logText -notmatch 'ENCOUNTER_BITE .*natural=true' -or $logText -notmatch 'LogExit: Exiting' -or
    $logText -match 'Fatal error|: Error:|TRAIL_CAPTURE timeout|LURE_\S+ FAIL\b') {
    throw "Incomplete or failed trail run, exit $exitCode. Inspect $log"
}
if ($logText -notmatch '\[\s*(\d+)\]LogCsvProfiler: Display: Capture Starting') { throw "Missing UE CSV profiler start in $log" }
$firstFrame = [int]$Matches[1]
$levels = [regex]::Matches($logText,'Section \[ViewDistanceQuality@(\d+)\]')
if (!$levels.Count) { throw "Could not recover quality from $log" }
$level = [int]$levels[$levels.Count-1].Groups[1].Value
$adaptive = 0
$range = ''
if ($logText -match 'LURE_GRAPHICS profile=(\d+) adaptive=(\d+) target=\d+ range=([.\d]+)') {
    $level = [int]$Matches[1]
    $adaptive = [int]$Matches[2]
    $range = $Matches[3]
}
if ($manifest.Arguments -match '-LureFixedResolution' -and $adaptive) { throw "Fixed resolution not applied. Inspect $log" }
if ($manifest.Arguments -match 'Scalability (\d+),' -and $level -ne [int]$Matches[1]) { throw "Requested quality not applied. Inspect $log" }
$gpu = [regex]::Match($logText,'Metadata set : gpu="([^"]+)"').Groups[1].Value
$target = [regex]::Match($logText,'Metadata set : targetframerate="(\d+)"').Groups[1].Value
$cpu = [regex]::Match($logText,'LogInit: OS: .*CPU: ([^,]+), GPU:').Groups[1].Value.Trim()
$markers = [ordered]@{}
foreach ($name in 'Map','Workshop','Notes','Path','Arrival','Hidden','Follow','Strike','Mist') {
    if ($logText -notmatch ("\[\s*(\d+)\]LogTemp: Display: TRAIL_CAPTURE frame=$name game=([\d.]+)")) {
        throw "Missing $name in $log"
    }
    $markers[$name] = [pscustomobject]@{ Frame=[int]$Matches[1]; Time=[double]::Parse($Matches[2],$culture) }
    # Check the actual viewport size from the PNG's big-endian IHDR.
    $png = [IO.File]::OpenRead((Join-Path $screens "$name.png"))
    try {
        $header = New-Object byte[] 24
        if ($png.Read($header,0,24) -ne 24 -or [BitConverter]::ToString($header,16,8) -ne '00-00-06-40-00-00-03-84') {
            throw "Expected a 1600x900 PNG for $name"
        }
    } finally { $png.Dispose() }
}

# UE 5.8 CsvProfiler.cpp UpdateFrameTime measures between logical frames after
# the frame limiter. ContinuousWrites streams rows until the route exits.
# There is no STOP at exit. Ignore the unflushed tail and require the entire
# comparison window. Late stat columns are appended; initial indices are stable.
$files = @(Get-ChildItem -LiteralPath (Join-Path $run 'Saved\Profiling\CSV') -Filter '*.csv' -File)
if ($files.Count -ne 1) { throw "Expected one isolated UE CSV in $run" }
$raw = [IO.File]::ReadAllLines($files[0].FullName)
$columns = $raw[0].Split(',')
$dynamicColumn = [Array]::IndexOf($columns,'DynamicResolutionPercentage')
$index = @{}
foreach ($column in 'FrameTime','GameThreadTime','RenderThreadTime','GPUTime','RHIThreadTime','RHI/DrawCalls','RHI/PrimitivesDrawn') {
    $index[$column] = [Array]::IndexOf($columns,$column)
    if ($index[$column] -lt 0) { throw "Missing $column in $($files[0].Name)" }
}
$elapsed = 0.0
$frames = for ($i=1; $i -lt $raw.Length; $i++) {
    $row = $raw[$i].Split(',')
    if ($row[0] -eq 'EVENTS') { break }
    if ($i -eq $raw.Length-1) { break } # final row can end mid-value
    if ($row.Length -lt $columns.Length) { throw "Truncated CSV row $i" }
    $ms = [double]::Parse($row[$index.FrameTime],$culture)
    if ([double]::IsNaN($ms) -or [double]::IsInfinity($ms) -or $ms -lt 0) { throw "Bad FrameTime at $i" }
    $elapsed += $ms/1000.0
    $renderPct = if ($dynamicColumn -ge 0) { [double]::Parse($row[$dynamicColumn],$culture) }
    [pscustomobject]@{
        Frame=$i-1+$firstFrame; Seconds=[math]::Round($elapsed,5); Ms=$ms
        GameMs=[double]::Parse($row[$index.GameThreadTime],$culture)
        RenderMs=[double]::Parse($row[$index.RenderThreadTime],$culture)
        GpuMs=[double]::Parse($row[$index.GPUTime],$culture)
        RhiMs=[double]::Parse($row[$index.RHIThreadTime],$culture)
        Draws=[double]::Parse($row[$index['RHI/DrawCalls']],$culture)
        Primitives=[double]::Parse($row[$index['RHI/PrimitivesDrawn']],$culture)
        DynamicPct=$renderPct
        Screenshot=''
    }
}
if ($elapsed -lt 63.5) { throw "Only $elapsed seconds of complete frames. The comparison needs 63.5." }
if ($adaptive -and $dynamicColumn -lt 0) { Write-Warning 'Adaptive requested but no dynamic screen percentage in initial UE CSV header.' }

# UE's log uses the game frame modulo 1000. Anchor every observed screenshot
# using both that value and the route's elapsed clock. The stall appears on
# the next FrameTime. Do not remove arbitrary slow frames from the results.
foreach ($name in $markers.Keys) {
    $shot = $markers[$name]
    if ($shot.Time -gt $elapsed) { continue }
    $closest = $null
    for ($j=($shot.Frame-$firstFrame+1000)%1000; $j -lt $frames.Count; $j+=1000) {
        if ([math]::Abs($frames[$j].Seconds-$shot.Time) -lt .25) { $closest=$j; break }
    }
    if ($null -eq $closest) { throw "CSV clock does not match $name at $($shot.Time)s. Verify $log" }
    $end = $frames[$closest].Seconds + .6
    for ($j=$closest; $j -lt $frames.Count -and ($frames[$j].Seconds-$frames[$j].Ms/1000) -lt $end; $j++) {
        $frames[$j].Screenshot = $name
    }
}
$frames | Export-Csv @csvOptions -LiteralPath (Join-Path $run 'Frames.csv')

function Get-LurePercentile([double[]]$Sorted,[double]$Fraction) {
    return [math]::Round($Sorted[[int][math]::Ceiling($Sorted.Length*$Fraction)-1],2)
}
function Get-LureMedian([double[]]$Values) {
    [array]::Sort($Values)
    return Get-LurePercentile $Values .50
}
function Measure-LureWindow([string]$Id,[double]$Start,[double]$End,[bool]$IncludeShots=$false) {
    $sample = @(foreach ($frame in $frames) {
        if ($frame.Seconds -ge $Start -and $frame.Seconds -lt $End -and ($IncludeShots -or !$frame.Screenshot)) { $frame }
    })
    if ($sample.Count -lt 30) { throw "Too few frames for $Id" }
    [double[]]$times = $sample.Ms
    [array]::Sort($times)
    if ($times[0] -le 0) { throw "Zero time in $Id" }
    $stats = $times | Measure-Object -Average -Maximum
    [double[]]$pct = @(foreach ($frame in $sample) { if ($frame.DynamicPct -gt 0) { $frame.DynamicPct } })
    [array]::Sort($pct)
    [pscustomobject][ordered]@{
        Window=$Id; StartS=$Start; EndS=$End; IncludesScreens=$IncludeShots
        Frames=$times.Count; FPS=[math]::Round(1000.0/$stats.Average,2)
        MeanMs=[math]::Round($stats.Average,2); P50ms=(Get-LurePercentile $times .5)
        P95ms=(Get-LurePercentile $times .95); P99ms=(Get-LurePercentile $times .99)
        MaxMs=[math]::Round($stats.Maximum,2)
        Over33ms=@($times -gt (1000.0/30)).Count; Over50ms=@($times -gt 50).Count
        Over100ms=@($times -gt 100).Count
        GameP50ms=(Get-LureMedian $sample.GameMs); RenderP50ms=(Get-LureMedian $sample.RenderMs)
        GpuP50ms=(Get-LureMedian $sample.GpuMs); GpuP95ms=(Get-LurePercentile ([double[]]($sample.GpuMs | Sort-Object)) .95)
        RhiP50ms=(Get-LureMedian $sample.RhiMs); DrawsP50=(Get-LureMedian $sample.Draws)
        PrimitivesP50=(Get-LureMedian $sample.Primitives)
        Quality=$level; TargetFPS=$target; Size='1600x900'; Adaptive=$adaptive; RangePct=$range
        DynamicPctP05=$(if ($pct.Count) { Get-LurePercentile $pct .05 })
        DynamicPctP50=$(if ($pct.Count) { Get-LurePercentile $pct .50 })
        DynamicPctP95=$(if ($pct.Count) { Get-LurePercentile $pct .95 })
        CPU=$cpu; GPU=$gpu; OtherUEAtStart=@($manifest.External).Count
        Started=([DateTimeOffset]$manifest.Start).ToString('o',$culture); BuildSHA256=$manifest.Hash
    }
}
# Use matched time windows, independent of frame rate. Route preserves natural
# traversal, switching and PSO stalls. RouteRaw includes the PNG readbacks too.
$summary = @(
    Measure-LureWindow RouteRaw 10.5 63.5 $true
    Measure-LureWindow Route 10.5 63.5
    Measure-LureWindow Menus 1.5 9.0
    Measure-LureWindow OrangeTrail 10.5 25.4
    Measure-LureWindow Dusk 27.8 34.8
    Measure-LureWindow BlueTrail 35.8 63.5
)
$out = Join-Path $run 'Summary.csv'
if ($CompareTo) {
    $base = @(Import-Csv -LiteralPath $CompareTo -Encoding UTF8)
    $changes = foreach ($value in $summary) {
        $old = @($base | Where-Object { $_.Window -eq $value.Window })
        if ($old.Count -ne 1) { throw "Expected one $($value.Window) baseline row" }
        $old = $old[0]
        if ([double]$old.StartS -ne $value.StartS -or [double]$old.EndS -ne $value.EndS -or
            $old.IncludesScreens -ne [string]$value.IncludesScreens -or $old.Size -ne $value.Size) {
            throw "Incompatible window $($value.Window)"
        }
        [pscustomobject][ordered]@{
            Window=$value.Window; OldFPS=$old.FPS; NewFPS=$value.FPS
            FPSchangePct=[math]::Round(100*($value.FPS/[double]$old.FPS-1),2)
            OldP95ms=$old.P95ms; NewP95ms=$value.P95ms
            P95changePct=[math]::Round(100*($value.P95ms/[double]$old.P95ms-1),2)
            OldP99ms=$old.P99ms; NewP99ms=$value.P99ms
            OldOver33ms=$old.Over33ms; NewOver33ms=$value.Over33ms
            OldOver50ms=$old.Over50ms; NewOver50ms=$value.Over50ms
            OldGpuP50ms=$old.GpuP50ms; NewGpuP50ms=$value.GpuP50ms
            OldQuality=$old.Quality; NewQuality=$value.Quality
            OldAdaptive=$old.Adaptive; NewAdaptive=$value.Adaptive
            OldDynamicPctP50=$old.DynamicPctP50; NewDynamicPctP50=$value.DynamicPctP50
        }
    }
    foreach ($field in 'Quality','TargetFPS','CPU','GPU','OtherUEAtStart','Adaptive') {
        if ($base[0].$field -ne [string]$summary[0].$field) {
            Write-Warning "$field differs from baseline ($($base[0].$field) vs $($summary[0].$field))."
        }
    }
    $changes | Export-Csv @csvOptions -LiteralPath (Join-Path $run 'Changes.csv')
    $changes | Format-Table Window,OldFPS,NewFPS,FPSchangePct,OldP95ms,NewP95ms,P95changePct
}
$summary | Export-Csv @csvOptions -LiteralPath $out
$summary | Format-Table Window,Frames,FPS,P95ms,P99ms,MaxMs,Over33ms,Over50ms,GpuP50ms,GameP50ms
Write-Host ("UE samples={0}, seconds={1:N2}, quality={2}. Summary {3}" -f $frames.Count,$elapsed,$level,$out)
