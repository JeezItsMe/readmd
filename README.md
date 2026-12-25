# ReadMD

A free, open-source, super lightweight Markdown reader. One native app per platform, with no web engine, no frameworks and no runtime dependencies. Website: [readmd.org](https://readmd.org).

> **Private, work in progress.** Nothing is released yet.

## Status

Last updated: 2026-12-26

| Part | State | Checklist |
|---|---|---|
| Shared core (C++17 + md4c) | Parsing done: blocks, inline styles, tables, task lists, footnotes, note boxes. Layout still lives in the Windows app. | [docs/core.md](docs/core.md) |
| Windows (Win32 + Direct2D/DirectWrite, Windows 7–11) | Milestones 1–4 done, apart from printing: full Markdown rendering, links, images, tables, selection, Find, themes, zoom, table of contents, recent files, drag and drop, auto-reload, per-monitor DPI, multiple windows, files up to 50 MB and UTF-16. Tested on Windows 7 SP1, 10 and 11 (x64 and x86); all failures found are fixed. The big-file rework has not been run on Windows 7; touch and multi-monitor DPI are untested; Windows 8.1 is not tested separately. Installer built. Still to do: quality checks (startup time, crash testing, screen reader, languages, leaks), portable zip, release and signing, crash reports and feedback. Test report: [docs/testing.md](docs/testing.md). | [docs/windows.md](docs/windows.md) |
| Website | Live at readmd.org, written as released, with the code signing policy page; download links still to be added. | [docs/website.md](docs/website.md) |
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
