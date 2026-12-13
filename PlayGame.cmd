@echo off
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0Tools\StartRise.ps1" -Prompt %*
exit /b %errorlevel%
