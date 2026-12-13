#requires -Version 5.1
# Temporary data only. The game entry point and process list are replaced in this script's scope.
param([string]$LauncherPath = (Join-Path $PSScriptRoot 'StartRise.ps1'))
$ErrorActionPreference = 'Stop'
$base = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$fixture = Join-Path $base ('LureRise-' + [guid]::NewGuid().ToString('N'))
$project = $fixture
$old = Join-Path $fixture 'Release\Gamepad-20261212\Windows'
$previous = Join-Path $fixture 'Release\Rise-20261212\Windows'
$current = Join-Path $fixture 'Release\Current-20261212\Windows'
$field = Join-Path $fixture 'Release\Field-20261213\Windows'
$new = Join-Path $fixture 'Release\River-20261213\Windows'
$from = Join-Path $old 'LureGame\Saved'
$riseSave = Join-Path $previous 'LureGame\Saved'
$currentSave = Join-Path $current 'LureGame\Saved'
$fieldSave = Join-Path $field 'LureGame\Saved'
$to = Join-Path $new 'LureGame\Saved'
$main = 'SaveGames\WildwaterV1.sav'
$backup = 'SaveGames\WildwaterRecoveryV1.sav'
$inner = 'LureGame\Binaries\Win64\LureGame.exe'
$state = @{ Running = ''; Retry = $false; Launch = $null; ExitSave = $from; AfterAlbum = $null; Unknown = $false }
$flags = @('-log','-Title=带 空格','-ResX=1280')
$checks = 0

function Write-FixtureFile($Folder, $Name, $Value) {
    $file = Join-Path $Folder $Name
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
    [IO.File]::WriteAllText($file, $Value)
}
function Assert-Rise($Valid, $Message) {
    if (!$Valid) { throw "RISE_START FAIL $Message" }
    $script:checks++
}
function Invoke-Fixture([int]$Expected, [bool]$Prompt = $false) {
    $state.Launch = $null
    $code = Invoke-RiseLaunch $project $flags $Prompt 6>$null
    Assert-Rise ($code -eq $Expected) "expected $Expected, got $code"
    Assert-Rise (($null -ne $state.Launch) -eq ($Expected -eq 0)) 'launch gating'
}

function New-LaunchCase([string]$Name, [switch]$NoGamepad) {
    # Each case starts with separate simulated release directories, never the installed game.
    $script:project = Join-Path $fixture $Name
    $script:old = Join-Path $project 'Release\Gamepad-20261212\Windows'
    $script:previous = Join-Path $project 'Release\Rise-20261212\Windows'
    $script:current = Join-Path $project 'Release\Current-20261212\Windows'
    $script:field = Join-Path $project 'Release\Field-20261213\Windows'
    $script:new = Join-Path $project 'Release\River-20261213\Windows'
    $script:from = Join-Path $old 'LureGame\Saved'
    $script:riseSave = Join-Path $previous 'LureGame\Saved'
    $script:currentSave = Join-Path $current 'LureGame\Saved'
    $script:fieldSave = Join-Path $field 'LureGame\Saved'
    $script:to = Join-Path $new 'LureGame\Saved'
    $state.Running = ''
    $state.Retry = $false
    $state.AfterAlbum = $null
    $state.ExitSave = $riseSave
    [void][IO.Directory]::CreateDirectory((Join-Path $project 'Tools'))
    [IO.File]::Copy((Join-Path $fixture 'Tools\CopyJourneySave.ps1'), (Join-Path $project 'Tools\CopyJourneySave.ps1'))
    Write-FixtureFile $new 'LureGame.exe' 'fixture'
    Write-FixtureFile $new $inner 'fixture'
    if ($NoGamepad) { return }
    Write-FixtureFile $from $main 'gamepad main'
    Write-FixtureFile $from $backup 'gamepad backup'
    Write-FixtureFile $from 'Photos\gamepad.png' 'old photo'
}

