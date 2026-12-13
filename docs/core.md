# Shared core checklist (C++17 + md4c)

Used by every app. Windows and Linux link it directly. Swift and Kotlin call it through a plain C interface.

## C++ rules

- C++17, no compiler extensions (`CXX_EXTENSIONS OFF`).
- No exceptions (`/EHs-c-`, `_HAS_EXCEPTIONS=0`; `-fno-exceptions`). Errors are return values (`bool`, error codes).
- No RTTI (`/GR-`; `-fno-rtti`): no `dynamic_cast`, no `typeid`.
- RAII for every resource (files, handles, COM objects, memory). No bare `new`/`delete`.
- Standard library containers (`std::vector`, `std::string`). Text is UTF-8 inside the core.
- These flags are `PUBLIC` on the `readmd_core` CMake target, so every app that links the core gets them.
- Third-party code lives in `core/third_party/`, unmodified, with a `VERSION.txt` note per library.

## Setup
- [x] `core/` folder with a CMake build
- [x] Copy md4c into `core/third_party/md4c` (pin the version and record it in a `VERSION.txt` note): v0.6.0
- [x] C++ rules written down: C++17, no exceptions, no RTTI, RAII, standard library containers (see "C++ rules" above)
- [x] Design system in `include/readmd/theme.h`: colours, text sizes and spacing for every app (Android uses it)
- [ ] Windows reads its colours and sizes from `theme.h` instead of its own copy
- [x] Same fonts on every platform: Red Hat Text and Red Hat Mono in `core/fonts/` (SIL Open Font License); Bangla, Arabic and other scripts use the system fonts
- [ ] Windows draws the document text with the fonts in `core/fonts/` (menus and dialogs stay native)

## Parsing
- [x] Wrap md4c: Markdown text → our own document tree (blocks + inline spans)
- [x] GitHub extensions: tables, task lists, strikethrough, autolinks (plus footnotes and `[!NOTE]` admonitions)
- [ ] UTF-8 input; detect and handle a UTF-8 BOM, UTF-16 files and invalid bytes
- [ ] Plain-text files (`.txt`, `.log`, `.ini`, `.csv` and similar): show them as plain text instead of parsing them as Markdown (today `.txt` is parsed as Markdown). Decide which extensions, and whether to wrap long lines
- [ ] Raw HTML in Markdown: decide what to do (show as text, or support a safe subset)
- [ ] Front matter (`---` YAML at the top): hide it or show it as a box

## Layout (platform-neutral)
- [ ] Layout engine: document tree + width → list of draw commands (text runs, boxes, lines, images)
- [ ] Text measuring comes from the platform through a callback (DirectWrite, Pango, CoreText, Android)
- [ ] Line wrapping, spacing, list indentation, blockquote bars, code block boxes
- [ ] Tables: column widths and wrapping inside cells
- [ ] Headings → table of contents data
- [ ] Find-in-document: match positions and highlight boxes

## Plain C interface
- [ ] `readmd_core.h`: open/parse, layout, get draw commands, get TOC, search, free
- [ ] Clear memory rules: the core allocates and the core frees

## Quality
- [ ] CommonMark spec test suite passes
- [ ] GFM spec test suite (tables, task lists, strikethrough, autolinks) passes
- [ ] Fuzzing (libFuzzer or AFL) on parse + layout, with no crashes on random input
- [ ] Huge files (10 MB+) and deep nesting stay fast and don't overflow the stack
- [ ] Tests run on every push (CI)

## Later
- [ ] Code syntax highlighting (our own small tokenizer per language)
- [ ] Math (LaTeX) rendering
- [ ] Mermaid diagrams
