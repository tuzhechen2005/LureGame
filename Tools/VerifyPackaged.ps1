param(
    [string]$GameExe = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Release\River-20261213\Windows\LureGame\Binaries\Win64\LureGame.exe')
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'VerifyShore.ps1') -Packaged -GameExe $GameExe