try {
    [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'Tools'))
    $launcher = (Get-Item -LiteralPath $LauncherPath).FullName
    [IO.File]::Copy($launcher, (Join-Path $fixture 'Tools\StartRise.ps1'))
    [IO.File]::Copy((Join-Path $PSScriptRoot 'CopyJourneySave.ps1'), (Join-Path $fixture 'Tools\CopyJourneySave.ps1'))
    # Check the real command-line parser and exit code before either placeholder executable exists.
    $entry = Join-Path $fixture 'Tools\StartRise.ps1'
    $message = & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File $entry -Prompt -unattended @flags
    Assert-Rise ($LASTEXITCODE -eq 1 -and $message -match '未找到完整的新版游戏') 'unattended CLI failure'
    . (Join-Path $fixture 'Tools\StartRise.ps1')
    function Get-Process {
        if ($state.Unknown) { [pscustomobject]@{ Path = $null; HasExited = $false } }
        if ($state.AfterAlbum -and (Test-Path -LiteralPath (Join-Path $to 'Photos\gamepad.png'))) {
            $afterAlbum = $state.AfterAlbum
            $state.AfterAlbum = $null
            & $afterAlbum
        }
        if ($state.Running) { [pscustomobject]@{ Path = $state.Running; HasExited = $false } }
    }
    function Read-RiseRetry {
        if ($state.Retry) {
            Write-FixtureFile $state.ExitSave $main 'latest'
            $state.Running = ''
        }
        return $state.Retry
    }
    function Start-RiseProcess($Info) { $state.Launch = $Info }

    Invoke-Fixture 1
    Write-FixtureFile $new 'LureGame.exe' 'fixture'
    Write-FixtureFile $new $inner 'fixture'
    Invoke-Fixture 0
    Assert-Rise ($state.Launch.FileName -eq (Join-Path $new 'LureGame.exe')) 'new package'
    Assert-Rise ($state.Launch.WorkingDirectory -eq $new -and !$state.Launch.UseShellExecute) 'River working directory'
    Assert-Rise ($state.Launch.Arguments -eq '-windowed -ResX=1600 -ResY=900 -log -Title="带 空格" -ResX=1280') 'arguments'
    Assert-Rise ((ConvertTo-RiseArgument 'C:\My Folder\') -eq '"C:\My Folder\\"') 'trailing backslash'
    Assert-Rise ((ConvertTo-RiseArgument 'text "quoted"') -eq '"text \"quoted\""') 'internal quotes'
    Assert-Rise ((ConvertTo-RiseArgument '') -eq '""') 'empty value'

    Write-FixtureFile $from $main 'before exit'
    Write-FixtureFile $from $backup 'reserve'
    Write-FixtureFile $from 'SaveGames\Unrelated.sav' 'excluded'
    Write-FixtureFile $from 'Photos\钓 照.png' 'source photo'
    Write-FixtureFile $from 'Photos\other.png' 'same'
    Write-FixtureFile $from 'Photos\other.txt' 'excluded'
    Write-FixtureFile $to 'Photos\钓 照.png' 'kept photo'
    Write-FixtureFile $to 'Photos\other.png' 'same'
    # All three newer sources can have markers and photos but no actual progress.
    Write-FixtureFile $fieldSave '.Current-20261212.imported' ''
    Write-FixtureFile $fieldSave 'Photos\field.png' 'no save'
    $state.Running = Join-Path $field 'LureGame.exe'
    Invoke-Fixture 3
    $state.Running = Join-Path $field $inner
    Invoke-Fixture 2 $true
    Write-FixtureFile $currentSave '.Rise-20261212.imported' ''
    Write-FixtureFile $currentSave 'Photos\current.png' 'no save'
    Write-FixtureFile $riseSave '.Gamepad-20261212.imported' ''
    Write-FixtureFile $riseSave 'Photos\rise.png' 'no save'
    $state.Running = Join-Path $current 'LureGame.exe'
    Invoke-Fixture 3
    $state.Running = Join-Path $current $inner
    Invoke-Fixture 2 $true
    $state.Running = Join-Path $previous 'LureGame.exe'
    Invoke-Fixture 3
    $state.Running = Join-Path $previous $inner
    Invoke-Fixture 2 $true
    $state.Unknown = $true
    $state.Running = ''
    Invoke-Fixture 3
    $state.Unknown = $false
    $state.Running = Join-Path $old 'LureGame.exe'
    Invoke-Fixture 3
    $state.Running = Join-Path $old $inner
    Invoke-Fixture 2 $true
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $main))) 'cancel before copying'
    $state.Running = Join-Path $new $inner
    Invoke-Fixture 3
    $state.Running = Join-Path $fixture 'Unrelated\LureGame.exe'
    $handle = [IO.File]::Open((Join-Path $from $main), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    try { Invoke-Fixture 1 } finally { $handle.Dispose() }
    Assert-Rise (!(Test-RiseProfile $to)) 'failure permits retry'
    $state.Running = Join-Path $old $inner
    $state.Retry = $true
    Invoke-Fixture 0 $true
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'latest') 'wait for final save'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'reserve') 'backup retained'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照.png')) -eq 'kept photo') 'no overwrite'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照_Gamepad_1.png')) -eq 'source photo') 'collision renamed'
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'Photos') -Force).Count -eq 3) 'retry deduplicates photos'
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'SaveGames') -Force).Count -eq 2) 'only two slots'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $from $main)) -eq 'latest') 'source retained'
    Assert-Rise (Test-Path -LiteralPath (Join-Path $to '.Gamepad-20261212.imported')) 'fallback source recorded'
    Write-FixtureFile $from $main 'subsequent old progress'
    Write-FixtureFile $from 'Photos\later.png' 'old only'
    $state.Running = Join-Path $old $inner
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'latest') 'existing profile retained'
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to 'Photos\later.png'))) 'one import only'

    $other = Join-Path $fixture 'RecoveryOnly'
    Write-FixtureFile $other $backup 'recovery'
    Assert-Rise (Test-RiseProfile $other) 'single backup protects profile'

    New-LaunchCase 'PreferField'
    Write-FixtureFile $fieldSave $main 'field main'
    Write-FixtureFile $fieldSave $backup 'field recovery'
    Write-FixtureFile $fieldSave 'Photos\钓 照.png' 'field photo'
    Write-FixtureFile $to 'Photos\钓 照.png' 'River photo'
    Write-FixtureFile $currentSave $main 'later Current save'
    Write-FixtureFile $currentSave $backup 'older backup'
    Write-FixtureFile $currentSave 'Photos\other.png' 'older photo'
    Write-FixtureFile $riseSave $main 'even older'
    $handle = [IO.File]::Open((Join-Path $fieldSave $backup), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    try { Invoke-Fixture 1 } finally { $handle.Dispose() }
    Assert-Rise (!(Test-RiseProfile $to)) 'a locked Field backup prevents downgrade and half-pair publication'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'field main' -and
        [IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'field recovery') 'both slots come from Field'
    Assert-Rise (Test-Path -LiteralPath (Join-Path $to '.Field-20261213.imported')) 'Field marker uses the new date'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照_Field_1.png')) -eq 'field photo' -and
        [IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照.png')) -eq 'River photo') 'Field name collision retained'
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'Photos') -Force).Count -eq 2) 'no older or duplicate photos'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $fieldSave $main)) -eq 'field main' -and
        [IO.File]::ReadAllText((Join-Path $fieldSave $backup)) -eq 'field recovery' -and
        [IO.File]::ReadAllText((Join-Path $fieldSave 'Photos\钓 照.png')) -eq 'field photo') 'Field originals retained'
    Write-FixtureFile $fieldSave $main 'subsequent Field save'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'field main') 'Field import happens only once'

    New-LaunchCase 'RecoveryOnlyField'
    Write-FixtureFile $currentSave $main 'Current primary'
    Write-FixtureFile $fieldSave $backup 'Field only recovery'
    Invoke-Fixture 0
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $main)) -and
        [IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'Field only recovery') 'never mix a Field recovery with Current'

    New-LaunchCase 'FieldOnExit'
    Write-FixtureFile $currentSave $main 'Current primary'
    $state.Running = Join-Path $field $inner
    $state.ExitSave = $fieldSave
    $state.Retry = $true
    Invoke-Fixture 0 $true
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'latest' -and
        !(Test-Path -LiteralPath (Join-Path $to $backup))) 'Field final save after retry wins alone'

    New-LaunchCase 'FieldOnly' -NoGamepad
    Write-FixtureFile $fieldSave $main 'Field alone'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'Field alone') 'only Field installed'

    New-LaunchCase 'PreferCurrent'
    Write-FixtureFile $fieldSave 'Photos\field.png' 'no save'
    Write-FixtureFile $fieldSave '.Current-20261212.imported' ''
    Write-FixtureFile $currentSave $main 'current main'
    Write-FixtureFile $currentSave $backup 'current recovery'
    Write-FixtureFile $currentSave 'Photos\钓 照.png' 'current photo'
    Write-FixtureFile $currentSave 'Photos\keep.png' 'same photo'
    Write-FixtureFile $to 'Photos\钓 照.png' 'River photo'
    Write-FixtureFile $to 'Photos\keep.png' 'same photo'
    Write-FixtureFile $riseSave $main 'later write to older release'
    Write-FixtureFile $riseSave $backup 'older recovery'
    Write-FixtureFile $riseSave 'Photos\rise.png' 'older photo'
    $state.Running = Join-Path $previous $inner
    Invoke-Fixture 3
    $state.Running = ''
    $handle = [IO.File]::Open((Join-Path $currentSave $main), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    try { Invoke-Fixture 1 } finally { $handle.Dispose() }
    Assert-Rise (!(Test-RiseProfile $to)) 'locked Current slot cannot trigger a downgrade'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'current main') 'Current takes precedence over both older releases'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'current recovery') 'Current recovery slot'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照_Current_1.png')) -eq 'current photo') 'Current photo collision retained'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照.png')) -eq 'River photo') 'River photo preserved'
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'Photos') -Force).Count -eq 3) 'Current album only, retry deduplicated'
    Assert-Rise (Test-Path -LiteralPath (Join-Path $to '.Current-20261212.imported')) 'Current import marker'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $currentSave $main)) -eq 'current main' -and
        [IO.File]::ReadAllText((Join-Path $currentSave $backup)) -eq 'current recovery' -and
        [IO.File]::ReadAllText((Join-Path $currentSave 'Photos\钓 照.png')) -eq 'current photo') 'all Current originals retained'
    Write-FixtureFile $currentSave $main 'later save'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'current main') 'relaunch preserves River progress'

    New-LaunchCase 'CurrentOnly' -NoGamepad
    [void][IO.Directory]::CreateDirectory($currentSave)
    Invoke-Fixture 0
    Assert-Rise (!(Test-RiseProfile $to)) 'empty source does not claim an import'
    Write-FixtureFile $currentSave $main 'Current alone'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'Current alone') 'no other installation required'

    New-LaunchCase 'RecoveryOnlyCurrent'
    Write-FixtureFile $riseSave $main 'older primary'
    Write-FixtureFile $currentSave $backup 'Current only recovery'
    Invoke-Fixture 0
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $main))) 'never mix an older primary with Current recovery'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'Current only recovery') 'Current recovery wins alone'

    New-LaunchCase 'CurrentOnExit'
    Write-FixtureFile $riseSave $main 'older primary'
    $state.Running = Join-Path $current $inner
    $state.ExitSave = $currentSave
    $state.Retry = $true
    Invoke-Fixture 0 $true
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'latest') 'Current final save after retry'
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $backup))) 'no older backup mixed with Current'

    New-LaunchCase 'PreferRise'
    Write-FixtureFile $currentSave '.Rise-20261212.imported' ''
    Write-FixtureFile $currentSave 'Photos\current.png' 'no save'
    Write-FixtureFile $riseSave $main 'rise main'
    Write-FixtureFile $riseSave $backup 'rise backup'
    Write-FixtureFile $riseSave 'Photos\钓 照.png' 'rise photo'
    Write-FixtureFile $to 'Photos\钓 照.png' 'River photo'
    Write-FixtureFile $from $main 'newer write to older version'
    $state.Running = Join-Path $old $inner
    Invoke-Fixture 3
    $state.Running = ''
    $handle = [IO.File]::Open((Join-Path $riseSave $backup), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    try { Invoke-Fixture 1 } finally { $handle.Dispose() }
    Assert-Rise (!(Test-RiseProfile $to)) 'locked Rise slot does not fall back or leave a partial import'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'rise main') 'Rise wins over an older release'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'rise backup') 'Rise recovery slot'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照_Rise_1.png')) -eq 'rise photo') 'Rise photo collision'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\钓 照.png')) -eq 'River photo') 'existing River photo preserved'
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'Photos') -Force).Count -eq 2) 'one album, no duplicates'
    Assert-Rise (Test-Path -LiteralPath (Join-Path $to '.Rise-20261212.imported')) 'preferred source recorded'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $riseSave $main)) -eq 'rise main') 'Rise profile retained'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $riseSave 'Photos\钓 照.png')) -eq 'rise photo') 'Rise album retained'

    New-LaunchCase 'RecoveryOnlyRise'
    Write-FixtureFile $riseSave $backup 'only Rise recovery'
    Invoke-Fixture 0
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $main))) 'no foreign primary paired with a Rise recovery'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'only Rise recovery') 'recovery-only source chosen'

    New-LaunchCase 'RiseOnExit'
    $state.Running = Join-Path $previous $inner
    $state.Retry = $true
    Invoke-Fixture 0 $true
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'latest') 'pick source after waiting for Rise to exit'
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $backup))) 'no older backup mixed with a Rise primary'

    foreach ($existing in $main,$backup,'.Field-20261213.imported','.Current-20261212.imported','.Rise-20261212.imported','.Gamepad-20261212.imported') {
        New-LaunchCase ('Protected-' + [IO.Path]::GetFileName($existing))
        Write-FixtureFile $fieldSave $main 'latest source'
        Write-FixtureFile $fieldSave 'Photos\field.png' 'latest album'
        Write-FixtureFile $riseSave $main 'obsolete'
        Write-FixtureFile $currentSave $main 'prior progress'
        Write-FixtureFile $currentSave 'Photos\current.png' 'old album'
        Write-FixtureFile $to $existing 'never replace'
        Invoke-Fixture 0
        Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $existing)) -eq 'never replace') 'River profile or marker retained'
        Assert-Rise (@(Get-ChildItem -LiteralPath $to -Recurse -File -Force).Count -eq 1) 'a single River slot or marker blocks the full import'
    }

    New-LaunchCase 'Restarted'
    $state.AfterAlbum = { $state.Running = Join-Path $previous $inner }
    Invoke-Fixture 3
    Assert-Rise (!(Test-RiseProfile $to)) 'a restart during album import blocks all save slots'
    $state.Running = ''
    Invoke-Fixture 0
    Assert-Rise (@(Get-ChildItem -LiteralPath (Join-Path $to 'Photos') -Force).Count -eq 1) 'resume after restart'
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'gamepad main') 'Gamepad-only fallback'

    New-LaunchCase 'MalformedRise'
    [void][IO.Directory]::CreateDirectory((Join-Path $riseSave $main))
    Invoke-Fixture 1
    Assert-Rise (!(Test-RiseProfile $to)) 'invalid Rise slot never imports stale progress'

    New-LaunchCase 'LateRiseSave'
    $state.AfterAlbum = { Write-FixtureFile $riseSave $main 'saved during import' }
    Invoke-Fixture 3
    Assert-Rise (!(Test-RiseProfile $to)) 'new Rise progress stops a pending Gamepad import'

    New-LaunchCase 'LateCurrentSave'
    $state.AfterAlbum = { Write-FixtureFile $currentSave $main 'Current appeared during import' }
    Invoke-Fixture 3
    Assert-Rise (!(Test-RiseProfile $to)) 'new Current progress stops a pending import'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'Current appeared during import') 'retry selects new Current progress'

    New-LaunchCase 'LateFieldSave'
    $state.AfterAlbum = { Write-FixtureFile $fieldSave $main 'Field appeared during import' }
    Invoke-Fixture 3
    Assert-Rise (!(Test-RiseProfile $to)) 'new Field progress stops a pending import'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'Field appeared during import') 'retry selects new Field progress'

    New-LaunchCase 'FirstAlbum' -NoGamepad
    Write-FixtureFile $fieldSave 'Photos\field.png' 'newest album'
    Write-FixtureFile $currentSave 'Photos\current.png' 'older album'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\field.png')) -eq 'newest album' -and
        !(Test-Path -LiteralPath (Join-Path $to 'Photos\current.png')) -and
        !(Test-RiseSlots $to)) 'when all saves are empty the Field album wins'

    New-LaunchCase 'LateRiverSave'
    $state.AfterAlbum = { Write-FixtureFile $to $backup 'River progress' }
    Invoke-Fixture 3
    Assert-Rise (!(Test-Path -LiteralPath (Join-Path $to $main)) -and
        [IO.File]::ReadAllText((Join-Path $to $backup)) -eq 'River progress') 'concurrent River save wins intact'

    New-LaunchCase 'ConcurrentImporter'
    Write-FixtureFile $to '.RiseLaunch.lock' 'other launcher'
    Invoke-Fixture 1
    Assert-Rise (!(Test-RiseProfile $to) -and
        [IO.File]::ReadAllText((Join-Path $to '.RiseLaunch.lock')) -eq 'other launcher') 'contention preserves the other launcher lock'

    New-LaunchCase 'AlbumOnly' -NoGamepad
    Write-FixtureFile $currentSave 'Photos\only.png' 'only album'
    Invoke-Fixture 0
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to 'Photos\only.png')) -eq 'only album' -and
        !(Test-RiseSlots $to)) 'an album alone can be recovered without synthesizing progress'

    # A PS7 parent can leave Windows PowerShell without the normal Utility module
    # search path. Disable autoloading only in an isolated PS5 child process.
    New-LaunchCase 'UtilityPath' -NoGamepad
    Write-FixtureFile $currentSave $main 'hash check'
    Write-FixtureFile $currentSave 'Photos\test.png' 'album hash'
    Write-FixtureFile $fixture 'CheckUtility.ps1' @'
