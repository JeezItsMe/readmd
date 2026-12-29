# Contributing

Bug reports, ideas and pull requests are welcome.

## Before you write code

ReadMD is meant to stay a small, pure reader. Please open an issue first for anything bigger than a fix. It does not take on editing, web engines, frameworks or runtime dependencies. The decisions and everything planned, skipped or dropped are in the [Author's checklist](https://jeezitsme.github.io/readmd/authors-checklist.html) (open it in a browser).

## Build and test

Build steps are in the [README](README.md#build).

Core tests:

```powershell
cmake -S core -B build/core -DREADMD_BUILD_TESTS=ON
cmake --build build/core --config Debug
ctest --test-dir build/core -C Debug --output-on-failure
```

Windows smoke test, after building:

```powershell
windows/tests/smoke.ps1 -Exe build/windows/Release/ReadMD.exe
```

## Windows build notes

Needs Visual Studio 2022 Build Tools with the "Desktop development with C++" workload (`Microsoft.VisualStudio.Workload.VCTools`, recommended components) and CMake 3.20+. The Build Tools include a CMake, but it's only on PATH in a "Developer PowerShell for VS 2022". A standalone CMake (`winget install Kitware.CMake`) works from any shell.

From the repo root:

```powershell
cmake -S windows -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release
```

The result is `build/windows/Release/ReadMD.exe`, with no DLLs or redistributable needed. Use `-A Win32` and a separate `-B build/windows-x86` folder for 32-bit Windows 7/8 machines. Run it with a file: `build/windows/Release/ReadMD.exe path\to\file.md`.

**On GitHub:** `.github/workflows/windows.yml` builds x64 and x86 on every push to `main`, every pull request and every `v*` tag (Windows Server 2022, the same Build Tools and CMake commands). It fails if the exe needs any DLL other than the Windows system ones or isn't marked for Windows 7 (subsystem 6.00), and uploads each `ReadMD.exe` with its SHA-256 under the run's Artifacts. SignPath only signs builds made there, never local ones.

**Microsoft Store package:** `powershell -ExecutionPolicy Bypass -File windows\build-msix.ps1` builds both architectures into `build/msix/ReadMD-<version>.msixbundle` (Windows 10 1809+). It's unsigned. For a release, upload the one attached to the GitHub release, not a local build; Partner Center signs it. The identity in `windows/msix/AppxManifest.xml` comes from Partner Center → ReadMD → Product identity (Store ID `9NP455H9L23R`). The package icons come from `windows/res/make-icons.ps1`.

**Testing with Smart App Control on:** Windows 11 blocks unsigned local builds. Turn on the "Windows Sandbox" optional feature (`Containers-DisposableClientVM`, needs a reboot). Then copy `ReadMD.exe` and some `.md` files into a folder and open a `.wsb` file like this one:

```xml
<Configuration>
  <Networking>Disable</Networking>
  <MappedFolders>
    <MappedFolder><HostFolder>C:\path\to\test-folder</HostFolder><SandboxFolder>C:\ReadMD</SandboxFolder><ReadOnly>true</ReadOnly></MappedFolder>
  </MappedFolders>
  <LogonCommand><Command>C:\ReadMD\ReadMD.exe C:\ReadMD\sample.md</Command></LogonCommand>
</Configuration>
```

**Testing on Windows 7 and 8.1:** Windows Sandbox and Windows containers only run the host's own Windows, and Microsoft no longer offers ready-made Windows 7 VMs (the old "IE11 on Win7" VMs are gone). So Windows 7 runs in a Hyper-V virtual machine inside the dev PC's Windows: no BIOS changes, no second install on the laptop. Virtualization is already on, since Windows Sandbox works.
1. Turn on Hyper-V (admin PowerShell, then reboot): `Enable-WindowsOptionalFeature -Online -FeatureName Microsoft-Hyper-V-All`
2. Get a Windows 7 SP1 64-bit ISO. Microsoft no longer offers it for download, so use a Visual Studio (MSDN) subscription (my.visualstudio.com) or a disc or ISO you own, never random mirrors. The 64-bit edition runs both the x64 and x86 `ReadMD.exe`. No product key is needed: it runs unactivated for 30 days, and `slmgr /rearm` extends that up to 3 times.
3. Create a Generation 1 VM (Windows 7 can't boot as Generation 2), point its DVD drive at the ISO, install Windows with networking off, and take a checkpoint:
   ```powershell
   New-VM -Name Win7 -Generation 1 -MemoryStartupBytes 2GB -NewVHDPath D:\VMs\Win7.vhdx -NewVHDSizeBytes 40GB
   Set-VMDvdDrive -VMName Win7 -Path D:\ISO\win7sp1-x64.iso
   Start-VM Win7; vmconnect localhost Win7
   Checkpoint-VM -Name Win7 -SnapshotName "SP1 clean"
   ```
4. Test on "SP1 clean". Then install KB2670838 (Platform Update, from the Microsoft Update Catalog), test again, and take a second checkpoint, "Platform Update". Signed builds will also need KB4474419 (SHA-2 code signing support) on Windows 7.
5. Move builds in with a small transfer disk. Create it once, copy the exe and `.md` files onto it, and attach it while the VM is off. For each new build: shut the VM down, `Mount-VHD`, copy, `Dismount-VHD`, start the VM.
   ```powershell
   New-VHD -Path D:\VMs\transfer.vhdx -SizeBytes 1GB -Dynamic | Mount-VHD -Passthru | Initialize-Disk -PartitionStyle MBR -Passthru | New-Partition -AssignDriveLetter -UseMaximumSize | Format-Volume -FileSystem NTFS -NewFileSystemLabel ReadMD
   Dismount-VHD D:\VMs\transfer.vhdx
   Add-VMHardDiskDrive -VMName Win7 -ControllerType IDE -ControllerNumber 0 -ControllerLocation 1 -Path D:\VMs\transfer.vhdx
   ```
6. Check: it starts at all (the real test of the static CRT and Windows 7 imports), rendering, images, selection, the light theme, system DPI at 125% and 150%, and the Milestone 3 features. The VM has no GPU, so Direct2D draws in software, which is fine.

Windows 8.1 works the same way, as another Generation 1 VM.

Build settings (in `windows/CMakeLists.txt` and `core/CMakeLists.txt`): C++17, `/GR-` (no RTTI), `/EHs-c-` + `_HAS_EXCEPTIONS=0` (no exceptions), static C runtime (`/MT`), `_WIN32_WINNT=0x0601` (Windows 7 SP1). Only Direct2D 1.0 and DirectWrite 1.0 interfaces are used.

## Android build notes

Needs Android Studio's SDK with platform 36, NDK 29.0.14206865 and CMake 3.31.6, plus Java 17. From `android/`:

```powershell
.\gradlew assembleDebug
```

The app is `android/app/build/outputs/apk/debug/app-debug.apk`. `assembleRelease` makes the small, unsigned release build.

## Report server

`server/report/` is the Cloudflare Worker at report.readmd.org that emails reports on.

- Test: `node --test` in that folder.
- Deploy: `npx wrangler deploy`, then `npx wrangler secret put REPORT_TO` with an address already verified in Cloudflare Email Routing. Never commit that address.

## Pull requests

- Work on a branch and open a pull request. The maintainer reviews every change before it is merged.
- The checks on GitHub must pass.
- A fixed bug gets a test.
- Follow the C++ rules: C++17, no exceptions, no RTTI, standard library containers, RAII.

## License

Contributions come in under the same terms as ReadMD: GPL-3.0 with the [App Store exception](LICENSE-EXCEPTION.md). By opening a pull request you agree to that and confirm the work is yours to give.
