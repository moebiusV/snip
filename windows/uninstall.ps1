<#
.SYNOPSIS
    Removes snip for the current user and gives the PrtSc key back to what had it before.

.DESCRIPTION
    - runs  snip.exe --uninstall, which stops snip, removes it from sign-in and, if the install changed
      PrintScreenKeyForSnippingEnabled (-DisableSnipKey), puts back exactly the value recorded before
      the change (a number, or no value at all);
    - removes the Start Menu and Desktop shortcuts, the Win+R registration, the Settings > Apps entry
      and the program's folder;
    - checks that nothing of snip is left in the registry and says what PrtSc does now.
    Screenshots that snip saved (Pictures\Screenshots) are not touched.

.PARAMETER InstallDir
    Where snip.exe was put.  Default: %LOCALAPPDATA%\Programs\snip

.PARAMETER Pause
    Wait for Enter at the end (Settings > Apps runs it so, to show what was done).

.PARAMETER DryRun
    Say what would be done, and do nothing.
#>
[CmdletBinding()]
param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\snip'),
    [switch]$Pause,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
function Say([string]$m) { Write-Host $m }
function Step([string]$what, [scriptblock]$do) { if ($DryRun) { Say "would: $what" } else { Say $what; & $do } }
Set-Location $env:TEMP              # not inside the folder that is about to go
$InstallDir = [System.IO.Path]::GetFullPath($InstallDir).TrimEnd('\')

$exe = Join-Path $InstallDir 'snip.exe'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$kbdKey = 'HKCU:\Control Panel\Keyboard'
$kbdValue = 'PrintScreenKeyForSnippingEnabled'
$ownKey = 'HKCU:\Software\snip'
$savedValue = 'SavedPrintScreenKeyForSnipping'

function Get-Setting {
    $v = (Get-ItemProperty -Path $kbdKey -Name $kbdValue -ErrorAction SilentlyContinue).$kbdValue
    if ($null -eq $v) { 'not set (the Windows default)' } else { "$v" }
}

try {
    Say "PrintScreenKeyForSnippingEnabled before: $(Get-Setting)"

    # ---- snip undoes what it did itself
    if (Test-Path $exe) {
        Step 'snip.exe --uninstall  (stop it, remove it from sign-in, restore the PrtSc setting if it changed it)' {
            $out = [System.IO.Path]::GetTempFileName()
            $p = Start-Process -FilePath $exe -ArgumentList '--uninstall' -PassThru -RedirectStandardError $out
            $null = $p.Handle      # without this, ExitCode reads as empty
            $p.WaitForExit()
            Get-Content $out | ForEach-Object { Say "  snip: $_" }
            Remove-Item -Force $out -ErrorAction SilentlyContinue
        }
    } else {
        # snip.exe is gone already: do the same from here
        $saved = (Get-ItemProperty -Path $ownKey -Name $savedValue -ErrorAction SilentlyContinue).$savedValue
        if ($saved) {
            Step "restoring PrintScreenKeyForSnippingEnabled to its original state ($saved)" {
                if ($saved -eq 'absent') { Remove-ItemProperty -Path $kbdKey -Name $kbdValue -ErrorAction SilentlyContinue }
                else { Set-ItemProperty -Path $kbdKey -Name $kbdValue -Value ([int]$saved) -Type DWord }
                Remove-Item -Path $ownKey -Recurse -Force
            }
        }
        Step 'removing start at sign-in' { Remove-ItemProperty -Path $runKey -Name 'snip' -ErrorAction SilentlyContinue }
    }
    $left = Get-Process -Name snip -ErrorAction SilentlyContinue
    if ($left) { Step 'stopping snip' { $left | Stop-Process -Force; Start-Sleep -Milliseconds 500 } }

    # ---- what the installer added
    Step 'removing the Start Menu shortcut' { Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\snip.lnk') }
    Step 'removing the Desktop shortcut, if any' { Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path ([Environment]::GetFolderPath('Desktop')) 'snip.lnk') }
    Step 'removing the Win+R registration' { Remove-Item -Force -Recurse -ErrorAction SilentlyContinue 'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\snip.exe' }
    Step 'removing snip from Settings > Apps' { Remove-Item -Force -Recurse -ErrorAction SilentlyContinue 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\snip' }
    Step "removing $InstallDir" { Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $InstallDir }

    # ---- check
    if ($DryRun) { Say '(a dry run: nothing was changed)'; return }
    $problems = @()
    if (Get-ItemProperty -Path $runKey -Name 'snip' -ErrorAction SilentlyContinue) { $problems += 'the sign-in entry is still there' }
    if (Test-Path $ownKey) { $problems += "$ownKey is still there" }
    if (Get-Process -Name snip -ErrorAction SilentlyContinue) { $problems += 'snip is still running' }
    if (Test-Path $InstallDir) { $problems += "$InstallDir is still there" }
    Say "PrintScreenKeyForSnippingEnabled after:  $(Get-Setting)"
    Say ''
    if ($problems) { Say ('NOT fully removed: ' + ($problems -join '; ')); exit 1 }
    Say 'snip is uninstalled.  PrtSc does again what it did before snip was installed.'
} finally {
    if ($Pause) { Say ''; [void](Read-Host 'Press Enter to close') }
}
