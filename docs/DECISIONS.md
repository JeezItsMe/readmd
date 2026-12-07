# ReadMD — Project Decisions

ReadMD is a free, open-source, super lightweight Markdown reader for desktop and mobile.
Website: https://readmd.org

This file records decisions that are settled. Change one only on purpose, and record the new decision with its date.

---

## 1. Name and domain — 2026-12-07
- **Name:** ReadMD, styled exactly like that.
- **Domain:** readmd.org.
- Other apps with similar names exist (the commercial "Read.md" app, and iPriyadarshi/ReadMD on Android). We keep the name anyway and aim to be better.

## 2. One native app per platform — 2026-12-07
- Each platform gets its own native app. No cross-platform frameworks (Tauri, Electron, Flutter and so on).
- **No webview.** ReadMD draws Markdown itself with each OS's native drawing APIs.
- **Zero runtime dependencies,** like Notepad. Nothing to install besides ReadMD itself.
- **Why:** robustness and independence. The apps must keep working and stay buildable even if third-party projects disappear.

## 3. Language and parser — 2026-12-07
| Part | Language |
|---|---|
| Shared core (parsing, layout, search, TOC) | C++17 |
| Windows app | C++17 + Win32 API |
| Linux app | C++17 + GTK 4 (C API) |
| macOS / iOS apps | Swift, calling the core through a plain C interface |
| Android app | Kotlin, calling the core through JNI / a C interface |

- **C++ rules (a disciplined subset):** no exceptions, no RTTI. Use the standard library for strings and containers. Clean up resources automatically with RAII. Keep code readable.
- **Markdown parser: [md4c](https://github.com/mity/md4c)** (MIT). We keep our own copy in the repo (`core/third_party/md4c`). It supports CommonMark plus GitHub tables, task lists and strikethrough.
- **Quality gates:** pass the official CommonMark and GFM spec test suites, and fuzz the parser.
- **Ruled out:** Pascal (existing parsers are deprecated or incomplete), C# and F# (need .NET), Rust and Go (need Windows 10+), Tauri and Electron (frameworks and web engines).

## 4. Windows — 2026-12-07
- **Supports Windows 7 SP1, 8, 8.1, 10 and 11.**
- **Drawing:** Direct2D + DirectWrite. Windows 7 needs the Platform Update. GDI is a possible fallback.
- **Output:** a single `ReadMD.exe` with the C runtime linked into it, so there's nothing else to install.
- **Distribution:**
  - `ReadMD-Setup.exe`: our own custom-designed installer, written in C++.
  - `ReadMD-Portable.zip`: no install needed.
  - Microsoft Store (Windows 10/11).
  - Later: `.msi` for IT admins, and winget.
- **Code signing:** SignPath Foundation (free for open-source projects).
- **Rule: every file we ship is signed. No unsigned releases.** That covers `ReadMD.exe`, `ReadMD-Setup.exe` and the portable exe. Unsigned apps are blocked outright by Windows 11 Smart App Control. We saw this with Tinta's unsigned portable exe on 2026-12-07. Until SignPath approves the project, the Store build (signed by Microsoft) is the safe way to distribute.

## 5. License — 2026-12-07
- **GPL-3.0** (`LICENSE`, the official text from gnu.org) **plus an App Store exception** (`LICENSE-EXCEPTION.md`). The exception is an additional permission under GPL v3 section 7. It allows distribution through the Apple App Store, Microsoft Store and Google Play despite their terms.
- **Why GPL:** ReadMD and every modified version of it must stay open source. Nobody can make a closed-source copy.
- **Why the exception:** without it, any contributor could object to the App Store's terms and get the iOS/Mac app removed, as happened to VLC and GNU Go in 2010–2011.
- **Contributions** come in under GPL-3.0 plus the exception. We may add a contributor agreement (CLA) later.
- md4c's MIT license is compatible with GPL-3.0.
- The license doesn't cover the ReadMD name or readmd.org. Those stay with the project owner.

## 6. Reference
- **[Tinta](https://github.com/oipoistar/tinta)** (MIT) uses the same Windows stack (C++17 + md4c + Direct2D) and is a useful reference.
- How ReadMD differs: Windows 7/8 support, a matching native app on every platform, and staying a pure, small reader.
