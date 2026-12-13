# Run the gamepad UI sequence, or verify the last run with -CheckExisting.
# RunPadCapture uses ProjectSavedDir(), which differs between editor and package.
param(
    [string]$GameExe,
    [switch]$Editor,
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($Editor) {
    if (!$GameExe) { $GameExe = 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
    $log = Join-Path $root 'Saved\Logs\EditorPadCapture.log'
    $project = $root
} else {
    if (!$GameExe) {
        $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe'
    }
    $log = Join-Path $root 'Saved\Logs\PackagedPadCapture.log'
    $bin = Split-Path -Parent ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameExe))
    if ($bin -match '[\\/]Binaries[\\/]Win64$') {
        $project = Split-Path -Parent (Split-Path -Parent $bin)
    } else {
        # The optional Windows launcher sits next to the LureGame directory.
        $project = Join-Path $bin 'LureGame'
    }
}
$folder = Join-Path $project 'Saved\PadFrames'
if (!$CheckExisting) {
    if (!(Test-Path -LiteralPath $GameExe -PathType Leaf)) { throw "Missing executable $GameExe" }
    [void][IO.Directory]::CreateDirectory($folder)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $log))
    $arguments = '-LurePadCapture -RenderOffscreen -nosplash -unattended -nop4 -nosound -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    if ($Editor) { $arguments = '"' + (Join-Path $root 'LureGame.uproject') + '" -game ' + $arguments }
    $launchUtc = [DateTime]::UtcNow
    $process = Start-Process -FilePath $GameExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(300000)) {
        if (!$process.HasExited) { $process.Kill() }
        throw "Pad capture exceeded five minutes. See $log"
    }
    if ($process.ExitCode -ne 0) { throw "Pad capture exited with $($process.ExitCode). See $log" }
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
$bad = $lines -match 'Fatal error|Assertion failed|: Error:|Failed to compile Material|LURE_.*\bFAIL\b|LURE_PAD.*failures=[1-9]'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
if (!($lines -match 'LogExit: Exiting\.') -or !($lines -match 'Log file closed,')) {
    throw "Pad capture did not exit cleanly. See $log"
}

# The capture emits one PAD_FRAME marker per request and exits after Notes.
# Require the exact order as well as fresh, distinct PNGs on disk.
$shots = @('Home','Guide','Settings','Workshop','Ready','Cast','Third','Map','Notes')
$markers = @($lines -match '\bPAD_FRAME\s+')
if ($markers.Count -ne $shots.Count) { throw "Expected nine PAD_FRAME markers in $log, found $($markers.Count)" }
$seen = @{}
Add-Type -AssemblyName System.Drawing
for ($i = 0; $i -lt $shots.Count; ++$i) {
    $shot = $shots[$i]
    if ($markers[$i] -notmatch "\bPAD_FRAME\s+$shot\s*$") { throw "Expected $shot, got $($markers[$i])" }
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
        if ($colors.Count -lt 32) { throw "Blank or uniform pad frame $shot" }
    } finally { $bitmap.Dispose() }
    $hash = (Get-FileHash -LiteralPath $png.FullName -Algorithm SHA256).Hash
    if ($seen.ContainsKey($hash)) { throw "Identical pad frames $($seen[$hash]) and $shot" }
    $seen[$hash] = $shot
    Write-Output "1600 x 900 PNG   $($png.FullName)"
}
Write-Output "Verified $($shots.Count) distinct gamepad frames and a clean exit in $log"
