# Run the surface-feeding sequence, or verify the last run with -CheckExisting.
# RunRiseCapture uses ProjectSavedDir(), which differs between editor and package.
param(
    [string]$GameExe,
    [switch]$Editor,
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($Editor) {
    if (!$GameExe) { $GameExe = 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
    $log = Join-Path $root 'Saved\Logs\EditorRiseCapture.log'
    $project = $root
} else {
    if (!$GameExe) {
        $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe'
    }
    $log = Join-Path $root 'Saved\Logs\PackagedRiseCapture.log'
    $bin = Split-Path -Parent ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameExe))
    if ($bin -match '[\\/]Binaries[\\/]Win64$') {
        $project = Split-Path -Parent (Split-Path -Parent $bin)
    } else {
        # The optional Windows launcher sits next to the LureGame directory.
        $project = Join-Path $bin 'LureGame'
    }
}
$folder = Join-Path $project 'Saved\Rise'
if (!$CheckExisting) {
    if (!(Test-Path -LiteralPath $GameExe -PathType Leaf)) { throw "Missing executable $GameExe" }
    [void][IO.Directory]::CreateDirectory($folder)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $log))
    $arguments = '-LureRiseCapture -RenderOffscreen -nosplash -unattended -nop4 -nosound -UseFixedTimeStep -fps=30 -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    if ($Editor) { $arguments = '"' + (Join-Path $root 'LureGame.uproject') + '" -game ' + $arguments }
    $launchUtc = [DateTime]::UtcNow
    $process = Start-Process -FilePath $GameExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(300000)) {
        if (!$process.HasExited) { $process.Kill() }
        throw "Rise capture exceeded five minutes. See $log"
    }
    if ($process.ExitCode -ne 0) { throw "Rise capture exited with $($process.ExitCode). See $log" }
}

$logFile = Get-Item -LiteralPath $log
$lines = Get-Content -LiteralPath $log -Encoding UTF8
if (!$lines -or $lines[0] -notmatch 'Log file open, (.+)$') { throw "Missing log start in $log" }
$opened = [DateTime]::ParseExact($Matches[1].Trim(), 'MM/dd/yy HH:mm:ss', [CultureInfo]::InvariantCulture)
$startUtc = [DateTime]::SpecifyKind($opened, [DateTimeKind]::Local).ToUniversalTime()
if (!$CheckExisting) {
    if ($logFile.LastWriteTimeUtc -lt $launchUtc) { throw "Stale capture log $log" }
    if ($launchUtc -gt $startUtc) { $startUtc = $launchUtc }
}
$bad = $lines -match 'Fatal error|Assertion failed|Ensure condition failed|Unhandled Exception|: Error:|Failed to compile Material|\b(?:LURE_\w+|RISE_CAPTURE)\b.*\bFAIL\b|\bfailures=[1-9]|ENCOUNTER_LOST|staged fish'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
if (!($lines -match 'LogExit: Exiting\.') -or $lines[-1] -notmatch 'Log file closed,') {
    throw "Rise capture did not exit cleanly. See $log"
}
$command = @($lines -match '^LogInit: Command Line:')
if ($command.Count -ne 1 -or $command[0] -match '\s-nullrhi(\s|$)') { throw "Missing rendered capture command in $log" }
foreach ($flag in 'LureRiseCapture','UseFixedTimeStep','fps=30','RenderOffscreen') {
    if ($command[0] -notmatch "\s-$flag(\s|$)") { throw "Expected -$flag in $log" }
}

# Require one uninterrupted, naturally triggered encounter. A neighbouring
# fish may take the lure, so the species does not have to match RISE_AIM.
$events = @($lines -match '\b(?:RISE_FRAME|RISE_AIM|RISE_CAPTURE|ENCOUNTER_BITE|ENCOUNTER_HOOK|ENCOUNTER_LANDED)\s+')
$expected = @(
    'RISE_FRAME Water game=\d+\.\d+'
    'RISE_AIM species=[0-3] target=.+'
    'RISE_FRAME Aim game=\d+\.\d+'
    'RISE_FRAME Splash game=\d+\.\d+'
    'ENCOUNTER_BITE species=[0-3] window=\d+\.\d+ natural=true'
    'ENCOUNTER_HOOK quality=\d+\.\d+ weight=\d+\.\d+ distance=\d+\.\d+'
    'RISE_FRAME Window game=\d+\.\d+'
    'RISE_FRAME Lift game=\d+\.\d+'
    'ENCOUNTER_LANDED time=\d+\.\d+ score=\d+ xp=\d+'
    'RISE_FRAME Catch game=\d+\.\d+'
    'RISE_FRAME Book game=\d+\.\d+'
    'RISE_CAPTURE PASS catches=1 pumps=[1-9]\d* marks=1 frames=7'
)
if ($events.Count -ne $expected.Count) {
    throw "Expected $($expected.Count) encounter and screenshot events, found $($events.Count) in $log"
}
$shots = @()
for ($i = 0; $i -lt $expected.Count; ++$i) {
    if ($events[$i] -notmatch "\b$($expected[$i])\s*$") { throw "Expected $($expected[$i]), got $($events[$i])" }
    if ($events[$i] -match '\bRISE_FRAME (\w+) game=') { $shots += $Matches[1] }
}
$seen = @{}
Add-Type -AssemblyName System.Drawing
foreach ($shot in $shots) {
    $png = Get-Item -LiteralPath (Join-Path $folder "$shot.png")
    if ($png.LastWriteTimeUtc -lt $startUtc -or $png.LastWriteTimeUtc -gt $logFile.LastWriteTimeUtc.AddSeconds(1)) {
        throw "$($png.FullName) does not belong to the run in $log"
    }
    $bitmap = [Drawing.Bitmap]::new($png.FullName)
    try {
        if ($bitmap.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid -or
            $bitmap.Width -ne 1600 -or $bitmap.Height -ne 900) {
            throw "Expected a 1600 x 900 PNG at $($png.FullName)"
        }
        $colors = @{}
        for ($y = 25; $y -lt 900; $y += 50) {
            for ($x = 25; $x -lt 1600; $x += 50) {
                $colors[$bitmap.GetPixel($x,$y).ToArgb()] = $true
            }
        }
        if ($colors.Count -lt 32) { throw "Blank or uniform rise frame $shot" }
    } finally { $bitmap.Dispose() }
    $hash = (Get-FileHash -LiteralPath $png.FullName -Algorithm SHA256).Hash
    if ($seen.ContainsKey($hash)) { throw "Identical rise frames $($seen[$hash]) and $shot" }
    $seen[$hash] = $shot
    Write-Output "1600 x 900 PNG   $($png.FullName)"
}
Write-Output "Verified $($shots.Count) distinct rise frames, a natural catch, a pump and a clean exit in $log"
