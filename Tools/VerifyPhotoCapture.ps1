param(
    [string]$GameExe,
    [switch]$Editor,
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($Editor) {
    $log = Join-Path $root 'Saved\Logs\EditorPhotoCapture.log'
    if (!$GameExe) { $GameExe = 'D:\epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
} else {
    $log = Join-Path $root 'Saved\Logs\PackagedPhotoCapture.log'
    if (!$GameExe) {
        $GameExe = Join-Path $root 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe'
    }
}
if (!$CheckExisting) {
    if (!(Test-Path -LiteralPath $GameExe -PathType Leaf)) { throw "Missing executable $GameExe" }
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $log))
    $arguments = '-LurePhotoCapture -RenderOffscreen -nosplash -unattended -nop4 -nosound -UseFixedTimeStep -fps=30 -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    if ($Editor) { $arguments = '"' + (Join-Path $root 'LureGame.uproject') + '" -game ' + $arguments }
    $launched = [DateTime]::UtcNow
    $game = Start-Process -FilePath $GameExe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$game.WaitForExit(360000)) {
        Stop-Process -Id $game.Id
        throw "Photo capture exceeded six minutes. See $log"
    }
    if ($game.ExitCode -ne 0) { throw "Photo capture exited with $($game.ExitCode). See $log" }
}

$logFile = Get-Item -LiteralPath $log
$lines = Get-Content -LiteralPath $log -Encoding UTF8
if (!$lines -or $lines[0] -notmatch 'Log file open, (.+)$') { throw "Missing capture start in $log" }
$opened = [DateTime]::ParseExact($Matches[1].Trim(), 'MM/dd/yy HH:mm:ss', [CultureInfo]::InvariantCulture)
$start = [DateTime]::SpecifyKind($opened, [DateTimeKind]::Local).ToUniversalTime()
if (!$CheckExisting) {
    if ($logFile.LastWriteTimeUtc -lt $launched) { throw "Stale capture log $log" }
    if ($launched -gt $start) { $start = $launched }
}
$bad = $lines -match 'Fatal error|Assertion failed|: Error:|Failed to compile Material|LURE_.*\bFAIL\b|LURE_PHOTO saved=0|ENCOUNTER_LOST'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
foreach ($required in @('LURE_PHOTO_CAPTURE PASS .*catches=2 photos=4', 'LogExit: Exiting\.', 'Log file closed,')) {
    if (!($lines -match $required)) { throw "Missing $required in $log" }
}
foreach ($event in @('ENCOUNTER_BITE .*natural=true', 'ENCOUNTER_HOOK ', 'ENCOUNTER_LANDED ')) {
    if (@($lines -match $event).Count -ne 2) { throw "Expected two occurrences of $event in $log" }
}

# Only inspect the actual paths the game reported for this run. An older
# photo, even with a matching name, cannot make a failed capture pass.
$shots = @($lines -match 'LURE_PHOTO saved=1 ')
if ($shots.Count -ne 4) { throw "Expected exactly four saves in $log" }
$expected = @('林隐塘_大口黑鲈_断尾之王_8.60kg', '白雾潭_白斑狗鱼_白色幽灵_12.40kg')
$views = @(0, 1, 1, 0)
$seen = @{}
$images = @{}
Add-Type -AssemblyName System.Drawing
for ($i = 0; $i -lt $shots.Count; ++$i) {
    if ($shots[$i] -notmatch 'LURE_PHOTO saved=1 angle=(-?[0-9.]+) close=([01]) path=(.+)$') {
        throw "Malformed photo report $($shots[$i])"
    }
    $angle = [double]::Parse($Matches[1], [CultureInfo]::InvariantCulture)
    $close = [int]$Matches[2]
    $path = $Matches[3].Trim()
    if ($close -ne $views[$i] -or (($i % 2 -eq 0) -and [Math]::Abs($angle) -gt .1) -or
        (($i % 2 -eq 1) -and [Math]::Abs($angle) -lt 20)) { throw "Wrong camera or angle for $path" }
    $photo = Get-Item -LiteralPath $path
    if ($photo.DirectoryName -notmatch '[\\/]Saved[\\/]Trails[\\/]CameraTest$') {
        throw "Photo test wrote outside its dedicated test directory at $path"
    }
    $identity = [regex]::Escape($expected[[int][Math]::Floor($i / 2)])
    if ($photo.Name -notmatch ('^\d{4}-\d{2}-\d{2}_\d{6}_' + $identity + '_[a-f0-9]{12}\.png$')) {
        throw "Wrong catch metadata in $path"
    }
    if ($photo.LastWriteTimeUtc -lt $start -or $photo.LastWriteTimeUtc -gt $logFile.LastWriteTimeUtc.AddSeconds(1)) {
        throw "Photo outside the current capture interval at $path"
    }
    if ($seen.ContainsKey($photo.FullName)) { throw "Photo overwritten at $path" }
    $seen[$photo.FullName] = $true
    $frame = [Drawing.Bitmap]::new($photo.FullName)
    try {
        if ($frame.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid -or
            $frame.Width -ne 1600 -or $frame.Height -ne 900) { throw "Wrong PNG dimensions or format at $path" }
        $colors = @{}
        for ($y = 20; $y -lt 900; $y += 50) {
            for ($x = 20; $x -lt 1600; $x += 50) {
                $colors[$frame.GetPixel($x, $y).ToArgb()] = $true
            }
        }
        if ($colors.Count -lt 32) { throw "Empty or nearly uniform screenshot at $path" }
    } finally { $frame.Dispose() }
    $hash = (Get-FileHash -LiteralPath $photo.FullName -Algorithm SHA256).Hash
    if ($images.ContainsKey($hash)) { throw "Duplicate rendered image at $path" }
    $images[$hash] = $true
    Write-Output "1600 x 900 PNG   angle=$angle   close=$close   $($photo.FullName)"
}
Write-Output "Verified two natural trophy catches, four distinct photos, both release cameras and a clean exit in $log"
