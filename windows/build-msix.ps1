# Builds the Microsoft Store package: ReadMD.exe (64-bit and 32-bit) in one
# bundle. Result: build\msix\ReadMD-<version>.msixbundle
# The version comes from src\version.h. With -Apps <folder>, ReadMD.exe is taken
# from <folder>\x64 and <folder>\x86 instead of being built here.
#
# The bundle is unsigned: upload it to Partner Center, which signs it.
param([string]$Apps)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = "$root\build\msix"
if ($Apps) { $Apps = (Resolve-Path $Apps).Path }
if ([IO.File]::ReadAllText("$PSScriptRoot\src\version.h") -notmatch 'READMD_VERSION "(\d+\.\d+\.\d+)"') { throw 'No version in version.h' }
$Version = $Matches[1] + '.0'  # the Store needs major > 0 and a last part of 0

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $cmake = & $vswhere -latest -products * -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1
}
if (-not $cmake) { throw 'CMake not found' }
$sdk = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" |
    Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
if (-not $sdk) { throw 'Windows 10 SDK (makeappx.exe) not found' }
$makeappx = $sdk.FullName
$makepri = Join-Path $sdk.DirectoryName 'makepri.exe'

function Invoke-Tool($tool) { & $tool @args; if ($LASTEXITCODE -ne 0) { throw "$tool failed: $args" } }

if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory "$out\bundle" | Out-Null

# Without <packaging>, makepri keeps every icon size in one resources.pri.
Invoke-Tool $makepri createconfig /cf "$out\priconfig.xml" /dq en-US /o
[xml]$pri = Get-Content "$out\priconfig.xml"
$split = $pri.resources.SelectSingleNode('packaging')
if ($split) { [void]$pri.resources.RemoveChild($split) }
$pri.Save("$out\priconfig.xml")

$template = [IO.File]::ReadAllText("$PSScriptRoot\msix\AppxManifest.xml")
foreach ($arch in @(@('x64', 'x64'), @('x86', 'Win32'))) {
    $name, $platform = $arch
    if ($Apps) {
        $exe = "$Apps\$name\ReadMD.exe"
    } else {
        Invoke-Tool $cmake -S "$root\windows" -B "$root\build\windows-$name" -G 'Visual Studio 17 2022' -A $platform
        Invoke-Tool $cmake --build "$root\build\windows-$name" --config Release
        $exe = "$root\build\windows-$name\Release\ReadMD.exe"
    }

    $pkg = "$out\$name"
    New-Item -ItemType Directory $pkg | Out-Null
    Copy-Item "$PSScriptRoot\msix\Assets" $pkg -Recurse
    Copy-Item $exe $pkg
    $licenses = foreach ($part in 'LICENSE-EXCEPTION.md', 'core/third_party/md4c/LICENSE', 'LICENSE') {
        "===== $part =====`n`n" + [IO.File]::ReadAllText("$root\$part")
    }
    [IO.File]::WriteAllText("$pkg\LICENSES.txt", ($licenses -join "`n"))
    [IO.File]::WriteAllText("$pkg\AppxManifest.xml", $template.Replace('@VERSION@', $Version).Replace('@ARCH@', $name))
    Invoke-Tool $makepri new /pr $pkg /cf "$out\priconfig.xml" /mn "$pkg\AppxManifest.xml" /of "$pkg\resources.pri" /o
    Invoke-Tool $makeappx pack /d $pkg /p "$out\bundle\ReadMD-$name.msix" /o
}
Invoke-Tool $makeappx bundle /d "$out\bundle" /bv $Version /p "$out\ReadMD-$Version.msixbundle" /o
"Built $out\ReadMD-$Version.msixbundle"
