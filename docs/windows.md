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

Build settings (in `windows/CMakeLists.txt` and `core/CMakeLists.txt`): C++17, `/GR-` (no RTTI), `/EHs-c-` + `_HAS_EXCEPTIONS=0` (no exceptions), static C runtime (`/MT`), `_WIN32_WINNT=0x0601` (Windows 7 SP1). Only Direct2D 1.0 and DirectWrite 1.0 interfaces are used.

## Setup
- [x] Install Visual Studio 2022 Build Tools (the C++ part) and CMake (2026-12-07: MSVC 14.44, Windows SDK 10.0.26100, bundled CMake 3.31)
- [x] Confirm the compiler can build a Windows 7-compatible `.exe` with the C runtime linked in (static CRT, OS/subsystem version 6.00, imports only system DLLs, no post-Windows 7 kernel32 calls; still to run on the Windows 7 VM)
- [ ] Windows 7 SP1 virtual machine for testing (plus Windows 10 and 11)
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
- [ ] Light, dark and follow-system themes
- [ ] Zoom (Ctrl + / Ctrl − / Ctrl+wheel), remembered between sessions
- [ ] Table of contents sidebar
- [x] Find in document (Ctrl+F, F3, Shift+F3; standard Windows Find dialog). Still to hand-test
- [ ] Open recent files
- [ ] Drag and drop a file onto the window
- [ ] Auto-reload when the file changes on disk
- [ ] High-DPI and multi-monitor support
- [ ] Keyboard shortcuts for everything
- [ ] Decide: tabs, multiple windows, or one file at a time
- [ ] Print (later)

## Milestone 4: Windows 7/8 support
- [ ] Test on Windows 7 SP1 with and without the Platform Update
- [ ] Decide on a GDI fallback if Direct2D isn't available
- [ ] Test on Windows 8.1

## Milestone 5: quality
- [ ] Startup time under 100 ms
- [ ] Never crashes on bad or huge files (core fuzzing + manual tests)
- [ ] Screen reader support (UI Automation)
- [ ] Memory and handle leak check

## Milestone 6: installer (our own, C++)
- [ ] Custom-designed `ReadMD-Setup.exe` with a one-click install
- [ ] Choose per-user or all-users install
- [ ] Start Menu shortcut, optional desktop shortcut
- [ ] Register `.md` / `.markdown` to open with ReadMD
- [ ] Uninstaller + Add/Remove Programs entry
- [ ] Upgrades over an older version cleanly
- [ ] Silent install flags (`/S`) for IT admins
- [ ] Portable build: `ReadMD-Portable.zip`

## Milestone 7: release
- [ ] **Every shipped `.exe` is signed** (SignPath; no unsigned releases)
- [ ] GitHub Releases with checksums
- [ ] Microsoft Store: MSIX package, listing, screenshots, privacy policy URL (readmd.org)
- [ ] winget package
- [ ] `.msi` for IT admins (later)
- [ ] Decide on an update check (none, or a quiet opt-in check)
