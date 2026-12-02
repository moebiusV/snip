@echo off
rem uninstall.cmd -- runs uninstall.ps1 whatever the PowerShell execution policy is.
rem The script is copied out first and all is one line, since this folder is removed.
copy /y "%~dp0uninstall.ps1" "%TEMP%\snip-uninstall.ps1" >nul & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%TEMP%\snip-uninstall.ps1" -InstallDir "%~dp0." -Pause %* & del "%TEMP%\snip-uninstall.ps1" >nul 2>&1 & exit /b
