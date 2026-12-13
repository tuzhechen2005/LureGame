# Read-only audit of one packaged release. Never start the game or refresh logs.
param([switch]$SkipCaptures)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$release = Join-Path $root 'Release\River-20261213\Windows'
$binary = Join-Path $release 'LureGame\Binaries\Win64'
$logs = Join-Path $root 'Saved\Logs'
$artifacts = @(
    'LureGame.exe'
    'LureGame\Binaries\Win64\LureGame.exe'
    'LureGame\Content\Paks\LureGame-Windows.pak'
    'LureGame\Content\Paks\LureGame-Windows.utoc'
    'LureGame\Content\Paks\LureGame-Windows.ucas'
    'LureGame\Content\Paks\global.utoc'
    'LureGame\Content\Paks\global.ucas'
)
$tests = [ordered]@{
    LurePadTest         = 'LURE_PAD'
    LureTrailTest       = 'LURE_TRAIL'
    LureExpeditionTest  = 'LURE_EXPEDITION'
    LureSnagTest        = 'LURE_SNAG_TEST'
    LureWorkshopTest    = 'LURE_WORKSHOP'
    LureJourneyTest     = 'LURE_JOURNEY'
    LureProgressionTest = 'LURE_PROGRESSION'
    LureEncounterTest   = 'ENCOUNTER_TEST'
    LureSmokeTest       = 'LURE_TEST'
    LureInputTest       = 'LURE_INPUT'
    LureSessionTest     = 'LURE_SESSION'
    LurePopulationTest  = 'LURE_POPULATION_TEST'
    LureShoreTest       = 'LURE_SHORE_TEST'
}

function Get-TrailsBuildTime {
    $latest = [DateTime]::MinValue
    $missing = @()
    foreach ($relative in $artifacts) {
        $file = Get-Item -LiteralPath (Join-Path $release $relative) -ErrorAction SilentlyContinue
        if (!$file -or $file.PSIsContainer -or !$file.Length) {
            $missing += $relative
        } elseif ($file.LastWriteTimeUtc -gt $latest) {
            $latest = $file.LastWriteTimeUtc
        }
    }
    if ($missing.Count) { throw "Missing or empty release files: $($missing -join ', ')" }
    return $latest
}

