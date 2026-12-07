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

Build settings (in `windows/CMakeLists.txt` and `core/CMakeLists.txt`): C++17, `/GR-` (no RTTI), `/EHs-c-` + `_HAS_EXCEPTIONS=0` (no exceptions), static C runtime (`/MT`), `_WIN32_WINNT=0x0601` (Windows 7 SP1). Only Direct2D 1.0 and DirectWrite 1.0 interfaces are used.

## Setup
- [x] Install Visual Studio 2022 Build Tools (the C++ part) and CMake (2026-12-07: MSVC 14.44, Windows SDK 10.0.26100, bundled CMake 3.31)
- [x] Confirm the compiler can build a Windows 7-compatible `.exe` with the C runtime linked in (static CRT, OS/subsystem version 6.00, imports only system DLLs, no post-Windows 7 kernel32 calls; still to run on the Windows 7 VM)
- [ ] Windows 7 SP1 virtual machine for testing (plus Windows 10 and 11)
- [x] `windows/` folder with a CMake build that uses `core/`

## Milestone 1: first pixels
Code written and building (2026-12-07), but not run yet: Smart App Control on the dev PC blocks the unsigned `ReadMD.exe`. Tick these after testing in Windows Sandbox, a VM, or a PC without Smart App Control.
- [ ] Empty window with a title bar and menu
- [ ] File → Open dialog, plus opening a file passed on the command line
- [ ] Read the file, parse it with the core, draw headings and paragraphs with DirectWrite
- [ ] Scrolling (mouse wheel, scrollbar, keyboard)

## Milestone 2: full Markdown rendering
- [ ] Bold, italic, strikethrough, inline code
- [ ] Links: click to open in the browser; relative `.md` links open in ReadMD
- [ ] Lists (nested, numbered, task lists with checkboxes)
- [ ] Blockquotes, horizontal rules
- [ ] Code blocks (monospace box)
- [ ] Tables
- [ ] Images (PNG, JPEG, GIF, SVG later) through WIC, local files only by default
- [ ] **Text selection and copy:** a big item, since we draw text ourselves

## Milestone 3: reader features
- [ ] Light, dark and follow-system themes
- [ ] Zoom (Ctrl + / Ctrl − / Ctrl+wheel), remembered between sessions
- [ ] Table of contents sidebar
- [ ] Find in document (Ctrl+F)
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
