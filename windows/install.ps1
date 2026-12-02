<#
.SYNOPSIS
    Installs snip for the current user (no administrator rights needed) and connects it to the PrtSc key.

.DESCRIPTION
    - copies snip.exe (and the uninstaller) to a folder of its own (default %LOCALAPPDATA%\Programs\snip);
    - adds a Start Menu shortcut, registers snip.exe for Win+R, and lists snip in Settings > Apps, whose
      Uninstall button runs uninstall.ps1;
    - runs  snip.exe --install, which starts snip now and at every sign-in.  That is what connects the PrtSc
      key: snip takes it with a keyboard hook while it runs, ahead of the screenshot program that had it,
      and that program has it again as soon as snip stops.  No Windows setting is changed, unless
      -DisableSnipKey is given;
    - checks that the running snip's keyboard hook is live.

    Registry values written, all under HKEY_CURRENT_USER:
      Software\Microsoft\Windows\CurrentVersion\Run                      snip   (start at sign-in)
      Software\Microsoft\Windows\CurrentVersion\App Paths\snip.exe              (Win+R "snip")
      Software\Microsoft\Windows\CurrentVersion\Uninstall\snip                  (Settings > Apps)
    and with -DisableSnipKey also
      Control Panel\Keyboard                PrintScreenKeyForSnippingEnabled = 0
      Software\snip                         SavedPrintScreenKeyForSnipping   (the value it had before:
                                            a number, or "absent"; uninstall puts exactly that back)

.PARAMETER InstallDir
    Where to put snip.exe.  Default: %LOCALAPPDATA%\Programs\snip

.PARAMETER NoStartup
    Do not start snip at sign-in (it is still started now).  PrtSc then works only while snip runs.

.PARAMETER DisableSnipKey
    Also turn off Windows' "Use the Print screen button to open screen snipping", recording its original
    state first.  Only needed if the old screenshot program still opens as well when PrtSc is pressed.

.PARAMETER Desktop
    Also make a shortcut on the Desktop.

.PARAMETER DryRun
    Say what would be done, and do nothing.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File install.ps1
#>
[CmdletBinding()]
param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\snip'),
    [switch]$NoStartup,
    [switch]$DisableSnipKey,
    [switch]$Desktop,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
function Say([string]$m) { Write-Host $m }
function Step([string]$what, [scriptblock]$do) {
    if ($DryRun) { Say "would: $what" } else { Say $what; & $do }
}
if ($NoStartup -and $DisableSnipKey) { throw '-DisableSnipKey goes with starting at sign-in; leave out -NoStartup.' }

# Run snip.exe (a Windows program, which PowerShell would not wait for) and show what it says.
function Invoke-Snip([string]$exe, [string[]]$arguments) {
    $out = [System.IO.Path]::GetTempFileName()
    $p = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -RedirectStandardError $out
    $null = $p.Handle      # without this, ExitCode reads as empty
    $p.WaitForExit()
    Get-Content $out | ForEach-Object { Say "  snip: $_" }
    Remove-Item -Force $out -ErrorAction SilentlyContinue
    return $p.ExitCode
}

# ---- where the files are
$here = $PSScriptRoot
$exeSrc = @((Join-Path $here 'snip.exe'), (Join-Path $here '..\snip.exe')) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $exeSrc) { throw "snip.exe is not next to this script ($here). Unpack the whole release, or build it (make)." }
$exeSrc = (Resolve-Path $exeSrc).Path
$exe = Join-Path $InstallDir 'snip.exe'
$version = (Get-Item $exeSrc).VersionInfo.ProductVersion
if (-not $version) { $version = '1.0' }
$startMenu = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\snip.lnk'
$appPaths = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\snip.exe'
$uninstKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\snip'

# ---- the files must be the ones that were released
$sums = Join-Path (Split-Path $exeSrc) 'SHA256SUMS'
if (Test-Path $sums) {
    foreach ($f in 'snip.exe', 'install.ps1', 'uninstall.ps1') {
        $path = Join-Path (Split-Path $exeSrc) $f
        if (-not (Test-Path $path)) { $path = Join-Path $here $f }
        $want = Select-String -Path $sums -Pattern ('\s' + [regex]::Escape($f) + '\s*$') | ForEach-Object { ($_.Line -split '\s+')[0] } | Select-Object -First 1
        $have = (Get-FileHash -Algorithm SHA256 $path).Hash.ToLower()
        if ($want -and $want.ToLower() -ne $have) { throw "$f does not match SHA256SUMS (expected $want, got $have). Download it again." }
    }
    Say 'the files match SHA256SUMS.'
}