param([string]$Entry, [string]$Project)
$ErrorActionPreference = 'Stop'
. $Entry
function Get-Process {}
function Start-RiseProcess($Info) { $script:launched = $true }
$env:PSModulePath = Join-Path $Project 'Tools'
$PSModuleAutoLoadingPreference = 'None'
Remove-Module -Name Microsoft.PowerShell.Utility -Force -ErrorAction SilentlyContinue
if (Get-Command Get-FileHash -ErrorAction SilentlyContinue) { exit 4 }
$result = Invoke-RiseLaunch $Project @() $false
if ($result -ne 0 -or !$script:launched) { exit 5 }
'UTILITY_IMPORT_OK'
'@
    $probe = Join-Path $fixture 'CheckUtility.ps1'
    $message = & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File $probe $entry $project
    Assert-Rise ($LASTEXITCODE -eq 0 -and $message -contains 'UTILITY_IMPORT_OK') "Windows PowerShell explicit Utility import, exit $LASTEXITCODE"
    Assert-Rise ([IO.File]::ReadAllText((Join-Path $to $main)) -eq 'hash check' -and
        [IO.File]::ReadAllText((Join-Path $to 'Photos\test.png')) -eq 'album hash') 'hash-verified profile and album without module discovery'
    Write-Host "RISE_START PASS checks=$checks"
} finally {
    $target = [IO.Path]::GetFullPath($fixture)
    if ([IO.Path]::GetDirectoryName($target) -eq $base.TrimEnd('\','/') -and
        [IO.Path]::GetFileName($target) -match '^LureRise-[a-f0-9]{32}$' -and (Test-Path -LiteralPath $target)) {
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
