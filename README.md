# ReadMD

<a href="https://apps.microsoft.com/detail/9NP455H9L23R"><img src="https://get.microsoft.com/images/en-us%20dark.svg" width="200" alt="Get ReadMD from the Microsoft Store"></a>

Windows 10 (version 1809 or later) and 11. Ubuntu 24.04: [download the `.deb`](https://readmd.org/get/linux). Other downloads are on the way. [readmd.org](https://readmd.org) · hello@readmd.org

**A free, open-source Markdown reader that opens a `.md` file and lets you read it.** A small native app for each platform, with no web engine inside, no frameworks and nothing extra to install. Website: [readmd.org](https://readmd.org)

`.md` files are everywhere now: notes, project documents, AI output. Most tools that open them are editors or run a whole browser engine to draw them. ReadMD only reads, and tries to do that well.

![ReadMD showing a document with its table of contents](branding/store/1-reading.png)

| Dark theme | Code and lists | Find |
|---|---|---|
| ![Dark theme](branding/store/2-dark.png) | ![Code blocks and lists](branding/store/3-code-and-lists.png) | ![Find in the document](branding/store/4-find.png) |

## What it does (Windows)

- Headings, lists, task lists, tables, code blocks, quotes, footnotes, note boxes, images and links
- Table of contents, find, text selection, recent files, drag and drop
- Light and dark themes, zoom, several windows, sharp text on high-DPI screens
- Reloads a file when it changes on disk; opens files up to 50 MB, in UTF-8 or UTF-16
- Runs on Windows 7 SP1 to 11, 64-bit and 32-bit; the installer is under 2 MB
- No account, no ads, no tracking. Your files stay on your device, and images are never loaded from the web ([privacy](https://readmd.org/privacy))

Version 1.1.0 adds printing with page setup and page numbers, code colouring, front matter, highlight, subscript and superscript, common HTML tags, emoji names, folded sections, text and log files shown as typed, and a one-time offer to open `.md` files with ReadMD.

## Where things stand

ReadMD 1.1.0 is the current Windows version in the Microsoft Store (2026-12-30). Version 1.0.1 added feedback and crash reports that you choose to send, and smoother scrolling. ReadMD 1.1.1 is the first Linux version, a `.deb` for Ubuntu 24.04 on [GitHub](https://github.com/JeezItsMe/readmd/releases/tag/linux-v1.1.1) (2026-12-30); it is not code-signed, so compare its SHA-256 checksum. Direct Windows downloads, including Windows 7, will follow. The Microsoft Store version is [signed by Microsoft](https://readmd.org/code-signing).

Last updated: 2026-12-31

| Part | State | Checklist |
|---|---|---|
| Shared core (C++17 + [md4c](https://github.com/mity/md4c)) | Parsing done. Layout still lives in the Windows app. CommonMark and GFM spec suites and continuous fuzzing are still to do. | [Core](https://jeezitsme.github.io/readmd/authors-checklist.html#CORE) |
| Windows (Win32 + Direct2D/DirectWrite) | Version 1.1.0 is in the Microsoft Store. Still to do: a portable zip, more quality checks and a signed direct download. | [Windows](https://jeezitsme.github.io/readmd/authors-checklist.html#WIN) |
| Android (Kotlin, Android's own views) | Has the same features as Windows 1.1.0. Tested on an emulator only, not released. | [Android](https://jeezitsme.github.io/readmd/authors-checklist.html#AND) |
| Website | Live at readmd.org, with a link to the Microsoft Store. | [Website](https://jeezitsme.github.io/readmd/authors-checklist.html#WEB) |
| Linux (C++17 + GTK 4) | Version 1.1.1 is released for Ubuntu 24.04 (64-bit Intel or AMD). Tried on a desktop in a virtual machine; no real printer yet. | [Linux](https://jeezitsme.github.io/readmd/authors-checklist.html#OTH) |
| macOS (Swift, AppKit) | Matches the Windows 1.1.0 features, plus Quick Look. App Store preparation started. Built and tested on GitHub. Not yet tried on a real Mac; not released. | [Mac](https://jeezitsme.github.io/readmd/authors-checklist.html#OTH) |
| iOS | Not started. | |

## How it is tested

- Every change to the core runs its tests with AddressSanitizer and UndefinedBehaviorSanitizer.
- Every change to the Windows app is built for x64 and x86 on GitHub Actions, checked for unwanted DLL dependencies and Windows 7 compatibility, smoke tested, and installed and uninstalled.
- The Windows app has been tried on Windows 7 SP1, 10 and 11. Each run, including what failed and what was not run, is recorded in the [test report](https://jeezitsme.github.io/readmd/testing.html), with who performed it and whether a person has verified it.

Windows 8.1, touch screens and mixed-DPI monitors have not been tested separately.

## How it is made

ReadMD is made by one person, [Emrul Kayes Raceme](https://emrulkayes.com) (Rays Studio), working with Claude, an AI model, which does much of the coding and testing under their direction. The history, the decisions and the test records are all here so you can judge the work yourself. More on the [author page](https://readmd.org/author).

## Build

**Windows.** Needs Visual Studio 2022 Build Tools ("Desktop development with C++") and CMake 3.20+. From the repo root:

```powershell
cmake -S windows -B build/windows -G "Visual Studio 17 2022" -A x64
cmake --build build/windows --config Release
```

The result is `build/windows/Release/ReadMD.exe`: one file, no DLLs or redistributable. See [CONTRIBUTING.md](CONTRIBUTING.md#windows-build-notes) for the installer and for testing unsigned builds.

**Android.** Needs the Android SDK, NDK and CMake versions listed in `android/app/build.gradle.kts`. In the `android/` folder:

```powershell
./gradlew assembleDebug
```

**Mac.** On a Mac with Xcode's command line tools and CMake: `bash macos/build.sh`. GitHub builds it on every change.

**Linux.** With Docker, from the repo root (builds, tests and smoke tests on Ubuntu 24.04):

```powershell
docker build -t readmd-linux linux
```

```powershell
docker run --rm -v "${PWD}:/src:ro" readmd-linux bash /src/linux/test.sh
```

## Versions and releases

One number per release (`X.Y.Z`; the Microsoft Store shows `X.Y.Z.0`). Each release has a tag (`vX.Y.Z` for Windows, `android-vX.Y.Z` for Android) on the exact commit that shipped, and tags never move. Pushing a `vX.Y.Z` tag makes GitHub build the installer, the Store package, checksums and debug symbols into a draft release; stores get those files. History is never squashed. The full rules are in [CLAUDE.md](CLAUDE.md), and the release table is in the [Author's checklist](https://jeezitsme.github.io/readmd/authors-checklist.html#SIG).
## Repo layout

| Folder | What |
|---|---|
| `core/` | Shared C++ core; md4c copy in `core/third_party/md4c` |
| `windows/` | Windows app, installer and Store package |
| `android/` | Android app |
| `macos/` | Mac app and Quick Look extension |
| `linux/` | Linux app |
| `website/` | readmd.org (static files) |
| `branding/` | Icon, logo and Store screenshots |
| `docs/` | The [Author's checklist](https://jeezitsme.github.io/readmd/authors-checklist.html) (decisions and to-dos) and the test report |

## Contributing and security

Bug reports and ideas are welcome in Issues. See [CONTRIBUTING.md](CONTRIBUTING.md). Report security problems privately, as described in [SECURITY.md](SECURITY.md).

## License

GPL-3.0 ([LICENSE](LICENSE)) with an App Store exception ([LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md)). md4c is MIT. The Red Hat fonts are under the SIL Open Font License ([core/fonts/OFL.txt](core/fonts/OFL.txt)). The ReadMD name and domain aren't covered by the license.
