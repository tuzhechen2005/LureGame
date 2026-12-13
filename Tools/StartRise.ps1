#requires -Version 5.1
# PlayGame.cmd opts into keyboard prompts. Direct PowerShell calls never wait by default.
param([switch]$Prompt)

function Test-RiseBusy([string]$Windows) {
    $launcher = Join-Path $Windows 'LureGame.exe'
    $game = Join-Path $Windows 'LureGame\Binaries\Win64\LureGame.exe'
    foreach ($process in Get-Process -Name LureGame -ErrorAction SilentlyContinue) {
        $path = $process.Path
        # Fail closed if Windows cannot identify a live process during first import.
        if ($path -eq $launcher -or $path -eq $game -or (!$path -and !$process.HasExited)) { return $true }
    }
    return $false
}

function Read-RiseRetry {
    Write-Host '请自行保存并退出游戏，然后按 Enter 重试，或按 Esc 取消。'
    do { $key = [Console]::ReadKey($true).Key } until ($key -in 'Enter','Escape')
    return $key -eq 'Enter'
}

function Copy-RiseAlbum([string]$From, [string]$To, [string]$Edition) {
    if (!(Test-Path -LiteralPath $From -PathType Container)) { return }
    $count = 0
    $renamed = 0
    foreach ($photo in Get-ChildItem -LiteralPath $From -File -Force -Filter '*.png') {
        $digest = (Get-FileHash -LiteralPath $photo.FullName -Algorithm SHA256).Hash
        $dest = Join-Path $To $photo.Name
        $suffix = 0
        while (Test-Path -LiteralPath $dest) {
            if ((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -eq $digest) { break }
            $suffix++
            $dest = Join-Path $To ('{0}_{1}_{2}.png' -f $photo.BaseName, $Edition, $suffix)
        }
        if (Test-Path -LiteralPath $dest) { continue }
        [void][IO.Directory]::CreateDirectory($To)
        $temp = Join-Path $To ('.' + [guid]::NewGuid().ToString('N') + '.tmp')
        try {
            [IO.File]::Copy($photo.FullName, $temp, $false)
            if ((Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash -ne $digest) {
                throw '相册校验失败。请在旧版完全退出后重试。'
            }
            [IO.File]::Move($temp, $dest)
        } finally {
            if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
        }
        $count++
        if ($suffix) { $renamed++ }
    }
    Write-Host "已复制并校验 $count 张照片，其中 $renamed 张同名照片已另存。"
}

function Test-RiseSlots([string]$Saved) {
    if (Test-Path -LiteralPath (Join-Path $Saved 'SaveGames') -PathType Leaf) {
        throw '存档目录异常，请保留原文件并检查 SaveGames 目录。'
    }
    $present = $false
    foreach ($name in 'WildwaterV1.sav','WildwaterRecoveryV1.sav') {
        $slot = Join-Path $Saved "SaveGames\$name"
        if (Test-Path -LiteralPath $slot -PathType Container) {
            throw '存档槽位路径异常，已停止迁移。'
        }
        if (Test-Path -LiteralPath $slot -PathType Leaf) { $present = $true }
    }
    return $present
}

function Get-RiseEditions {
    # One priority list drives the source paths and the matching import markers.
    return [ordered]@{
        Field   = 'Field-20261213'
        Current = 'Current-20261212'
        Rise    = 'Rise-20261212'
        Gamepad = 'Gamepad-20261212'
    }
}

function Test-RiseProfile([string]$Saved) {
    # A completed import also protects a profile whose slots were intentionally cleared.
    foreach ($version in (Get-RiseEditions).Values) {
        if (Test-Path -LiteralPath (Join-Path $Saved ".$version.imported")) { return $true }
    }
    return Test-RiseSlots $Saved
}

function Get-RiseSource([System.Collections.IDictionary]$Sources) {
    # Older launchers could leave a marker even if there were no saves.
    # A recovery slot alone is progress. Never fill in a second slot from a different release.
    foreach ($name in $Sources.Keys) {
        if (Test-RiseSlots $Sources[$name]) { return $name }
    }
    # An album can survive a profile reset. Prefer it only if no old save exists.
    foreach ($name in $Sources.Keys) {
        $album = Join-Path $Sources[$name] 'Photos'
        if ((Test-Path -LiteralPath $album -PathType Container) -and
            (Get-ChildItem -LiteralPath $album -File -Force -Filter '*.png' | Select-Object -First 1)) { return $name }
    }
    return $null
}

function Test-RiseMigrationBusy([string[]]$Packages) {
    foreach ($windows in $Packages) {
        if (Test-RiseBusy $windows) { return $true }
    }
    return $false
}

function Start-RiseProcess([Diagnostics.ProcessStartInfo]$Info) {
    [Diagnostics.Process]::Start($Info).Dispose()
}

function ConvertTo-RiseArgument([string]$Value) {
    # Windows PowerShell's .NET Framework has no ProcessStartInfo.ArgumentList.
    # Keep -Flag= outside quotes for UE. Double backslashes preceding each quote.
    if ($Value -and $Value -notmatch '[\s"]') { return $Value }
    $prefix = ''
    if ($Value -match '^(-[^=\s"]+=)(.*)$') {
        $prefix = $Matches[1]
        $Value = $Matches[2]
    }
    $escaped = $Value -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1'
    return $prefix + '"' + $escaped + '"'
}

function Invoke-RiseLaunch([string]$Root, [string[]]$GameArgs, [bool]$CanPrompt) {
    $ErrorActionPreference = 'Stop'
    $new = Join-Path $Root 'Release\River-20261213\Windows'
    $versions = Get-RiseEditions
    $older = [ordered]@{}
    foreach ($name in $versions.Keys) {
        $older[$name] = Join-Path $Root ('Release\{0}\Windows' -f $versions[$name])
    }
    $packages = @($older.Values) + $new
    $sources = [ordered]@{}
    foreach ($name in $older.Keys) { $sources[$name] = Join-Path $older[$name] 'LureGame\Saved' }
    $to = Join-Path $new 'LureGame\Saved'
    $exe = Join-Path $new 'LureGame.exe'
    $lock = $null
    try {
        foreach ($file in $exe,(Join-Path $new 'LureGame\Binaries\Win64\LureGame.exe')) {
            if (!(Test-Path -LiteralPath $file -PathType Leaf)) {
                throw '未找到完整的新版游戏。请检查 Release\River-20261213\Windows 目录。'
            }
        }
        if (!(Test-RiseProfile $to) -and ($older.Values | Where-Object { Test-Path -LiteralPath $_ -PathType Container })) {
            # A batch file started from a PowerShell 7 parent can inherit a
            # module path that lacks Windows PowerShell's file hash function.
            if ($PSVersionTable.PSVersion.Major -eq 5) {
                $utility = Join-Path $PSHOME 'Modules\Microsoft.PowerShell.Utility\Microsoft.PowerShell.Utility.psd1'
                Import-Module -Name $utility -ErrorAction Stop
            }
            while (Test-RiseMigrationBusy $packages) {
                Write-Host '游戏仍在运行，已暂停首次迁移。当前游戏不会被关闭。'
                if (!$CanPrompt) { Write-Host '请在游戏退出后重新启动。'; return 3 }
                if (!(Read-RiseRetry)) { Write-Host '已取消启动，未更改存档。'; return 2 }
            }

            [void][IO.Directory]::CreateDirectory($to)
            $lock = [IO.FileStream]::new((Join-Path $to '.RiseLaunch.lock'), [IO.FileMode]::CreateNew,
                [IO.FileAccess]::Write, [IO.FileShare]::None, 4096, [IO.FileOptions]::DeleteOnClose)
            # Select after waiting: the latest save may only appear when the player exits.
            # Empty installations have nothing to import and should not leave a marker.
            $edition = if (!(Test-RiseProfile $to)) { Get-RiseSource $sources }
            if ($edition) {
                $from = $sources[$edition]
                $hasSlots = Test-RiseSlots $from
                # Copy the album first. An interrupted transfer can resume while both save slots remain empty.
                Copy-RiseAlbum (Join-Path $from 'Photos') (Join-Path $to 'Photos') $edition
                if ((Test-RiseMigrationBusy $packages) -or (Test-RiseProfile $to) -or
                    (Get-RiseSource $sources) -ne $edition -or
                    (Test-RiseSlots $from) -ne $hasSlots) {
                    Write-Host '游戏正在运行或存档已变化，已暂停迁移。请保存退出后再试。'
                    return 3
                }
                & (Join-Path $Root 'Tools\CopyJourneySave.ps1') -SourceDirectory (Join-Path $from 'SaveGames') -TargetDirectory (Join-Path $to 'SaveGames') -Confirm:$false | Write-Host
                if ($hasSlots -and !(Test-RiseSlots $to)) { throw '未能确认存档迁移结果，请检查旧版存档后重试。' }
                [IO.File]::Open((Join-Path $to ('.{0}.imported' -f $versions[$edition])), [IO.FileMode]::CreateNew).Dispose()
                Write-Host "首次准备完成，已保留 $edition 版原存档和照片。"
            }
        }
        # Preserve individual arguments, including quoted values with spaces. Keep the original asynchronous launch.
        $info = [Diagnostics.ProcessStartInfo]::new($exe)
        $info.UseShellExecute = $false
        $info.WorkingDirectory = $new
        $items = foreach ($arg in @('-windowed','-ResX=1600','-ResY=900') + $GameArgs) { ConvertTo-RiseArgument $arg }
        $info.Arguments = $items -join ' '
        Start-RiseProcess $info
        Write-Host '已启动《野水》。'
        return 0
    } catch {
        $cause = $_.Exception.GetBaseException()
        $reason = if ($cause -is [IO.IOException] -or $cause -is [UnauthorizedAccessException]) {
            '请确认各版游戏均已退出，并检查磁盘空间和文件夹写入权限。'
        } elseif ($cause -is [ComponentModel.Win32Exception]) {
            '无法启动新版游戏，请检查安装文件是否完整。'
        } else { $cause.Message }
        Write-Host "启动失败，旧版文件已保留。$reason"
        if ($CanPrompt) { [void](Read-Host '按 Enter 关闭') }
        return 1
    } finally {
        if ($lock) { $lock.Dispose() }
    }
}

# Dot-sourcing only defines the functions for isolated fixture tests.
if ($MyInvocation.InvocationName -ne '.') {
    $interactive = $Prompt -and [Environment]::UserInteractive -and ![Console]::IsInputRedirected -and
        ![Console]::IsOutputRedirected -and ([Environment]::GetCommandLineArgs() -notcontains '-NonInteractive') -and
        !($args -match '^-(unattended|nullrhi|Lure\w*(Test|Capture))$')
    exit (Invoke-RiseLaunch (Split-Path -Parent $PSScriptRoot) $args $interactive)
}
