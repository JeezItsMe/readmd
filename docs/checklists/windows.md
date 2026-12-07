# Windows app checklist

C++17 + Win32 + Direct2D/DirectWrite. Windows 7 SP1 → 11. A single `ReadMD.exe` with no dependencies.

## Setup
- [ ] Install Visual Studio 2022 Build Tools (the C++ part) and CMake
- [ ] Confirm the compiler can build a Windows 7-compatible `.exe` with the C runtime linked in
- [ ] Windows 7 SP1 virtual machine for testing (plus Windows 10 and 11)
- [ ] `windows/` folder with a CMake build that uses `core/`

## Milestone 1: first pixels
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
