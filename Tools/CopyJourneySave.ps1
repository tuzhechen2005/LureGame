<#
.SYNOPSIS
    将 Journey 的主档和备用档复制到 Trails，保留旧档。运行前请关闭两版游戏。
.DESCRIPTION
    参数指向 SaveGames 目录。目标中任一槽位已存在时整组跳过。
    -WhatIf 只预览，不创建目录。成功时校验 SHA-256，不显示个人进度。
.EXAMPLE
    .\Tools\CopyJourneySave.ps1 -WhatIf
.EXAMPLE
    .\Tools\CopyJourneySave.ps1 -SourceDirectory 'D:\Old\SaveGames' -TargetDirectory 'D:\New\SaveGames'
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [ValidateNotNullOrEmpty()]
    [string]$SourceDirectory = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Release\Journey-20261212\Windows\LureGame\Saved\SaveGames'),
    [ValidateNotNullOrEmpty()]
    [string]$TargetDirectory = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Release\Trails-20261212\Windows\LureGame\Saved\SaveGames')
)

$ErrorActionPreference = 'Stop'
$source = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($SourceDirectory)
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($TargetDirectory)
$slots = 'WildwaterV1.sav', 'WildwaterRecoveryV1.sav'

function Test-LureDestinationOccupied {
    foreach ($name in $slots) {
        if (Test-Path -LiteralPath (Join-Path $target $name)) { return $true }
    }
    return $false
}

if (Test-LureDestinationOccupied) {
    '目标已存在主档或备用档，整组跳过，未覆盖任何文件。'
    return
}
if (Test-Path -LiteralPath $target -PathType Leaf) { throw '目标路径指向文件，请指定 SaveGames 目录。' }
$available = @($slots | Where-Object { Test-Path -LiteralPath (Join-Path $source $_) -PathType Leaf })
if (!$available.Count) {
    '源目录未找到主档或备用档，未复制任何文件。'
    return
}
if (!$PSCmdlet.ShouldProcess($target, "复制并校验 $($available -join '、')")) { return }

$batch = [Guid]::NewGuid().ToString('N')
$files = @()
$lock = $null
try {
    # Keep both source handles open for reading only, denying concurrent writes.
    foreach ($name in $available) {
        $item = [pscustomobject]@{
            Name = $name
            Source = $null
            Digest = $null
            Temp = Join-Path $target ".$name.$batch.tmp"
            Final = Join-Path $target $name
            Staged = $false
            Published = $false
        }
        $files += $item
        $item.Source = [IO.File]::Open((Join-Path $source $name), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
        $item.Digest = (Get-FileHash -InputStream $item.Source -Algorithm SHA256).Hash
        $item.Source.Position = 0
    }

    [void][IO.Directory]::CreateDirectory($target)
    $lock = [IO.FileStream]::new((Join-Path $target '.CopyJourneySave.lock'), [IO.FileMode]::CreateNew,
        [IO.FileAccess]::Write, [IO.FileShare]::None, 4096, [IO.FileOptions]::DeleteOnClose)

    # Stage and verify the whole pair before either slot can become visible.
    foreach ($item in $files) {
        $output = [IO.File]::Open($item.Temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        $item.Staged = $true
        try {
            $item.Source.CopyTo($output)
            $output.Flush($true)
        } finally {
            $output.Dispose()
        }
        if ((Get-FileHash -LiteralPath $item.Temp -Algorithm SHA256).Hash -ne $item.Digest) {
            throw "暂存校验失败，未迁移 $($item.Name)"
        }
    }
    if (Test-LureDestinationOccupied) {
        '复制期间目标出现了存档，整组跳过。'
        return
    }
    foreach ($item in $files) {
        # Same-directory rename, never replace a file created after the check.
        [IO.File]::Move($item.Temp, $item.Final)
        $item.Staged = $false
        $item.Published = $true
        if ((Get-FileHash -LiteralPath $item.Final -Algorithm SHA256).Hash -ne $item.Digest) {
            throw "目标校验失败，请保留两版存档并检查 $($item.Name)"
        }
    }
    "已复制 $($files.Count) 份存档并通过 SHA-256 校验，源文件已保留。"
} catch {
    # Roll back only files published by this call and still byte-identical.
    foreach ($item in $files) {
        if ($item.Published -and [IO.File]::Exists($item.Final) -and
            (Get-FileHash -LiteralPath $item.Final -Algorithm SHA256).Hash -eq $item.Digest) {
            [IO.File]::Delete($item.Final)
        }
    }
    throw
} finally {
    foreach ($item in $files) {
        if ($item.Source) { $item.Source.Dispose() }
        if ($item.Staged) { [IO.File]::Delete($item.Temp) }
    }
    if ($lock) { $lock.Dispose() }
}
