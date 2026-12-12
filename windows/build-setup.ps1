# Builds ReadMD.exe (64-bit and 32-bit), then ReadMD-Setup.exe holding both.
# Result: build\setup\Release\ReadMD-Setup.exe
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $cmake = & $vswhere -latest -products * -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1
}
if (-not $cmake) { throw 'CMake not found' }

function Invoke-CMake { & $cmake @args; if ($LASTEXITCODE -ne 0) { throw "cmake failed: $args" } }

$gen = 'Visual Studio 17 2022'
Invoke-CMake -S "$root\windows" -B "$root\build\windows-x64" -G $gen -A x64
Invoke-CMake --build "$root\build\windows-x64" --config Release
Invoke-CMake -S "$root\windows" -B "$root\build\windows-x86" -G $gen -A Win32
Invoke-CMake --build "$root\build\windows-x86" --config Release
Invoke-CMake -S "$root\windows\setup" -B "$root\build\setup" -G $gen -A Win32 `
    "-DREADMD_X64=$root\build\windows-x64\Release\ReadMD.exe" "-DREADMD_X86=$root\build\windows-x86\Release\ReadMD.exe"
Invoke-CMake --build "$root\build\setup" --config Release
"Built $root\build\setup\Release\ReadMD-Setup.exe"
