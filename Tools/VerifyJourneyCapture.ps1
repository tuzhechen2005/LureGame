# Render the playable journey and staged fish turnarounds with the cooked client.
param(
    [string]$Release = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Release\River-20261213\Windows'),
    [switch]$CheckExisting
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$saved = Join-Path $Release 'LureGame\Saved'
$log = Join-Path $root 'Saved\Logs\PackagedJourneyCapture.log'
$exe = Join-Path $Release 'LureGame\Binaries\Win64\LureGame.exe'
if (!$CheckExisting) {
    $arguments = '-LureJourneyCapture -LureModelReview -RenderOffscreen -nosplash -unattended -nosound -ResX=1600 -ResY=900 -ForceRes -windowed -abslog="' + $log + '"'
    $proc = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$proc.WaitForExit(240000)) { Stop-Process -Id $proc.Id; throw 'Capture timeout' }
    if ($proc.ExitCode -ne 0) { throw "Capture exited with $($proc.ExitCode). See $log" }
}
$lines = Get-Content -LiteralPath $log
$bad = $lines -match 'Fatal error|: Error:|Failed to compile Material|missing usage flag|Default Material will be used in game|JOURNEY_ANGLER missing|LURE_.*\bFAIL\b'
if ($bad) { throw ($bad -join [Environment]::NewLine) }
foreach ($marker in @(
    'FIELD_FOREST trees=[1-9]\d+ .*ridge=1 leaves=1', 'FIELD_SKY dome=M_FieldSky', 'FIELD_LAKE water=M_FieldWater',
    'AUTHORED_RIG: active bones=97\b', 'JOURNEY_ANGLER ready parts=24',
    'ENCOUNTER_BITE .*natural=true', 'ENCOUNTER_LANDED', 'LURE_MODEL_REVIEW PASS staged=true species=4 views=8',
    'LURE_JOURNEY_CAPTURE PASS .*catches=1 scripted_inputs=true'
)) {
    if (!($lines -match $marker)) { throw "Missing log marker $marker" }
}
$shots = @('Menu','Settings','Help','Tour','Reeds','Orbit','Point','TourReady','Ready','Third',
           'Cast','Splash','ThirdReel','Retrieve','Bite','Fight','ThirdFight','Assist','Net',
           'Catch','Close','Collection','Journal')
foreach ($fish in @('Bass','Perch','Pike','Trout')) {
    $shots += "Model-$fish-Net","Model-$fish-Close"
}
# The cooked client does not include the editor screenshot trace channel.
# Check each file against this run and read the rendered size from its PNG.
if ($lines[0] -notmatch 'Log file open, (.+)$') { throw 'Missing capture start time' }
$started = [DateTime]::ParseExact($Matches[1], 'MM/dd/yy HH:mm:ss', [CultureInfo]::InvariantCulture)
Add-Type -AssemblyName System.Drawing
foreach ($shot in $shots) {
    $png = Get-Item -LiteralPath (Join-Path $saved "Journey-$shot.png")
    if ($png.LastWriteTime -lt $started) { throw "Stale frame $shot" }
    $frame = [Drawing.Image]::FromFile($png.FullName)
    try {
        if ($frame.Width -ne 1600 -or $frame.Height -ne 900) { throw "Wrong size $shot" }
    } finally { $frame.Dispose() }
}
Write-Output "Verified $($shots.Count) rendered frames and one natural catch in $saved"
