# Render or verify the trail sequence. Editor and packaged builds share the
# screenshot folder, so the selected log must bracket all nine PNG writes.
param(
    [string]$GameExe,
    [switch]$Editor,
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$folder = Join-Path $root 'Saved\Trails'
if ($Editor) {
    $log = Join-Path $root 'Saved\Logs\EditorTrailCapture.log'
    if (!$GameExe) { $GameExe = 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
} else {
    $log = Join-Path $root 'Saved\Logs\PackagedTrailCapture.log'
    if (!$GameExe) {
        $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe'
    }
}
if (!$CheckExisting) {
    if (!(Test-Path -LiteralPath $GameExe -PathType Leaf)) { throw "Missing executable $GameExe" }
    [void][IO.Directory]::CreateDirectory($folder)
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $log))
    $arguments = '-LureTrailCapture -LureTrailOutput="' + $folder + '" -RenderOffscreen -nosplash -unattended -nop4 -nosound -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    if ($Editor) { $arguments = '"' + (Join-Path $root 'LureGame.uproject') + '" -game ' + $arguments }
    $launchUtc = [DateTime]::UtcNow
    $process = Start-Process -FilePath $GameExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(300000)) {
        Stop-Process -Id $process.Id
        throw "Trail capture exceeded five minutes. See $log"
    }
    if ($process.ExitCode -ne 0) { throw "Capture exited with $($process.ExitCode). See $log" }
}
$logFile = Get-Item -LiteralPath $log
if (!$CheckExisting -and $logFile.LastWriteTimeUtc -lt $launchUtc) { throw "Stale log $log" }
$lines = Get-Content -LiteralPath $log
if (!$lines -or $lines[0] -notmatch 'Log file open, (.+)$') { throw "Missing log start in $log" }
$opened = [DateTime]::ParseExact($Matches[1].Trim(), 'MM/dd/yy HH:mm:ss', [CultureInfo]::InvariantCulture)
$startUtc = [DateTime]::SpecifyKind($opened, [DateTimeKind]::Local).ToUniversalTime()
if (!$CheckExisting -and $launchUtc -gt $startUtc) { $startUtc = $launchUtc }
$bad = $lines -match 'Fatal error|: Error:|Failed to compile Material|TRAIL_CAPTURE.*\bFAIL\b|TRAIL_CAPTURE.*failures=[1-9]|LURE_.*\bFAIL\b'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
$shots = @('Map', 'Workshop', 'Notes', 'Path', 'Arrival', 'Hidden', 'Follow', 'Strike', 'Mist')
$announced = @{}
$natural = $false
$complete = $false
foreach ($line in $lines) {
    if ($line -match 'ENCOUNTER_BITE .*natural=true\b') { $natural = $true }
    if ($line -match 'TRAIL_CAPTURE frame=(\w+)') { $announced[$Matches[1]] = $true }
    if ($line -match 'TRAIL_CAPTURE COMPLETE\b') {
        if ($line -match '\bcount=(\d+)' -and [int]$Matches[1] -ne $shots.Count) {
            throw "Incomplete trail capture. See $log"
        }
        $complete = $true
        break
    }
}
if (!$complete) { throw "Missing TRAIL_CAPTURE COMPLETE in $log" }
if (!$natural) { throw "No natural bite before capture completion in $log" }

Add-Type -AssemblyName System.Drawing
$seen = @{}
foreach ($shot in $shots) {
    if ($announced.Count -and !$announced.ContainsKey($shot)) { throw "Missing frame marker for $shot in $log" }
    $png = Get-Item -LiteralPath (Join-Path $folder "$shot.png")
    if ($png.LastWriteTimeUtc -lt $startUtc -or $png.LastWriteTimeUtc -gt $logFile.LastWriteTimeUtc.AddSeconds(1)) {
        throw "Frame $shot does not belong to this capture. Check $log"
    }
    if (!$png.Length) { throw "Empty frame $shot" }
    $bitmap = [Drawing.Bitmap]::new($png.FullName)
    try {
        if ($bitmap.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid -or
            $bitmap.Width -ne 1600 -or $bitmap.Height -ne 900) {
            throw "Expected a 1600 x 900 PNG for $shot"
        }
        # A valid encoded image can still be an empty back buffer.
        $dark = 255
        $light = 0
        $colors = @{}
        for ($y = 25; $y -lt 900; $y += 50) {
            for ($x = 25; $x -lt 1600; $x += 50) {
                $sample = $bitmap.GetPixel($x, $y)
                $lum = (54 * $sample.R + 183 * $sample.G + 19 * $sample.B) / 256
                if ($lum -lt $dark) { $dark = $lum }
                if ($lum -gt $light) { $light = $lum }
                $colors[$sample.ToArgb()] = $true
            }
        }
        if ($light - $dark -lt 12 -or $colors.Count -lt 8) { throw "Blank or uniform frame $shot" }
    } finally { $bitmap.Dispose() }
    $digest = (Get-FileHash -LiteralPath $png.FullName -Algorithm SHA256).Hash
    if ($seen.ContainsKey($digest)) { throw "Identical frames $($seen[$digest]) and $shot" }
    $seen[$digest] = $shot
}
Write-Output "Verified $($shots.Count) trail frames at 1600 x 900 and a natural bite in $folder"
