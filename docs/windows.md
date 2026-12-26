# Windows app checklist

C++17 + Win32 + Direct2D/DirectWrite. Windows 7 SP1 → 11. A single `ReadMD.exe` with no dependencies.

## Build

Needs Visual Studio 2022 Build Tools with the "Desktop development with C++" workload (`Microsoft.VisualStudio.Workload.VCTools`, recommended components) and CMake 3.20+. The Build Tools include a CMake, but it's only on PATH in a "Developer PowerShell for VS 2022". A standalone CMake (`winget install Kitware.CMake`) works from any shell.

From the repo root:

```powershell
cmake -S windows -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release
```

The result is `build/windows/Release/ReadMD.exe`, with no DLLs or redistributable needed. Use `-A Win32` and a separate `-B build/windows-x86` folder for 32-bit Windows 7/8 machines. Run it with a file: `build/windows/Release/ReadMD.exe path\to\file.md`.

**On GitHub:** `.github/workflows/windows.yml` builds x64 and x86 on every push to `main`, every pull request and every `v*` tag (Windows Server 2022, the same Build Tools and CMake commands). It fails if the exe needs any DLL other than the Windows system ones or isn't marked for Windows 7 (subsystem 6.00), and uploads each `ReadMD.exe` with its SHA-256 under the run's Artifacts. SignPath only signs builds made there, never local ones.

**Microsoft Store package:** `powershell -ExecutionPolicy Bypass -File windows\build-msix.ps1` builds both architectures into `build/msix/ReadMD-1.0.0.0.msixbundle` (Windows 10 1809+). It's unsigned: upload it to Partner Center, which signs it. The identity in `windows/msix/AppxManifest.xml` comes from Partner Center → ReadMD → Product identity (Store ID `9NP455H9L23R`). The package icons come from `windows/res/make-icons.ps1`.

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