function Read-TrailsRun([string]$Name, [string]$Flag) {
    $file = Get-Item -LiteralPath (Join-Path $logs $Name) -ErrorAction SilentlyContinue
    if (!$file -or !$file.Length) { throw "Missing or empty $Name" }
    $lines = @(Get-Content -LiteralPath $file.FullName -Encoding UTF8)
    if (!$lines.Count -or $lines[0] -notmatch '^Log file open, (.+)$') { throw 'Missing log start' }
    $local = [DateTime]::ParseExact($Matches[1].Trim(), 'MM/dd/yy HH:mm:ss', [CultureInfo]::InvariantCulture)
    $opened = [DateTime]::SpecifyKind($local, [DateTimeKind]::Local).ToUniversalTime()
    # UE records the opening time to the second. A copied log may have a
    # fresh mtime, so the internal date and the executable must agree too.
    if ($file.LastWriteTimeUtc -lt $opened) { throw 'Log timestamp precedes its own start' }
    if ($buildTime -and ($file.LastWriteTimeUtc -lt $buildTime -or $opened.AddSeconds(1) -le $buildTime)) {
        throw "Stale log opened $($local.ToString('yyyy-MM-dd HH:mm:ss'))"
    }
    $bases = @($lines -match '^LogInit: Base Directory:')
    if ($bases.Count -ne 1) { throw 'Missing or ambiguous executable directory' }
    $base = ($bases[0] -replace '^LogInit: Base Directory:\s*','').Trim()
    if ([IO.Path]::GetFullPath($base).TrimEnd('\','/') -ne $binary) {
        throw 'Stale or foreign log, executable outside River-20261213'
    }
    if (!($lines -match "^LogInit: Command Line:.*\s-$Flag(\s|$)")) { throw "Expected -$Flag" }
    if ($Flag -eq 'LureJourneyTest' -and !($lines -match '^LogInit: Command Line:.*\s-LureModelReview(\s|$)')) {
        throw 'Missing model review'
    }
    if ($Flag -eq 'LureTrailCapture') {
        foreach ($key in 'ShadersSupportVSMFiltering','VSMFiltering') {
            if (!($lines -match "Set CVar \[\[r\.Water\.SingleLayer\.$key\:1\]\]")) {
                throw "Missing water shadow setting $key"
            }
        }
    }
    $bad = $lines | Select-String -Pattern 'Fatal error|Assertion failed|Ensure condition failed|Unhandled Exception|: Error:|Failed to compile Material|missing usage flag|Default Material will be used in game|\b(?:LURE_\w+|ENCOUNTER_\w+|TRAIL_CAPTURE|RISE_CAPTURE|CURRENT_CAPTURE)\b.*\bFAIL\b|\bfailures=[1-9]' | Select-Object -First 1
    if ($bad) { throw "Failure at $Name line $($bad.LineNumber) ($($bad.Matches[0].Value))" }
    if (!($lines -match 'LogExit: Exiting\.') -or $lines[-1] -notmatch 'Log file closed,') {
        throw 'Incomplete run, missing normal exit or log close'
    }
    if (!$buildTime) { throw 'Build freshness cannot be verified' }
    return $lines
}

$buildTime = $null
try {
    $buildTime = Get-TrailsBuildTime
    "River-20261213  Latest package write (UTC) $($buildTime.ToString('o'))"
} catch {
    "FAIL  Package  $($_.Exception.Message)"
}

$groups = 0
$assertions = 0
foreach ($flag in $tests.Keys) {
    try {
        $lines = Read-TrailsRun "JourneyPackaged-$flag.log" $flag
        $marker = $tests[$flag]
        $required = @($marker)
        if ($flag -eq 'LureTrailTest') {
            $required += 'LURE_SAVE_READER','LURE_LEGEND_TEST','LURE_POND_BALANCE','LURE_FIELD_NOTES'
            $required += 'LURE_FEEDING_TEST','LURE_RISE_TEST'
            $required += 'LURE_BITEPLAN_TEST'
        }
        foreach ($label in $required) {
            if (@($lines -match "\b$label COMPLETE failures=0\s*$").Count -ne 1) {
                throw "Missing or duplicate $label COMPLETE failures=0"
            }
        }
        if ($flag -eq 'LureTrailTest') { $required += 'LURE_DAY_CYCLE','LURE_CURRENT_TEST' }
        if ($flag -eq 'LureWorkshopTest') { $required += 'LURE_TACKLE_LOOK' }
        foreach ($label in $required) {
            if (!($lines -match "\b$label PASS:")) { throw "Missing assertions for $label" }
        }
        # Nested suites log individual assertions too. Completion lines,
        # natural catch events and screenshot status do not add assertions.
        $count = @($lines -match '\b(?:LURE|ENCOUNTER)_\w+ PASS:').Count
        $assertions += $count
        ++$groups
        "PASS  $flag  assertions=$count"
    } catch {
        "FAIL  $flag  $($_.Exception.Message)"
    }
}
"Packaged tests  groups=$groups/$($tests.Count)  assertions=$assertions (verified groups only)"

$captures = 0
if ($SkipCaptures) {
    'SKIP  Captures (-SkipCaptures)'
} else {
    $checks = [ordered]@{
        Pad     = '9 controller frames, menu focus and both perspectives'
        Journey = '31 frames, one natural catch, four fish models with two views each'
        Trail   = '9 frames, workshop, field notes, both ponds and a natural bite'
        Photo   = '4 photos, two natural trophy catches, close and wide views, both release cameras'
        Rise    = '7 frames, surface feeding, a natural catch, a pump and a new mark'
        Current = '7 frames, forecast, rain, a natural 15.60 kg pike catch and six bonus points'
    }
    foreach ($kind in $checks.Keys) {
        try {
            $null = Read-TrailsRun "Packaged$($kind)Capture.log" "Lure$($kind)Capture"
            $scriptPath = Join-Path $PSScriptRoot "Verify$($kind)Capture.ps1"
            if ($kind -eq 'Journey') {
                $result = @(& $scriptPath -CheckExisting -Release $release)
            } else {
                $result = @(& $scriptPath -CheckExisting -GameExe (Join-Path $binary 'LureGame.exe'))
            }
            if (!($result -match '^Verified ')) { throw 'Missing capture verification summary' }
            ++$captures
            "PASS  $kind  $($checks[$kind])"
        } catch {
            "FAIL  $kind  $($_.Exception.Message.Split([Environment]::NewLine)[0])"
        }
    }
    "Packaged captures  checks=$captures/$($checks.Count)"
}

if (!$buildTime -or $groups -ne $tests.Count -or (!$SkipCaptures -and $captures -ne $checks.Count)) {
    throw 'TRAILS_RELEASE FAIL  See failed items above.'
}
if ((Get-TrailsBuildTime) -ne $buildTime) { throw 'TRAILS_RELEASE FAIL  Package changed during verification.' }
if ($SkipCaptures) {
    "TRAILS_RELEASE PASS groups=$groups assertions=$assertions captures=skipped"
} else {
    "TRAILS_RELEASE PASS groups=$groups assertions=$assertions captures=$captures frames=67 resolution=1600x900"
}
