# ReadMD

A free, open-source, super lightweight Markdown reader. One native app per platform, with no web engine, no frameworks and no runtime dependencies. Website: [readmd.org](https://readmd.org).

> **Private, work in progress.** Nothing is released yet.

## Status

Last updated: 2026-12-26

| Part | State | Checklist |
|---|---|---|
| Shared core (C++17 + md4c) | Parsing done: blocks, inline styles, tables, task lists, footnotes, note boxes. Layout still lives in the Windows app. | [docs/core.md](docs/core.md) |
| Windows (Win32 + Direct2D/DirectWrite, Windows 7–11) | Milestones 1–2 done: full Markdown rendering, links, images, tables, selection, copy, right-click menu, Find. Milestone 3 done and tested in Windows Sandbox (touch and multi-monitor DPI still untested): themes, zoom, table of contents, recent files, drag and drop, auto-reload, per-monitor DPI, shortcuts with Back/Forward, touch, multiple windows (no tabs). Hand-tested on Windows 7 SP1 (x64 and x86, in a VM, 2026-12-09, with and without the Platform Update, at 100%, 125% and 150% scaling): everything passes after two small fixes. Tested on Windows 11 24H2 (Sandbox, 2026-12-12): two open failures (UTF-16 files are unreadable; x86 crashes on a 10 MB file). Tested on Windows 10 22H2 (VM, 2026-12-12): the same two failures, and the title bar is not repainted after a theme change. A rework for big files (up to 50 MB) and fixes for these three failures are on a branch, not yet merged or fully tested. Windows 8.1 and touch still untested. Test report: [docs/testing.md](docs/testing.md). Builds automatically on GitHub (x64 and x86), ready for SignPath later. Planned before the first release: built-in crash reports (sent only with consent) and a feedback option (Milestone 8). | [docs/windows.md](docs/windows.md) |
| Website | Full site built (home, download, guide, release notes, support, privacy, license), written as released; download links still to be added. Not yet hosted. | [docs/website.md](docs/website.md) |
| Android | Reader works: home with recent files, styled text, top bar, contents, find, selection, settings, light and dark. Colours and sizes come from the core. Tables, images and sideways scrolling for wide tables and code. Tested on an emulator only. | [docs/android.md](docs/android.md) |
| macOS, iOS, Linux | Not started. | — |

Decisions and project-wide to-dos: [docs/PROJECT.md](docs/PROJECT.md).

## Build (Windows)

Needs Visual Studio 2022 Build Tools ("Desktop development with C++") and CMake 3.20+. From the repo root:

```powershell
cmake -S windows -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release
```

The result is `build/windows/Release/ReadMD.exe`: one file, no DLLs or redistributable. More details, including how to test unsigned builds in Windows Sandbox, are in [docs/windows.md](docs/windows.md).

## Repo layout

| Folder | What |
|---|---|
| `core/` | Shared C++ core; md4c copy in `core/third_party/md4c` |
| `windows/` | Windows app |
| `android/` | Android app |
| `website/` | readmd.org (static files) |
| `branding/` | Icon and logo masters |
| `docs/` | Decisions and per-platform checklists |

## License

GPL-3.0 ([LICENSE](LICENSE)) with an App Store exception ([LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md)). md4c is MIT. The Red Hat fonts are under the SIL Open Font License (core/fonts/OFL.txt). The ReadMD name and domain aren't covered by the license.