## Setup
- [x] Install Visual Studio 2022 Build Tools (the C++ part) and CMake (2026-12-07: MSVC 14.44, Windows SDK 10.0.26100, bundled CMake 3.31)
- [x] Confirm the compiler can build a Windows 7-compatible `.exe` with the C runtime linked in (static CRT, OS/subsystem version 6.00, imports only system DLLs, no post-Windows 7 kernel32 calls; still to run on the Windows 7 VM)
- [x] Turn on Hyper-V on the dev PC (already on; the owner is in the "Hyper-V Administrators" group so Claude sessions can manage VMs)
- [x] Get a Windows 7 SP1 64-bit ISO (no official source left: an unofficial July 2015 Ultimate SP1 x64 build from the owner's own drive, used only inside the offline VM)
- [x] Windows 7 SP1 VM `Win7` (2026-12-09) with checkpoint "SP1 clean" and a transfer ISO; other checkpoints: "Platform Update installed + ReadMD files" (baseline) and "Platform Update removed (KB2670838 uninstalled)"
- Windows 8.1 VM: not needed, the 8.1 test is skipped (2026-12-26). Windows 10 non-Sandbox checks are done in the `Win10` VM
- [x] `windows/` folder with a CMake build that uses `core/`

## Milestone 1: first pixels
Tested 2026-12-07 in Windows Sandbox (Windows 11). Smart App Control on the dev PC blocks unsigned local builds, so run test builds in Windows Sandbox (see Build above).
- [x] Empty window with a title bar and menu
- [x] File → Open dialog, plus opening a file passed on the command line
- [x] Read the file, parse it with the core, draw headings and paragraphs with DirectWrite
- [x] Scrolling (mouse wheel, scrollbar, keyboard)

## Milestone 2: full Markdown rendering
Code done 2026-12-07. Seen working in Windows Sandbox: inline styles, links (web, `#anchor`, refusing non-Markdown files), local images with alt-text fallback, tables, selection highlight. **Still to hand-test:** nested lists/quotes, task checkboxes, note/warning boxes, pasting copied text, relative `.md` links, and the table column fix. Layout currently lives in `windows/src/view.cpp`; moving it into the platform-neutral core is a core checklist item.
- [x] Bold, italic, strikethrough, inline code
- [x] Links: click to open in the browser; relative `.md` links open in ReadMD; `#heading` links scroll; other local files and schemes are refused
- [x] Lists (nested, numbered, task lists with checkboxes)
- [x] Blockquotes, horizontal rules (plus GitHub `[!NOTE]`-style boxes, drawn as quotes)
- [x] Code blocks (monospace box)
- [x] Tables
- [x] Images (PNG, JPEG, GIF, ICO; SVG later) through WIC, local files only; remote images show alt text
- [x] **Text selection and copy:** mouse drag, double-click selects a word, triple-click a paragraph, Shift+click, Ctrl+A, Ctrl+C; right-click menu (Copy, Select All, Find, Open/Copy link)

## Milestone 3: reader features
Code done 2026-12-07 (except print). Builds clean, and every import exists on Windows 7. **Hand-tested 2026-12-08 in Windows Sandbox (Windows 11), all working:** themes, zoom (remembered), contents sidebar, next/previous heading, links with Back/Forward, new windows (Ctrl+N, middle-click, opening several files), theme following across windows, recent files, drag and drop, auto-reload and Reload, the F1 list. **Still to test:** touch (needs a touch screen), per-monitor DPI (needs two monitors with different scaling), the zoom percentage label (added after the test), Windows 7/8. Settings live in `HKCU\Software\ReadMD` (`Zoom`, `Theme`, `TableOfContents`, `Recent`), with no files next to the exe.
- [x] Light, dark and follow-system themes (View → Theme). Follow-system reads the Windows 10/11 app mode and switches live; Windows 7/8 stay light. Dark title bar and scrollbar on Windows 10 1809+. The menu bar and the Find dialog stay light (Windows has no documented dark menus)
- [x] Zoom 50–300% (Ctrl + / Ctrl − / Ctrl+0, Ctrl+wheel, touchpad pinch), remembered between sessions. The percentage shows at the bottom right for 1.5 s after each change
- [x] Table of contents sidebar (View → Table of Contents, Ctrl+Shift+O): headings 1–4, click to jump, highlights the current section, scrolls with the wheel. Hidden when the window is narrower than 560 DIPs. Remembered between sessions
- [x] Find in document (Ctrl+F, F3, Shift+F3; standard Windows Find dialog). Still to hand-test
- [x] Open recent files (File → Open Recent, last 10, Clear list). Missing files drop off the list when clicked
- [x] Drag and drop a file onto the window
- [x] Auto-reload when the file changes on disk (watches the folder, so editors that save by renaming work too; keeps the scroll position). F5, Ctrl+R, File → Reload and the right-click menu force a reload for cases the watcher misses (network shares, synced folders, WSL paths)
- [x] High-DPI and multi-monitor support: per-monitor v2 on Windows 10 1703+, per-monitor on 8.1, system DPI on 7/8 (manifest + `WM_DPICHANGED`; DPI APIs loaded at run time)
- [x] Keyboard shortcuts for everything (Help → Keyboard Shortcuts, F1). Back/Forward after following links (Alt+Left/Right, Backspace, mouse side buttons), next/previous heading (Ctrl+Down/Up)
- [x] Touch screens: one-finger pan with inertia, pinch to zoom (`WM_GESTURE`, Windows 7+); tap clicks links, press-and-hold opens the right-click menu. Untested on real touch hardware
- [x] Decide: tabs, multiple windows, or one file at a time. **Decided 2026-12-07: multiple windows, as many as you like, no tabs.** Each window is its own process (as when Explorer opens several files), so one window can't take the others down. File → New Window (Ctrl+N); File → Open with several files, or dropping several, opens the first here and each of the others in its own window; middle-click, Ctrl+click or right-click → "Open link in new window" on a `.md` link. Settings are written one value at a time so windows don't overwrite each other, the recent list is shared, and a theme change reaches every open window
- [ ] Print (later)

## Milestone 4: Windows 7/8 support
Hand-tested 2026-12-09 in a Hyper-V VM (Windows 7 Ultimate SP1 x64, 1024x768, UK keyboard), both the x64 and x86 `ReadMD.exe`. **Working:** starts with no errors, headings, inline styles, nested and task lists, quotes and note boxes, code, tables, Unicode (Cyrillic, Greek, CJK, Arabic), PNG/JPEG/GIF images (missing and remote show alt text), auto-reload, word select, select all and copy, in-page and relative `.md` links, Alt+Left back, zoom with the % label, contents sidebar, Find, Ctrl+N, File → Open, middle-click to a new window. Also passed: Open Recent, drag and drop, right-click menu, F5 reload, themes (Follow System stays light), mouse side buttons and wheel, 125% and 150% display scaling, refusal of non-Markdown links, web links open the default browser, and the same checks again with the Platform Update uninstalled. **Full test-by-test results, who ran them and the failures that were found and fixed are in [testing.md](testing.md).** **Still to test:** touch (needs a touch screen).
- [x] Test on Windows 7 SP1 (main features, x64 and x86): all pass, see above
- [x] Test on Windows 7 SP1 with and without the Platform Update (the 2015 image included it; tested with it, then uninstalled KB2670838 and tested again: both pass)
- [x] Fix: the window opened taller than a 1024x768 work area, hiding its bottom (and the zoom % label) under the taskbar; the initial size and position are now kept inside the work area (`fit_to_work_area`, re-checked in the Windows 7 VM 2026-12-09)
- [x] Fix: an empty window (Ctrl+N) showed an empty "CONTENTS" panel; the panel now appears only once a file is open (re-checked in the VM; the "stray blue marker" first reported was the window behind, not a bug)
- [x] Decide on a GDI fallback if Direct2D isn't available: **none** (2026-12-12). Windows 7 SP1 and later include Direct2D, which also draws without a graphics card; the app shows a message if it is missing
- Test on Windows 8.1: **skipped** (owner's decision, 2026-12-26: Windows 7, 10 and 11 testing is taken to cover it)
- [x] Test on Windows 11 24H2 in Windows Sandbox (2026-12-12, x64 and x86): two failures, below; run W11 in [testing.md](testing.md)
- [x] Test on Windows 10 22H2 in a Hyper-V VM (2026-12-12, x64 and x86): the two Windows 11 failures plus a title bar one, below; run W10 in [testing.md](testing.md)
- [x] Fix: UTF-16 files show as unreadable text (W11-F1): merged, and tested in the Windows 10 VM, x64 and x86 (run BIG2 in [testing.md](testing.md))
- [x] Fix: the x86 build crashes opening a 10 MB document, and large files use a lot of memory (W11-F2, O-1): merged; x86 opens 10 MB and 50 MB in the Windows 10 VM (run BIG2 in [testing.md](testing.md))
- [x] Fix: on Windows 10 the title bar is not repainted after a theme change until the window is refocused (W10-F3): fixed and re-tested in the Windows 10 VM, x64 and x86, focused and unfocused (run TB in [testing.md](testing.md))

## Milestone 5: quality
- [x] Big files: open Markdown up to 50 MB quickly. Tested in the Windows 10 VM, x64 and x86: 10 MB opens in 0.5 s, 50 MB in about 2.4 s, 3000 images open at once, all reader features still work (run BIG2 in [testing.md](testing.md)); measured on Windows 11 (run BIG). Marked done by the owner on 2026-12-26; the big-file layout has not been run on Windows 7 (BIG-18)
- [ ] Startup time under 100 ms
- [x] Fix: the contents panel highlighted the previous heading after jumping to the last one (BIG2-O1): fixed and tested in the Windows 10 VM, x64 and x86 (run TOC in [testing.md](testing.md))
- [ ] Never crashes on bad or huge files (core fuzzing + manual tests)
- [ ] Screen reader support (UI Automation)
- [ ] Multiple languages for the app's own text (menus, messages, dialogs): move every string into one table, pick the language from Windows, decide which languages to start with and how translations are contributed, and check right-to-left languages (Arabic, Hebrew) for both the UI and documents
- [ ] Memory and handle leak check

## Milestone 6: installer (our own, C++)
- [x] `ReadMD-Setup.exe` with a one-click install (2026-12-12, `windows/setup`): one 32-bit file holding the x64 and x86 apps, its own icon, silent `/S`. Build it with `windows\build-setup.ps1` (result: `build\setup\Release\ReadMD-Setup.exe`); GitHub Actions builds it too
- [ ] A more designed look for the setup window
- [x] Choose per-user or all-users install
- [x] Start Menu shortcut, optional desktop shortcut
- [x] Register `.md` / `.markdown` to open with ReadMD (the installer and File > "Make ReadMD the default for .md files..." share `windows/src/assoc.cpp`). On Windows 11 24H2 `.md` files took the ReadMD icon straight after install. If a user already chose another app, Windows 8+ makes them switch it themselves.
- [x] Icons (2026-12-12), drawn by `windows/res/make-icons.ps1`: `readmd.ico` (app), `mdfile.ico` (`.md` files opened by ReadMD), `setup.ico` (installer: Windows 95 style pixel computer and CD, our own drawing; used by `ReadMD-Setup.exe`)
- [x] Uninstaller + Add/Remove Programs entry
- [x] Upgrades over an installed copy (refused while ReadMD is open); not yet tried from an older version number
- [x] Silent install flags for IT admins: `/S`, `/allusers`, `/desktop`, `/noassoc`; `Uninstall.exe /uninstall /S`
- [ ] Portable build: `ReadMD-Portable.zip`

## Milestone 7: release
- [x] Automatic Windows builds on GitHub Actions (x64 + x86, dependency and Windows 7 checks, artifacts with SHA-256), needed before applying to SignPath Foundation (2026-12-08)
- [ ] Before applying to SignPath Foundation: make the repo public, turn on two-factor sign-in on GitHub (and later SignPath) for everyone who approves signing, publish a code signing policy with the required attribution (e.g. on readmd.org)
- [ ] Test the installer on Windows 7 and 10, and the administrator prompt for an everyone install from a normal account
- [ ] **Every shipped `.exe` is signed** (SignPath; no unsigned releases): add the SignPath signing step to the GitHub workflow
- [ ] GitHub Releases with checksums (2026-12-26: a `v1.2.3` tag makes the workflow create a draft pre-release with the installer and checksum, plus a build attestation once the repo is public)
- [ ] Microsoft Store: MSIX package, listing, screenshots, privacy policy URL (readmd.org). **Submitted for certification 2026-12-26**; publishing is held until the owner selects Publish now
- [ ] winget package
- [ ] `.msi` for IT admins (later)
- [ ] Decide on an update check (none, or a quiet opt-in check)

## Milestone 8: crash reports and feedback
Added 2026-12-12. Do it **before the first public release** (Milestone 7); it is numbered 8 only so the older milestones keep their numbers. The collector is built into `ReadMD.exe`, with no third-party service or library in the app. **Nothing is ever sent without the user's consent.**

Decided 2026-12-26: everything goes **by email** to hello@readmd.org, from the user's own email program. ReadMD makes no network connection and there is no server. Reports are kept in our inbox only as long as they help fix the problem, and deleted on request. Code: `windows/src/feedback.cpp`.

**Crash reports**
- [x] Catch crashes and write a short text report to `%LOCALAPPDATA%\ReadMD\Crashes` (the last 5): ReadMD version, x64 or x86, Windows version, DPI and theme, exception code and call stack as module+offset. No minidump: an email link cannot attach one
- [x] On the next start after a crash, show the report and offer **Open email**, **Copy** or **Don't send**
- [x] Never include document text, file names, folder paths or the user name: the report holds no memory contents (the smoke test checks for paths and the user name)
- [x] Help → Report a Problem…: email the last saved report or delete the saved ones, or describe a problem that didn't crash
- [ ] Keep the debug symbols (`.pdb`) of every released build: GitHub keeps them as a workflow artifact for 90 days only, so save them with each release
- [ ] Test with a forced crash on Windows 7, 10 and 11, x64 and x86 (GitHub Actions does it on Windows Server 2022, x64 and x86)

**Comments and suggestions**
- [x] Help → Send Feedback…: opens an email with the subject and version details filled in
- [x] No email program: **Copy** puts the address, subject and text on the clipboard

**Privacy**
- [x] Privacy policy on readmd.org says what a report holds, when it is sent and how to have it deleted

## Microsoft Store listing

Submitted 2026-12-26. Because the package declares `runFullTrust`, Partner Center set the privacy question to "Yes, my product uses personal information" and required the policy link; that answer was left in place. Age ratings: the lowest in every system (IARC 3+).

Screenshots are in `branding/store/` (1600x860, taken in the `Win10` VM from the plain x64 `.exe`, 2026-12-26).

- **Category:** Productivity. **Price:** free. **Markets:** all
- **Privacy policy:** https://readmd.org/privacy  **Website:** https://readmd.org  **Support:** hello@readmd.org
- **Age rating:** answer the questionnaire with "no" to all content, sharing, purchase and data-collection questions

**Short description**

> A small, fast reader for Markdown files. Open a .md file and read it, without ads, accounts or tracking.

**Description**

> ReadMD opens Markdown (.md) files and shows them as clean, formatted pages. It is small, starts quickly and does one job: reading.
>
> Headings, lists, task lists, tables, quotes, note boxes, code blocks, links and local images are all shown. A contents panel lets you jump between sections, and Find takes you to any word.
>
> Read in a light or dark theme, or let ReadMD follow Windows. Zoom from 50% to 300%. The page reloads by itself when the file changes, so it works well beside the editor you already use.
>
> ReadMD collects nothing. There is no account, no ads and no analytics, and your files are never uploaded. It works offline.
>
> ReadMD is a reader: it does not edit or print files.

**Product features** (one per box)

- Opens .md, .markdown, .mdown, .mkd and .mkdn files
- Tables, task lists, note boxes, code blocks and local images
- Contents panel and Find
- Light, dark and follow-Windows themes
- Zoom from 50% to 300%
- Reloads when the file changes
- Recent files, drag and drop, and several windows
- No ads, accounts or tracking

**Search terms** (as submitted): md file, md viewer, readme, read markdown, Markdown viewer offline, Markdown reader, Markdown file viewer

**Why the app needs `runFullTrust`** (submission options):

> ReadMD is a classic Win32 desktop app written in C++ and packaged as MSIX. It needs full trust to run as a desktop process and to open the files the user chooses, including from Explorer. It does not request administrator rights, install drivers or services, or use the network.
