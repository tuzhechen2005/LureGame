# Run the forecast and giant pike sequence, or verify the last run with -CheckExisting.
# RunCurrentCapture uses ProjectSavedDir(), which differs between editor and package.
param(
    [string]$GameExe,
    [switch]$Editor,
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($Editor) {
    if (!$GameExe) { $GameExe = 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
    $log = Join-Path $root 'Saved\Logs\EditorCurrentCapture.log'
    $project = $root
} else {
    if (!$GameExe) {
        $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe'
    }
    $log = Join-Path $root 'Saved\Logs\PackagedCurrentCapture.log'
    $bin = Split-Path -Parent ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameExe))
    if ($bin -match '[\\/]Binaries[\\/]Win64$') {
        $project = Split-Path -Parent (Split-Path -Parent $bin)
    } else {
        # The optional Windows launcher sits next to the LureGame directory.
        $project = Join-Path $bin 'LureGame'
    }
}
$folder = Join-Path $project 'Saved\Current'
if (!$CheckExisting) {
    if (!(Test-Path -LiteralPath $GameExe -PathType Leaf)) { throw "Missing executable $GameExe" }
    [void][IO.Directory]::CreateDirectory($folder)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $log))
    $arguments = '-LureCurrentCapture -RenderOffscreen -nosplash -unattended -nop4 -nosound -UseFixedTimeStep -fps=30 -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    if ($Editor) { $arguments = '"' + (Join-Path $root 'LureGame.uproject') + '" -game ' + $arguments }
    $launchUtc = [DateTime]::UtcNow
    $process = Start-Process -FilePath $GameExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(300000)) {
        if (!$process.HasExited) { $process.Kill() }
        throw "Current capture exceeded five minutes. See $log"
    }
    if ($process.ExitCode -ne 0) { throw "Current capture exited with $($process.ExitCode). See $log" }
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
$bad = $lines -match 'Fatal error|Assertion failed|Ensure condition failed|Unhandled Exception|: Error:|Failed to compile Material|\b(?:LURE_\w+|CURRENT_CAPTURE)\b.*\bFAIL\b|\bfailures=[1-9]|ENCOUNTER_LOST|staged fish'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
if (!($lines -match 'LogExit: Exiting\.') -or $lines[-1] -notmatch 'Log file closed,') {
    throw "Current capture did not exit cleanly. See $log"
}
$command = @($lines -match '^LogInit: Command Line:')
if ($command.Count -ne 1 -or $command[0] -match '\s-nullrhi(\s|$)') { throw "Missing rendered capture command in $log" }
foreach ($flag in 'LureCurrentCapture','UseFixedTimeStep','fps=30','RenderOffscreen') {
    if ($command[0] -notmatch "\s-$flag(\s|$)") { throw "Expected -$flag in $log" }
}

# Validate the actual pike encounter between the cast and trophy frames.
# A staged bite, another resident or a repeated award cannot satisfy this run.
$events = @($lines -match '\b(?:CURRENT_FRAME|CURRENT_CAPTURE|ENCOUNTER_BITE|ENCOUNTER_HOOK|ENCOUNTER_LANDED)\s+')
$expected = @(
    'CURRENT_FRAME Forecast game=\d+\.\d+'
    'CURRENT_FRAME Point game=\d+\.\d+'
    'CURRENT_FRAME Rain game=\d+\.\d+'
    'CURRENT_FRAME Cast game=\d+\.\d+'
    'ENCOUNTER_BITE species=2 window=\d+\.\d+ natural=true'
    'ENCOUNTER_HOOK quality=\d+\.\d+ weight=15\.60 distance=\d+\.\d+'
    'CURRENT_FRAME Fight game=\d+\.\d+'
    'ENCOUNTER_LANDED time=\d+\.\d+ score=\d+ xp=\d+'
    'CURRENT_FRAME Giant game=\d+\.\d+'
    'CURRENT_FRAME Book game=\d+\.\d+'
    'CURRENT_CAPTURE PASS catches=1 id=2 bonus=6 frames=7'
)
if ($events.Count -ne $expected.Count) {
    throw "Expected $($expected.Count) encounter and screenshot events, found $($events.Count) in $log"
}
$shots = @()
for ($i = 0; $i -lt $expected.Count; ++$i) {
    if ($events[$i] -notmatch "\b$($expected[$i])\s*$") { throw "Expected $($expected[$i]), got $($events[$i])" }
    if ($events[$i] -match '\bCURRENT_FRAME (\w+) game=') { $shots += $Matches[1] }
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
        if ($colors.Count -lt 32) { throw "Blank or uniform current frame $shot" }
    } finally { $bitmap.Dispose() }
    $hash = (Get-FileHash -LiteralPath $png.FullName -Algorithm SHA256).Hash
    if ($seen.ContainsKey($hash)) { throw "Identical current frames $($seen[$hash]) and $shot" }
    $seen[$hash] = $shot
    Write-Output "1600 x 900 PNG   $($png.FullName)"
}
Write-Output "Verified $($shots.Count) distinct current frames, a natural 15.60 kg pike catch, six bonus points and a clean exit in $log"
