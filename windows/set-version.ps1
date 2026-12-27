# Writes a new Windows version number everywhere it appears.
#   windows\set-version.ps1 1.0.2
# version.h is the number's home; the build scripts read it from there.
param([Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version)

$ErrorActionPreference = 'Stop'
$utf8 = New-Object Text.UTF8Encoding $false

function Update-File($file, $pattern, $replacement) {
    $path = Join-Path $PSScriptRoot $file
    $text = [IO.File]::ReadAllText($path)
    if ($text -notmatch $pattern) { throw "$file has no match for $pattern" }
    [IO.File]::WriteAllText($path, [regex]::Replace($text, $pattern, $replacement), $utf8)
}

$commas = $Version.Replace('.', ',') + ',0'
Update-File 'src\version.h' '(?<=READMD_VERSION ")[\d.]+' $Version
foreach ($rc in 'src\readmd.rc', 'setup\setup.rc.in') {
    Update-File $rc '(?m)(?<=^(FILE|PRODUCT)VERSION )[\d,]+' $commas
    Update-File $rc '(?<="FileVersion", ")[\d.]+' "$Version.0"
}
foreach ($manifest in 'src\app.manifest', 'setup\setup.manifest') {
    Update-File $manifest '(?<=name="ReadMD\.\w+" version=")[\d.]+' "$Version.0"
}
"Windows version is now $Version"
