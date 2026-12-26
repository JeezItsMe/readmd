# Opens test files in ReadMD.exe and checks that the app loads each one and
# keeps running.  Usage: smoke.ps1 -Exe path\to\ReadMD.exe [-BigFileCrashes]
param(
    [Parameter(Mandatory)] [string] $Exe,
    # Known bug W11-F2 (docs/testing.md): the 32-bit build crashes on 10 MB.
    # The fix must remove this switch from the workflow, or the test fails.
    [switch] $BigFileCrashes
)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$dir = Join-Path ([IO.Path]::GetTempPath()) "readmd-smoke-$PID"
New-Item -ItemType Directory -Force $dir | Out-Null
$utf8 = New-Object Text.UTF8Encoding($false)

$sample = @'
# Heading

A paragraph with **bold**, *italic*, `code` and [a link](https://example.com).

- [x] done
- [ ] open

> [!NOTE]
> A note.

| a | b |
|---|--:|
| 1 | 2 |

```c
int main(void) { return 0; }
```

![missing picture](nothing.png)

'@

function Save($name, [byte[]] $bytes) { [IO.File]::WriteAllBytes((Join-Path $dir $name), $bytes) }
Save 'sample.md' $utf8.GetBytes($sample)
Save 'empty.md' (New-Object byte[] 0)
$random = New-Object byte[] 1MB
(New-Object Random 1).NextBytes($random)
Save 'random bytes.md' $random
Save 'nested.md' $utf8.GetBytes(('>' * 2000) + " deep`n`n" + ('*a ' * 2000))
$big = New-Object Text.StringBuilder
while ($big.Length -lt 10MB) { [void] $big.Append($sample).Append("`n") }
Save 'big.md' $utf8.GetBytes($big.ToString())

# Returns '' when the file opened and the app stayed up, else what went wrong.
function Open-InReadMD($name) {
    $process = Start-Process $Exe -ArgumentList "`"$(Join-Path $dir $name)`"" -PassThru
    $null = $process.Handle  # keeps the exit code readable
    try {
        $deadline = (Get-Date).AddSeconds(120)
        while ($true) {
            Start-Sleep -Milliseconds 500
            $process.Refresh()
            if ($process.HasExited) { return "closed by itself, exit code 0x{0:X8}" -f $process.ExitCode }
            if ($process.MainWindowTitle -eq "$name - ReadMD") { break }
            if ((Get-Date) -gt $deadline) { return "not open after 120 s (window title '$($process.MainWindowTitle)')" }
        }
        # The title is set before layout and drawing: wait for those to finish.
        $null = $process.WaitForInputIdle(120000)
        Start-Sleep -Seconds 5
        $process.Refresh()
        if ($process.HasExited) { return "closed by itself, exit code 0x{0:X8}" -f $process.ExitCode }
        if (-not $process.Responding) { return 'not responding' }
        return ''
    } finally {
        if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    }
}

# Crash reports go to a folder of the test's own, so none of the user's are touched.
$realAppData = $env:LOCALAPPDATA
$env:LOCALAPPDATA = $dir
Add-Type -Namespace ReadMDTest -Name Win -MemberDefinition @"
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string title);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr w, uint msg, IntPtr wp, IntPtr lp);
"@

$failures = 0

# A forced crash leaves one report, without folder or user names; the next start
# offers to send it, once.
$crash = Start-Process $Exe -ArgumentList '--crash-test' -PassThru
if (-not $crash.WaitForExit(60000)) { $crash.Kill(); "FAILED  crash test did not close"; $failures++ }
$reports = @(Get-ChildItem "$dir\ReadMD\Crashes\*.new.txt" -ErrorAction SilentlyContinue)
if ($reports.Count -ne 1) { "FAILED  crash test left $($reports.Count) reports"; $failures++ }
else {
    $text = Get-Content $reports[0] -Raw
    $text
    if ($text -notmatch 'Exception 0xC0000005' -or $text -notmatch 'ReadMD\.exe\+0x') { "FAILED  report lacks the crash"; $failures++ }
    elseif ($text.Contains('\') -or ($env:USERNAME -and $text.Contains($env:USERNAME))) { "FAILED  report holds a path or the user name"; $failures++ }
    else { "ok      crash report written" }
    $next = Start-Process $Exe -PassThru
    $window = [IntPtr]::Zero
    for ($i = 0; $i -lt 120 -and $window -eq [IntPtr]::Zero; $i++) {
        Start-Sleep -Milliseconds 500
        $window = [ReadMDTest.Win]::FindWindow('#32770', 'ReadMD crash report')
    }
    if ($window -eq [IntPtr]::Zero) { "FAILED  next start did not offer the report"; $failures++ }
    elseif (Get-ChildItem "$dir\ReadMD\Crashes\*.new.txt") { "FAILED  report not marked as asked"; $failures++ }
    else { "ok      report offered on the next start" }
    $next.Kill(); $next.WaitForExit()
}

foreach ($name in 'sample.md', 'empty.md', 'random bytes.md', 'nested.md', 'big.md') {
    $problem = Open-InReadMD $name
    $expected = $name -eq 'big.md' -and $BigFileCrashes
    if (-not $problem -and -not $expected) { "ok      $name" }
    elseif ($problem -and $expected) { "known   $name (W11-F2): $problem" }
    elseif ($expected) { "FAILED  $name opened: W11-F2 looks fixed, remove -BigFileCrashes"; $failures++ }
    else { "FAILED  $name $problem"; $failures++ }
}
$env:LOCALAPPDATA = $realAppData
Remove-Item -Recurse -Force $dir
if ($failures) { throw "$failures smoke test(s) failed" }