# ---- a snip already running (an upgrade) is asked to quit, so that its file can be replaced
$running = Get-Process -Name snip -ErrorAction SilentlyContinue
if ($running) {
    Step 'asking the running snip to quit' {
        $old = ($running | Where-Object { $_.Path } | Select-Object -First 1).Path
        if ($old) { [void](Invoke-Snip $old @('--quit')) }
        Start-Sleep -Milliseconds 500
        Get-Process -Name snip -ErrorAction SilentlyContinue | Stop-Process -Force
    }
}

# ---- the program, and the ways to start and remove it
Step "copying snip.exe and the uninstaller to $InstallDir" {
    New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
    Copy-Item -Force $exeSrc $exe
    foreach ($f in 'uninstall.ps1', 'uninstall.cmd', 'README.txt') {
        $src = Join-Path $here $f
        if (Test-Path $src) { Copy-Item -Force $src (Join-Path $InstallDir $f) }
    }
}
function New-Shortcut([string]$path) {
    $s = (New-Object -ComObject WScript.Shell).CreateShortcut($path)
    $s.TargetPath = $exe; $s.WorkingDirectory = $InstallDir
    $s.Description = 'snip: PrtSc takes a screenshot straight into cropping'
    $s.Save()
}
Step 'adding the Start Menu shortcut' { New-Shortcut $startMenu }
if ($Desktop) { Step 'adding a Desktop shortcut' { New-Shortcut (Join-Path ([Environment]::GetFolderPath('Desktop')) 'snip.lnk') } }
Step 'registering snip.exe for Win+R' {
    New-Item -Path $appPaths -Force | Out-Null
    Set-ItemProperty -Path $appPaths -Name '(default)' -Value $exe
    Set-ItemProperty -Path $appPaths -Name 'Path' -Value $InstallDir
}
Step 'listing snip in Settings > Apps' {
    $un = 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "' + (Join-Path $InstallDir 'uninstall.ps1') + '" -Pause'
    New-Item -Path $uninstKey -Force | Out-Null
    Set-ItemProperty -Path $uninstKey -Name 'DisplayName' -Value 'snip'
    Set-ItemProperty -Path $uninstKey -Name 'DisplayVersion' -Value $version
    Set-ItemProperty -Path $uninstKey -Name 'Publisher' -Value 'David Walther'
    Set-ItemProperty -Path $uninstKey -Name 'DisplayIcon' -Value $exe
    Set-ItemProperty -Path $uninstKey -Name 'InstallLocation' -Value $InstallDir
    Set-ItemProperty -Path $uninstKey -Name 'UninstallString' -Value $un
    Set-ItemProperty -Path $uninstKey -Name 'QuietUninstallString' -Value ($un -replace ' -Pause$', '')
    Set-ItemProperty -Path $uninstKey -Name 'NoModify' -Value 1 -Type DWord
    Set-ItemProperty -Path $uninstKey -Name 'NoRepair' -Value 1 -Type DWord
    Set-ItemProperty -Path $uninstKey -Name 'EstimatedSize' -Value ([int]((Get-Item $exe).Length / 1024)) -Type DWord
}

# ---- connect the key: start at sign-in (and now)
if ($NoStartup) {
    Step 'starting snip (not at sign-in: -NoStartup)' { Start-Process -FilePath $exe }
} else {
    $a = @('--install'); if ($DisableSnipKey) { $a += '--disable-snip-key' }
    Step ('snip.exe ' + ($a -join ' ') + '  (start now and at every sign-in)') {
        $rc = Invoke-Snip $exe $a
        if ($rc -ne 0) { throw "snip.exe --install failed ($rc)." }
    }
}

# ---- is PrtSc connected?
if ($DryRun) { Say ''; Say '(a dry run: nothing was changed)'; return }
$rc = 1
for ($i = 0; $i -lt 10 -and $rc -ne 0; $i++) {
    Start-Sleep -Milliseconds 500
    $out = [System.IO.Path]::GetTempFileName()
    $p = Start-Process -FilePath $exe -ArgumentList '--probe' -PassThru -RedirectStandardError $out
    $null = $p.Handle      # without this, ExitCode reads as empty
    $p.WaitForExit(); $rc = $p.ExitCode
    $probe = Get-Content $out; Remove-Item -Force $out -ErrorAction SilentlyContinue
}
$probe | ForEach-Object { Say "  snip: $_" }
Say ''
if ($rc -eq 0) {
    Say "snip is installed in $InstallDir and PrtSc is connected."
    Say 'PrtSc: the screen, Shift+PrtSc: the window; F1 in snip lists the keys.'
    Say 'Remove it from Settings > Apps (snip, Uninstall), or with uninstall.cmd.'
} else {
    throw "snip is installed but its keyboard hook is not live (probe said $rc); PrtSc is not connected."
}
