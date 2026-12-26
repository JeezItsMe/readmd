# Installs ReadMD silently, checks what it put on the PC, then uninstalls and
# checks that it is gone. Changes the PC it runs on: meant for a throwaway
# machine (GitHub's runners, a VM or Windows Sandbox).
# Usage: installer.ps1 -Setup path\to\ReadMD-Setup.exe [-AllUsers]
param(
    [Parameter(Mandatory)] [string] $Setup,
    [switch] $AllUsers   # needs an elevated PowerShell
)
$ErrorActionPreference = 'Stop'
$Setup = (Resolve-Path $Setup).Path

if ($AllUsers) {
    $base = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
    $folder = Join-Path $base 'ReadMD'
    $hive = 'HKLM:'
    $programs = [Environment]::GetFolderPath('CommonPrograms')
} else {
    $folder = Join-Path $env:LOCALAPPDATA 'Programs\ReadMD'
    $hive = 'HKCU:'
    $programs = [Environment]::GetFolderPath('Programs')
}
$shortcut = Join-Path $programs 'ReadMD.lnk'
$entry = "$hive\Software\Microsoft\Windows\CurrentVersion\Uninstall\ReadMD"
$capabilities = "$hive\Software\ReadMD\Capabilities"
$installed = @("$folder\ReadMD.exe", "$folder\LICENSES.txt", "$folder\Uninstall.exe", $shortcut, $entry, $capabilities)

if (Test-Path $folder) { throw "ReadMD is already installed in $folder; not touching it" }

function Invoke-Setup($exe, $arguments) {
    $process = Start-Process $exe -ArgumentList $arguments -PassThru
    $null = $process.Handle
    if (-not $process.WaitForExit(120000)) { $process.Kill(); throw "$exe did not finish" }
    if ($process.ExitCode -ne 0) { throw "$exe $arguments returned $($process.ExitCode)" }
}

$switches = @('/S')
if ($AllUsers) { $switches += '/allusers' }
Invoke-Setup $Setup $switches
foreach ($path in $installed) {
    if (-not (Test-Path $path)) { throw "after install, missing: $path" }
    "installed  $path"
}

Invoke-Setup "$folder\Uninstall.exe" @('/uninstall', '/S')
# A copy in the temporary folder does the removing after Uninstall.exe exits.
$deadline = (Get-Date).AddSeconds(60)
while ((Test-Path $folder) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
Start-Sleep -Seconds 2
foreach ($path in $installed + $folder) {
    if (Test-Path $path) { throw "after uninstall, still there: $path" }
}
'uninstalled, nothing left'
