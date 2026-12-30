# ReadMD test report (user acceptance testing)

The record of what was tested, on what, by whom and with what result. Failures are kept in the table, with the fix, so the history stays honest. Each new test run is added as a new section at the bottom. The to-do list is the [Author's checklist](authors-checklist.html).

**Result words:** **PASSED**, **FAILED** (a real problem, listed under "Failures found and fixed"), **NOT RUN** (with the reason).
**Performed by** means who ran the test. **Verified by** means who has checked the result themselves. The owner fills it in, or asks for it to be filled in, after looking at the run.

## Run W7-2026-12-09: Windows 7 (x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-09 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the virtual machine through Hyper-V keyboard, mouse and screenshot control, with the project owner watching and giving instructions |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Machine** | Hyper-V virtual machine on a Windows 11 PC. No GPU, no network, 1024×768, UK keyboard layout |
| **Windows** | Windows 7 Ultimate with Service Pack 1, build 6.1.7601, 64-bit. Installed from a July 2015 image; used only inside this offline VM |
| **Platform Update** | KB2670838 was installed (it came with the image), so the main run was done with it. Test W7-36 repeated the start-up and drawing checks after uninstalling it |
| **Builds tested** | x64 and x86 `ReadMD.exe`. First pass: the code of commit `7abaa72` (main). Re-tests after the two fixes: the code of commit `8867eb6` |
| **Test files** | `ReadMD-tests`: `test-all.md` (every feature), `long.md` (40 sections), `second.md`, `other.md`, `pic.png`, `pic.jpg`, `pic.gif`, plus the real `README.md` and `windows.md` |
| **Evidence** | Screenshots of the VM screen were taken for each step during the run. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W7-01 | x64 `ReadMD.exe` starts with no error | **PASSED** | |
| W7-02 | x86 `ReadMD.exe` starts with no error | **PASSED** | |
| W7-03 | Headings, bold, italic, strikethrough, inline code | **PASSED** | |
| W7-04 | Nested lists, numbered lists, task checkboxes | **PASSED** | |
| W7-05 | Quotes, nested quotes, Note and Warning boxes | **PASSED** | |
| W7-06 | Code blocks (monospace, long line) | **PASSED** | |
| W7-07 | Tables (alignment, column widths) | **PASSED** | |
| W7-08 | Unicode: accents, Cyrillic, Greek, Japanese, Korean, Arabic | **PASSED** | |
| W7-09 | Local images: PNG, JPEG, GIF are drawn | **PASSED** | Not a defect: at first the images showed as alt text because the test page put a text label in the same paragraph; ReadMD draws images only when they are alone in their paragraph. The test page was corrected |
| W7-10 | Missing and remote images show their alt text | **PASSED** | |
| W7-11 | File → Open dialog (Ctrl+O) opens a file | **PASSED** | |
| W7-12 | File → Open Recent lists and opens recent files | **PASSED** | |
| W7-13 | Drag a file from Explorer onto the window | **PASSED** | |
| W7-14 | Auto-reload when the file changes on disk (scroll position kept) | **PASSED** | |
| W7-15 | F5 reload | **PASSED** | |
| W7-16 | In-page `#anchor` link scrolls | **PASSED** | |
| W7-17 | Relative link to another `.md` file opens in ReadMD | **PASSED** | |
| W7-18 | Alt+Left goes back | **PASSED** | |
| W7-19 | Mouse side buttons: Back and Forward | **PASSED** | |
| W7-20 | Middle-click on a link opens a new window | **PASSED** | |
| W7-21 | Ctrl+N opens a new window | **PASSED** | |
| W7-22 | Ctrl+Down jumps to the next heading | **PASSED** | |
| W7-23 | Mouse-wheel scrolling | **PASSED** | |
| W7-24 | Double-click selects a word | **PASSED** | |
| W7-25 | Select all, copy, paste into Notepad (including non-Latin text) | **PASSED** | |
| W7-26 | Right-click menu (Copy, Select All, Find, Find Next, Reload) | **PASSED** | Opened and "Select All" used; the other entries were not each clicked |
| W7-27 | Zoom (Ctrl +) and the % label | **PASSED** | Label was half hidden at first, see W7-31 |
| W7-28 | Contents sidebar: show/hide, click to jump, current section highlighted | **PASSED** | |
| W7-29 | Find (Ctrl+F): dialog, finds and highlights a word | **PASSED** | |
| W7-30 | Themes: Follow System stays light on Windows 7; Dark and Light switch all open windows | **PASSED** | |
| W7-31 | The window fits inside the screen's work area (1024×768) | **FAILED** on `7abaa72`, **PASSED** on `8867eb6` | See "Failures found and fixed" |
| W7-32 | An empty window (Ctrl+N) looks right | **FAILED** on `7abaa72`, **PASSED** on `8867eb6` | See "Failures found and fixed" |
| W7-33 | Display scaling 125%: text sharp, layout not clipped | **PASSED** | Build `8867eb6`, after logging off and on |
| W7-34 | Display scaling 150%: text sharp, layout not clipped | **PASSED** | Build `8867eb6`, after logging off and on |
| W7-35 | Everything above, **with** the Platform Update | **PASSED** | W7-01 to W7-34, W7-37 and W7-38 were run with KB2670838 installed |
| W7-36 | Start-up and drawing **without** the Platform Update (x64 and x86) | **PASSED** | Build `8867eb6`. KB2670838 was uninstalled with `wusa`, the VM restarted, and the uninstall was confirmed. Both builds start, draw the full test page, show images and Unicode, and keep working with the contents panel |
| W7-37 | A link to a non-Markdown file is refused with a message | **PASSED** | Message: "ReadMD only follows links to Markdown files" |
| W7-38 | A web link opens in the default browser | **PASSED** | Opened Internet Explorer 8 on `https://readmd.org/`; the page could not load because the VM is offline, as expected |
| W7-39 | Touch screen: one-finger pan, pinch zoom, tap, press-and-hold | **NOT RUN** | Needs touch hardware; a virtual machine has none |
| W7-40 | Windows 8.1 | **NOT RUN** | No Windows 8.1 image available yet |

### Failures found and fixed

| ID | What went wrong | Found | Fix | Re-test |
|---|---|---|---|---|
| W7-31 | The window opened taller than a 1024×768 screen's usable area, so its bottom edge and the zoom % label were hidden under the taskbar until the window was maximized | 2026-12-09, Windows 7 VM, build `7abaa72` | The first window is kept inside the work area (`fit_to_work_area` in `windows/src/main.cpp`), commit `8867eb6` | **PASSED** 2026-12-09: the label shows above the taskbar without maximizing |
| W7-32 | An empty window (Ctrl+N, no file open) showed an empty "CONTENTS" panel | 2026-12-09, Windows 7 VM, build `7abaa72` | The contents panel appears only once a file is open, commit `8867eb6` | **PASSED** 2026-12-09: no panel when empty, and it comes back when a file is opened |

### Limits of this run

- The tests were run by an AI assistant, not by a person at the keyboard. They are repeatable, but a human check (the "Verified by" line) is still open.
- Windows 7 was run only in an offline virtual machine. A run on a real Windows 7 PC would be stronger evidence.
- The virtual machine has no real graphics card (Direct2D draws in software), no touch screen, and one monitor. Multi-monitor scaling is not covered.
- The Windows 11 tests of Milestones 1 to 3 (Windows Sandbox) are recorded as ticks in `windows.md` (now part of the [Author's checklist](authors-checklist.html#WIN)) and are not repeated here.

### Documentation check of run W7 (2026-12-12)

Run W7 is fully recorded above: 40 entries (W7-01 to W7-40), of which 2 failed, were fixed and passed on re-test, and 2 were not run (touch, Windows 8.1). It matches the Milestone 4 notes in `windows.md` (now part of the [Author's checklist](authors-checklist.html#WIN)). Nothing was added to or changed in its results.

Checks that run W11 below added and run W7 does **not** record, so they are still open on Windows 7: triple-click and Shift+click selection, F3 to the next match, the link right-click menu, Ctrl+click, dropping several files, `#anchor` on the command line, clearing the recent list, the F1 and About boxes, settings remembered after restart, a narrow window, non-ASCII file names, empty, random-byte, deeply nested, UTF-16 and very large files.

## Run W11-2026-12-12: Windows 11 (x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-12 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with a PowerShell script inside Windows Sandbox (simulated keyboard and mouse, window messages, screenshots) |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Machine** | Windows Sandbox on a Windows 11 Pro PC (build 26300, Intel UHD 620, one screen, Smart App Control on, which is why the tests run in the Sandbox). No network |
| **Windows** | Sandbox build 26100.10248, 24H2 (its registry calls itself "Windows 10 Enterprise"; build 26100 is Windows 11). 1518×814, 125% scaling |
| **Builds tested** | Commit `96bedbf`, built locally, unsigned. x64 SHA-256 `D80E622C58C2B04496FBB1C0E9CFE846392F91EBCEB34FAE1AC6B37A9F08F777`; x86 SHA-256 `D77A01E44C85F792451DCB6FB14A9FB42C532790CC0A98049627841944CDF488` |
| **Test files** | The `ReadMD-tests` files of run W7, plus generated files: empty, 1 MB of random bytes, deeply nested markup, UTF-16, 100 KB to 10 MB documents, a non-ASCII folder and file name |
| **Evidence** | Screenshots taken during the run. They are not stored in the repository |

### Results

IDs 01 to 39 match the same IDs in run W7. "All on x64" unless the row says otherwise.

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W11-01 | x64 `ReadMD.exe` starts with no error | **PASSED** | |
| W11-02 | x86 `ReadMD.exe` starts with no error | **PASSED** | Confirmed running as a 32-bit process |
| W11-03 | Headings, bold, italic, strikethrough, inline code | **PASSED** | |
| W11-04 | Nested lists, numbered lists, task checkboxes | **PASSED** | |
| W11-05 | Quotes, nested quotes, Note and Warning boxes | **PASSED** | |
| W11-06 | Code blocks (monospace, long line) | **PASSED** | |
| W11-07 | Tables (alignment, column widths) | **PASSED** | |
| W11-08 | Unicode: accents, Cyrillic, Greek, Japanese, Korean, Arabic | **PASSED** | |
| W11-09 | Local images: PNG, JPEG, GIF | **PASSED** | |
| W11-10 | Missing and remote images show alt text | **PASSED** | |
| W11-11 | Ctrl+O dialog opens a file | **PASSED** | |
| W11-12 | Open Recent opens a recent file | **PASSED** | Menu command sent to the window; the submenu was not clicked through |
| W11-13 | Drag and drop a file | **PASSED** | Simulated drop message, not a real drag from Explorer |
| W11-14 | Auto-reload when the file changes (scroll position kept) | **PASSED** | |
| W11-15 | F5 reload | **NOT RUN** | F5 was pressed, but auto-reload had already loaded the change, so it proved nothing |
| W11-16 | `#anchor` link scrolls | **PASSED** | |
| W11-17 | Relative `.md` link opens in ReadMD | **PASSED** | x64 and x86 |
| W11-18 | Back (Alt+Left, Backspace) and Forward (Alt+Right) | **PASSED** | Alt+Left on x64 and x86 |
| W11-19 | Mouse side buttons: Back and Forward | **PASSED** | |
| W11-20 | Middle-click a link opens a new window | **PASSED** | |
| W11-21 | Ctrl+N opens a new window | **PASSED** | |
| W11-22 | Ctrl+Down jumps to the next heading | **PASSED** | Ctrl+Up not tried |
| W11-23 | Mouse-wheel scrolling | **PASSED** | |
| W11-24 | Double-click selects a word | **PASSED** | |
| W11-25 | Select all and copy (including non-Latin text) | **PASSED** | Clipboard contents checked; not pasted into Notepad |
| W11-26 | Right-click menu | **PASSED** | Menu and link menu shown; only the link entries were chosen from it |
| W11-27 | Zoom (Ctrl +, Ctrl+wheel, Ctrl+0) and the % label | **PASSED** | |
| W11-28 | Contents sidebar: show/hide, click to jump, current section highlighted | **PASSED** | |
| W11-29 | Find (Ctrl+F) finds and highlights a word | **PASSED** | |
| W11-30 | Themes: Follow System switches live to dark and back; Dark and Light switch all windows | **PASSED** | System theme changed through the registry, not the Settings app |
| W11-31 | The window fits inside the work area | **PASSED** | |
| W11-32 | An empty window looks right | **PASSED** | |
| W11-33 | Display scaling 125% | **PASSED** | |
| W11-34 | Display scaling 100% and 150% | **NOT RUN** | The Sandbox follows the PC's scaling |
| W11-37 | A link to a non-Markdown file is refused with a message | **PASSED** | |
| W11-38 | A web link opens the default browser | **PASSED** | Edge opened `readmd.org`; offline |
| W11-39 | Touch screen gestures | **NOT RUN** | No touch hardware |
| W11-40 | Per-monitor DPI on two screens | **NOT RUN** | One screen only |
| W11-41 | Triple-click selects a paragraph; Shift+click extends a selection | **PASSED** | |
| W11-42 | F3 goes to the next match | **PASSED** | |
| W11-43 | Shift+F3 goes to the previous match | **NOT RUN** | Only tried on a word that occurs once, which proves nothing |
| W11-44 | Ctrl+click and "Open link in new window" | **PASSED** | |
| W11-45 | "Copy link address" | **PASSED** | Copies the address as written in the file (`second.md`) |
| W11-46 | Dropping two files opens the second in its own window | **PASSED** | Simulated drop message |
| W11-47 | `ReadMD.exe file.md #anchor` opens at the heading | **PASSED** | |
| W11-48 | Missing file shows a message; a missing recent file leaves the list | **PASSED** | |
| W11-49 | Clear the recent list | **PASSED** | |
| W11-50 | Zoom and theme remembered after restart | **PASSED** | |
| W11-51 | F1 shortcut list and About box | **PASSED** | See observation O-4 |
| W11-52 | A narrow window hides the contents sidebar | **PASSED** | |
| W11-53 | File → Exit closes the window | **PASSED** | |
| W11-54 | Non-ASCII folder and file name | **PASSED** | |
| W11-55 | Empty file | **PASSED** | |
| W11-56 | 1 MB of random bytes named `.md` | **PASSED** | x64 and x86 stay up; about 11 s to open |
| W11-57 | 5000-deep quote, bracket and emphasis markup | **PASSED** | |
| W11-58 | UTF-16 file (what Windows PowerShell 5.1 `>` writes) | **FAILED** | See W11-F1 |
| W11-59 | 10 MB document, x64 | **PASSED** | Opens, but slowly and with 1.4 GB of memory, see O-1 |
| W11-60 | 10 MB document, x86 | **FAILED** | Crashes, see W11-F2 |
| W11-61 | Both builds need only Windows system DLLs and are marked for Windows 7 (subsystem 6.00) | **PASSED** | |

### Failures found (status in the Fix and Re-test columns)

| ID | What went wrong | Found | Likely cause (not confirmed) | Fix | Re-test |
|---|---|---|---|---|---|
| W11-F1 (test W11-58) | A UTF-16 little-endian file with a byte-order mark shows as unreadable characters with gaps between letters | 2026-12-12, x64 | The core skips only the UTF-8 byte-order mark (`core/src/document.cpp`); nothing converts UTF-16 | Fixed on `claude/windows-big-files`, not yet committed | PASSED on Windows 11, BIG-10 (not re-run on Windows 10) |
| W11-F2 (test W11-60) | The x86 build closes by itself while opening a 10 MB document. Exception `0xC0000409` in `ReadMD.exe`, reproduced twice | 2026-12-12, x86 | Runs out of 32-bit address space (x64 needs 1.4 GB for the same file) and aborts, as exceptions are off | Only the visible part is laid out (same branch) | Measuring tool only (BIG-02, BIG-05); x86 app not yet run |

### Observations (not counted as failures)

| ID | Observation |
|---|---|
| O-1 | x64 open time and memory by document size: 100 KB 0.5 s / 49 MB; 1 MB 1.3 s / 176 MB; 3 MB 3.2 s / 454 MB; 10 MB about 14 s / 1.4 GB |
| O-2 | Start-up measured about 0.5 s (5 runs, 485 to 520 ms, process start until the window is ready, in the Sandbox). The Milestone 5 target is under 100 ms; measure on real hardware before judging |
| O-3 | The exe has no icon and no version information: the title bar shows the generic icon and the crash log says version 0.0.0.0 |
| O-4 | The columns in the F1 shortcut list don't line up |
| O-5 | Copied text leaves out list bullets, numbers and task checkboxes |
| O-6 | The About box shows no version number |

### Problems during the run and retries

These were mistakes in the test script or setup, not in ReadMD. Each step was repeated.

| # | What happened | What was done | Outcome on retry |
|---|---|---|---|
| 1 | The helper that waits for the Sandbox gave up too early and reported a timeout | Fixed its wait loop | The screenshots had been taken; later steps ran normally |
| 2 | First launch: "file not found" (the builds had been copied one folder deeper) | Moved them | Started |
| 3 | The non-Markdown link test clicked beside the link (the window had opened offset) | Moved the window to a fixed place | Refusal message shown (W11-37) |
| 4 | The mouse-wheel helper stopped with a type error | Fixed the helper | Scrolled (W11-23) |
| 5 | The auto-reload step got "access denied": the copied test files were read-only | Cleared the read-only flag | Reloaded (W11-14) |
| 6 | x86 link and web link clicks did nothing: clicked before the window had moved into place | Added a delay | Both worked (W11-17, W11-38) |
| 7 | The x86 large-file step stopped with a script error, because ReadMD had already exited | Ran it again, recording the exit code | Crash confirmed (W11-60) |

### Limits of this run

- Run by an AI assistant with simulated input, not by a person at the keyboard.
- Windows Sandbox is a virtual machine: no touch screen, one screen, one scaling level.
- The builds are unsigned and were not run directly on the PC (Smart App Control blocks them).

## Run W10-2026-12-12: Windows 10 (x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-12 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with a PowerShell script inside a Hyper-V virtual machine (simulated keyboard and mouse, window messages, screenshots) |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Machine** | Hyper-V generation 2 virtual machine `Win10` on the Windows 11 test PC: 4 processors, 1.5 to 4 GB of memory, no graphics card, no network |
| **Windows** | Windows 10 Pro 22H2, build 19045.3803, en-GB, installed from an ISO the owner supplied (its `setup.exe` has a valid Microsoft signature). Licence terms accepted with the owner's approval; no product key. 1600×900 at 100% scaling (150% for W10-34). Test account without administrator rights in use |
| **Builds tested** | The same two files as run W11 (commit `96bedbf`, same SHA-256) |
| **Test files** | The same set as run W11 |
| **Evidence** | Screenshots taken during the run. They are not stored in the repository |

### Results

IDs 01 to 61 match run W11. "All on x64" unless the row says otherwise.

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W10-01 | x64 `ReadMD.exe` starts with no error | **PASSED** | |
| W10-02 | x86 `ReadMD.exe` starts with no error | **PASSED** | Confirmed running as a 32-bit process |
| W10-03 | Headings, bold, italic, strikethrough, inline code | **PASSED** | |
| W10-04 | Nested lists, numbered lists, task checkboxes | **PASSED** | |
| W10-05 | Quotes, nested quotes, Note and Warning boxes | **PASSED** | |
| W10-06 | Code blocks (monospace, long line) | **PASSED** | |
| W10-07 | Tables (alignment, column widths) | **PASSED** | |
| W10-08 | Unicode: accents, Cyrillic, Greek, Japanese, Korean, Arabic | **PASSED** | |
| W10-09 | Local images: PNG, JPEG, GIF | **PASSED** | |
| W10-10 | Missing and remote images show alt text | **PASSED** | |
| W10-11 | Ctrl+O dialog opens a file | **PASSED** | |
| W10-12 | Open Recent opens a recent file | **PASSED** | Menu command sent to the window; the submenu was not clicked through |
| W10-13 | Drag and drop a file | **PASSED** | Simulated drop message, not a real drag from Explorer |
| W10-14 | Auto-reload when the file changes (scroll position kept) | **PASSED** | |
| W10-15 | F5 reload | **PASSED** | The file was changed without changing its size or time, so auto-reload could not see it; F5 showed the new text |
| W10-16 | `#anchor` link scrolls | **PASSED** | |
| W10-17 | Relative `.md` link opens in ReadMD | **PASSED** | x64 and x86 |
| W10-18 | Back (Alt+Left, Backspace) and Forward (Alt+Right) | **PASSED** | Alt+Left on x64 and x86 |
| W10-19 | Mouse side buttons: Back and Forward | **PASSED** | |
| W10-20 | Middle-click a link opens a new window | **PASSED** | |
| W10-21 | Ctrl+N opens a new window | **PASSED** | |
| W10-22 | Ctrl+Down and Ctrl+Up jump between headings | **PASSED** | |
| W10-23 | Mouse-wheel scrolling | **PASSED** | |
| W10-24 | Double-click selects a word | **PASSED** | |
| W10-25 | Select all and copy (including non-Latin text) | **PASSED** | Clipboard contents checked; not pasted into Notepad |
| W10-26 | Right-click menu | **PASSED** | Menu and link menu shown; only the link entries were chosen from it |
| W10-27 | Zoom (Ctrl +, Ctrl+wheel, Ctrl+0) and the % label | **PASSED** | |
| W10-28 | Contents sidebar: show/hide, click to jump, current section highlighted | **PASSED** | |
| W10-29 | Find (Ctrl+F) finds and highlights a word | **PASSED** | |
| W10-30 | Themes: Follow System switches live to dark and back; Dark and Light switch all windows | **PASSED** | The document and sidebar. The title bar is row W10-62. System theme changed through the registry |
| W10-31 | The window fits inside the work area | **PASSED** | At 100% and 150% |
| W10-32 | An empty window looks right | **PASSED** | |
| W10-33 | Display scaling 125% | **NOT RUN** | Covered by run W11 |
| W10-34 | Display scaling 100% and 150% | **PASSED** | The whole run at 100%. At 150%: x64 (page, contents sidebar, scrolling) and x86 (page) |
| W10-37 | A link to a non-Markdown file is refused with a message | **PASSED** | |
| W10-38 | A web link opens the default browser | **PASSED** | From the x86 build; Edge opened `readmd.org`, offline |
| W10-39 | Touch screen gestures | **NOT RUN** | No touch hardware |
| W10-40 | Per-monitor DPI on two screens | **NOT RUN** | One screen only |
| W10-41 | Triple-click selects a paragraph; Shift+click extends a selection | **PASSED** | |
| W10-42 | F3 goes to the next match | **PASSED** | |
| W10-43 | Shift+F3 goes to the previous match | **PASSED** | Tried on a word that occurs several times |
| W10-44 | Ctrl+click and "Open link in new window" | **PASSED** | |
| W10-45 | "Copy link address" | **PASSED** | Copies `second.md` |
| W10-46 | Dropping two files opens the second in its own window | **PASSED** | Simulated drop message |
| W10-47 | `ReadMD.exe file.md #anchor` opens at the heading | **PASSED** | |
| W10-48 | Missing file shows a message; a missing recent file leaves the list | **PASSED** | |
| W10-49 | Clear the recent list | **PASSED** | |
| W10-50 | Zoom and theme remembered after restart | **PASSED** | |
| W10-51 | F1 shortcut list and About box | **PASSED** | Observation O-4 appears here too |
| W10-52 | A narrow window hides the contents sidebar | **PASSED** | |
| W10-53 | File → Exit closes the window | **PASSED** | |
| W10-54 | Non-ASCII folder and file name | **PASSED** | |
| W10-55 | Empty file | **PASSED** | |
| W10-56 | 1 MB of random bytes named `.md` | **PASSED** | Both builds stay up; 16 s (x64) and 24 s (x86) to open |
| W10-57 | 5000-deep quote, bracket and emphasis markup | **PASSED** | |
| W10-58 | UTF-16 file | **FAILED** | Same as W11-F1 |
| W10-59 | 10 MB document, x64 | **PASSED** | Opens after about 14 s with 1.4 GB of memory |
| W10-60 | 10 MB document, x86 | **FAILED** | Same as W11-F2: exit code `0xC0000409`, twice (after 13 s and 22 s) |
| W10-61 | Both builds need only Windows system DLLs and are marked for Windows 7 (subsystem 6.00) | **PASSED** | Same files as W11-61 (checked on the build PC) |
| W10-62 | The title bar follows a theme change made while the window is open | **FAILED** | See W10-F3 |

### Failures found (status in the Fix and Re-test columns)

| ID | What went wrong | Found | Likely cause (not confirmed) | Fix | Re-test |
|---|---|---|---|---|---|
| W11-F1 (test W10-58) | UTF-16 file unreadable. Also happens on Windows 10 | 2026-12-12, x64 | As in run W11 | Fixed on `claude/windows-big-files`, not yet committed | PASSED on Windows 11, BIG-10 (not re-run on Windows 10) |
| W11-F2 (test W10-60) | x86 crashes on a 10 MB document. Also happens on Windows 10 | 2026-12-12, x86 | As in run W11 | Only the visible part is laid out (same branch) | Measuring tool only (BIG-02, BIG-05); x86 app not yet run |
| W10-F3 (test W10-62) | After the theme is changed in an open window, the title bar keeps the old colour, the title is drawn on a box of the other colour and the minimise, maximise and close buttons disappear. It corrects itself when the window loses focus and gets it back. Seen with View → Dark and View → Light; windows on Windows 11 repaint correctly | 2026-12-12, x64 | `apply_dark_frame` (`windows/src/main.cpp`) asks for a frame redraw with `SetWindowPos`, which is not enough on Windows 10 | Written on the same branch, now merged | Passed on x64 and x86 in run TB-2026-12-21 |

### Observations (not counted as failures)

| ID | Observation |
|---|---|
| O-1 | x64 open time and memory by document size: 100 KB 0.5 s / 41 MB; 1 MB 2.0 s / 167 MB; 3 MB 4.2 s / 445 MB; 10 MB 14 s / 1.4 GB |
| O-2 | Start-up measured 196 to 277 ms (5 runs, virtual machine). The Milestone 5 target is under 100 ms; measure on real hardware before judging |
| O-7 | In the dark theme the menu bar stays white (also on Windows 11) |

O-3 to O-6 of run W11 are about the program itself and apply here too.

### Problems during the run and retries

These were problems with the test setup or script, not with ReadMD.

| # | What happened | What was done | Outcome on retry |
|---|---|---|---|
| 1 | The scheduled task that starts the test script in the VM stayed "Queued" (the VM reports it is on battery, and the task only starts on mains power) | Started the script by typing the command into the VM | Ran |
| 2 | The VM showed the lock screen, twice. The VM viewer window on the PC was in enhanced session mode, which takes over the session | Closed the viewer, signed in again, turned off the VM's battery time-outs | Screen stayed unlocked |
| 3 | The first batch of screenshots showed the lock screen | Discarded them and ran those tests again | Passed as listed |
| 4 | The first focus test for W10-F3 used Notepad, which never actually took the focus | Repeated with mouse clicks on the desktop and the title bar | Title bar corrected after refocus |

### Limits of this run

- Run by an AI assistant with simulated input, not by a person at the keyboard.
- A virtual machine without a graphics card: drawing is done by the processor, so the timings are not those of a real PC.
- No touch screen and one screen.

## Run ICONS-2026-12-12: icons on Windows 11

| | |
|---|---|
| **Date** | 2026-12-12 |
| **Performed by** | The owner (looking at the screen) and Claude Code (running the menu item and reading what Windows reports) |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Machine** | Windows Sandbox, as in run W11 |
| **Builds tested** | x64, commit `c210e50`, built locally, unsigned |

| ID | What was tested | Result | Notes |
|---|---|---|---|
| ICONS-01 | `ReadMD.exe` carries the app icon | **PASSED** | Seen in the owner's screenshot (folder preview of `ReadMD-icons`) |
| ICONS-02 | `.md` files show the Markdown file icon with the portable exe alone | **FAILED** (owner) | Plain file icon. The app registers nothing until File > "Make ReadMD the default for .md files..." is used |
| ICONS-03 | The menu item registers ReadMD for `.md` | **PASSED** | First test of the item. Its message box appeared; Windows then reports the type "Markdown Document" and the icon `ReadMD.exe,-2` for `.md`. The icon has not yet been confirmed by eye |
| ICONS-04 | The setup file shows the setup icon | **FAILED** | There is no setup program yet. `windows/res/setup.ico` is in the repository but nothing uses it |

The file called `setup` in the owner's screenshot was a `.cmd` helper script of the test run, not a ReadMD installer.

## Run SETUP-2026-12-12: the installer on Windows 11

| | |
|---|---|
| **Date** | 2026-12-12 |
| **Performed by** | Claude Code (AI assistant), with commands sent into Windows Sandbox and screenshots |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Build tested** | `ReadMD-Setup.exe` from branch `claude/windows-installer` (on top of `c210e50`, not yet committed), unsigned |

| ID | What was tested | Result | Notes |
|---|---|---|---|
| SETUP-01 | The setup file shows the setup icon | **PASSED** | Folder, window and taskbar. Fixes ICONS-04 |
| SETUP-02 | Setup window opens and Install works | **PASSED** | |
| SETUP-03 | `.md` files show the Markdown icon after install | **PASSED** | Seen on screen, type "Markdown Document" |
| SETUP-04 | Silent install for one user (`/S /desktop`): app, uninstaller, list entry, Start menu and desktop shortcuts, registration | **PASSED** | x64 app chosen |
| SETUP-05 | Install again over itself | **PASSED** | |
| SETUP-06 | Install while ReadMD is open is refused | **PASSED** | Exit code 2 |
| SETUP-07 | Silent uninstall removes files, folder, shortcuts and registry entries | **PASSED** | |
| SETUP-08 | Silent install and uninstall for everyone (`/allusers`) | **PASSED** | Run as the system account |
| SETUP-09 | Administrator prompt for an everyone install from the window | **NOT RUN** | |
| SETUP-10 | Installer on Windows 7, 10 and 32-bit Windows | **NOT RUN** | |

Retries, both mistakes in the test commands: the first silent install command was quoted wrongly and installed nothing; the first attempt to bring the setup window forward did not find it.

## Run BIG-2026-12-13: large files and the open fixes (Windows 11, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-12 to 2026-12-13 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5) with a measuring tool and PowerShell scripts inside Windows Sandbox; the project owner tried the large file and the installer by hand |
| **Verified by** | Emrul Kayes Raceme (project owner), 13 December 2026 |
| **Machine** | Windows Sandbox on the same Windows 11 PC as run W11, no network |
| **Builds tested** | Branch `claude/windows-big-files` on top of `b1ae20a`, not yet committed, built locally, unsigned. x64 app SHA-256 `1EB0A91D5EE792382BF1737297A468050B9133FBD5229F965D717BCA3B9B56CC`; setup SHA-256 `9AE7B30FF01A8809292AB48D15CD8AAD16F72888AA528C0B1577774801819243` |
| **Test files** | Generated: mixed Markdown (1 and 20 MB), one table (20 MB), one code block (20 MB), plain text (50 MB, about 720,000 lines), `sample.md` (every feature, long code, table and paragraph), a UTF-16 LE file |
| **Evidence** | Screenshots and tool output from the run. They are not stored in the repository |

### Before the rework (old layout, x64, measuring tool)

| File | Time to lay out | Memory |
|---|---|---|
| 1 MB mixed | 2.8 s | 298 MB |
| 5 MB mixed | 9.6 s | 1.5 GB |
| 20 MB mixed | 34.9 s | 5.8 GB |
| 20 MB one table | 27.6 s | 2.1 GB |
| 20 MB one code block | 18.4 s | 682 MB |
| 50 MB plain text | **FAILED**: no result, the tool ended without output | |

### Results

"Tool" rows ran the app's own parsing and layout code in a measuring tool, not `ReadMD.exe` in a window. Times are reading the file into blocks plus laying out the first screen.

| ID | What was tested | Result | Notes |
|---|---|---|---|
| BIG-01 | 1 MB mixed, tool, x64 / x86 | **PASSED** | 0.15 s, 12 MB / 0.10 s, 9 MB |
| BIG-02 | 20 MB mixed, tool, x64 / x86 | **PASSED** | 1.9 s, 165 MB / 1.2 s, 130 MB |
| BIG-03 | 20 MB one table, tool, x64 / x86 | **PASSED** | 1.4 s, 135 MB / 1.2 s, 101 MB |
| BIG-04 | 20 MB one code block, tool, x64 / x86 | **PASSED** | 0.3 s, 47 MB / 0.3 s, 47 MB |
| BIG-05 | 50 MB plain text, tool, x64 / x86 | **PASSED** | 2.1 s, 348 MB / 1.5 s, 273 MB |
| BIG-06 | For each file above: jump to middle and end, scroll both ways, search for a missing word, copy everything, change width | **PASSED** | Tool. Search up to 2.0 s, copy everything up to 2.1 s |
| BIG-07 | `ReadMD.exe` x64 opens the 50 MB file | **PASSED** | 2.4 s, 301 MB |
| BIG-08 | Ctrl+End then Page Up on the 50 MB file | **PASSED** | Window stayed responsive |
| BIG-09 | A file just over 50 MB is refused with a message | **PASSED** | Found by accident: the first test file was 20 bytes over |
| BIG-10 | UTF-16 LE file reads correctly (accents, Greek, CJK, emoji) | **PASSED** | x64. Fixes W11-F1 |
| BIG-11 | UTF-16 big-endian file | **NOT RUN** | |
| BIG-12 | Select all and copy gives the same text as the old layout | **PASSED** | `sample.md`, identical byte for byte |
| BIG-13 | Headings, image, lists, quotes, note box, code, contents panel, end of document | **PASSED** | Screenshots; top of document compared with the old build |
| BIG-14 | A table on screen | **NOT RUN** | The script's heading jumps stopped before the table |
| BIG-15 | x86 `ReadMD.exe` in a window | **NOT RUN** | Only the measuring tool ran as x86 |
| BIG-16 | Find, mouse selection, link clicks, back/forward, zoom, themes, reload in the reworked app | **NOT RUN** | The run W11 feature tests have not been repeated on the new layout |
| BIG-17 | Windows 10 title bar after a theme change (W10-F3) | **NOT RUN** | Fix written; needs the Windows 10 VM |
| BIG-18 | Windows 7 | **NOT RUN** | |
| BIG-19 | A document with very many images | **NOT RUN** | |
| BIG-20 | Owner: open the 50 MB file and scroll | **PASSED** | Performed by the owner |
| BIG-21 | Owner: `ReadMD-Setup.exe` installs | **PASSED** | Performed by the owner |
| BIG-22 | Owner: `.md` file shows the ReadMD icon and opens after install | **PASSED** | Performed by the owner |

### Problems during the run and retries

These were problems with the test tool or setup, not with ReadMD.

| # | What happened | What was done | Outcome on retry |
|---|---|---|---|
| 1 | Smart App Control blocked the unsigned measuring tool on the PC | Ran it inside the Sandbox | Ran |
| 2 | The test file generator wrote empty files | Fixed the script | Files correct |
| 3 | The measuring tool did not compile and the Sandbox command file had a typing error, so one Sandbox run produced nothing | Fixed both | Ran |
| 4 | Twice the Sandbox did not start the test script (no window, or the window had closed); once it started only after about 5 minutes | Closed and reopened the Sandbox | Ran |
| 5 | The first 50 MB file was 20 bytes over the limit | Trimmed it | Opened (BIG-07) |

## Run ICONS-2026-12-13: new Markdown file icon

| | |
|---|---|
| **Date** | 2026-12-13 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows 11 PC (icons rendered to an image) |
| **Builds tested** | Branch `claude/windows-big-files` |
| **Test files** | `windows/res/make-icons.ps1 -Preview` |
| **Evidence** | Preview image from the run; not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| ICN2-01 | The file icon is a page with the ReadMD tile from 16 to 256 px, unlike the app icon | **PASSED** | Rendered preview. The owner chose this design (option C) because the two looked the same at small sizes |
| ICN2-02 | The new icon on `.md` files in Explorer after installing | **NOT RUN** | Installer built and placed in the Sandbox |
| ICN2-03 | Open a 10 MB file in the x86 app | **NOT RUN** | App and file placed in the Sandbox; no result yet |

## Run W10-2026-12-13: large files, the fixes and the features again (Windows 10, x64 and x86)

_Added to this report on 2026-12-30: written on 2026-12-13 and left uncommitted until then. The build it names was merged later._

| | |
|---|---|
| **Date** | 2026-12-13 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with PowerShell scripts inside a Hyper-V virtual machine |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | The `Win10` virtual machine of run W10-2026-12-12, no network |
| **Windows** | Windows 10 Pro 22H2, build 19045.3803, en-GB, 1600×900 at 100% scaling |
| **Builds tested** | Commit `53257ec` (branch `claude/windows-big-files`), built locally, unsigned. SHA-256 starts: x64 `7EA826D7`, x86 `A82DC5AE`, setup `4ADDF1F2` |
| **Test files** | The run W10 set, plus 10 MB and 50 MB files, 2,000 images, a 5,000-row table and a UTF-16 big-endian file |
| **Evidence** | Screenshots and script output. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W10B-01 | Title bar follows a system theme change in an open window, x64 / x86 | **PASSED** | Fixes W10-F3 |
| W10B-02 | Title bar follows View → Theme → Dark and Light, and a second window, x64 / x86 | **PASSED** | |
| W10B-03 | Open 10 MB, x64 / x86 | **PASSED** | 1.0 s, 113 MB / 1.0 s, 90 MB. Fixes W11-F2 |
| W10B-04 | Open 50 MB, x64 / x86 | **PASSED** | 2.1 s, 343 MB / 1.8 s, 254 MB |
| W10B-05 | End, Page Up and Home on the 10 MB and 50 MB files | **PASSED** | |
| W10B-06 | Select all and copy, 10 MB and 50 MB | **PASSED** | 50 MB: 4.5 s x64, 2.4 s x86 |
| W10B-07 | Find a line near the end of the 50 MB file, x64 / x86 | **PASSED** | |
| W10B-08 | 2,000 images: top, middle, end | **PASSED** | 18 MB / 16 MB of memory |
| W10B-09 | 5,000-row table: top, middle, end | **PASSED** | |
| W10B-10 | UTF-16 little- and big-endian files | **PASSED** | Little-endian x64; big-endian x64 and x86 |
| W10B-11 | Links, back and forward, mouse buttons, new-window clicks, refused non-Markdown link | **PASSED** | |
| W10B-12 | Double, triple and Shift click, select all, context menus, copy link | **PASSED** | |
| W10B-13 | Find and Find Next/Previous, zoom, contents panel, narrow window | **PASSED** | |
| W10B-14 | Open dialog, drag and drop, recent files, auto-reload, F5 | **PASSED** | |
| W10B-15 | Themes remembered and applied to all windows; shortcuts and About boxes | **PASSED** | |
| W10B-16 | Web link opens the browser; x86 links and back | **PASSED** | |
| W10B-17 | Empty, random-bytes, deeply nested, missing and Unicode-named files; 100 KB to 10 MB | **PASSED** | No crash |
| W10B-18 | Silent per-user install and uninstall | **PASSED** | |
| W10B-19 | `.md` files show the new page icon in Explorer, unlike the app, in list and large views | **PASSED** | |
| W10B-20 | Startup time | **FAILED** | About 0.3 s (x64 and x86) against the Milestone 5 target of under 0.1 s |
| W10B-21 | Windows 7 | **NOT RUN** | There is no Windows 7 virtual machine at present |
| W10B-22 | This feature set on Windows 11 with the new layout | **NOT RUN** | |
| W10B-23 | 125% and 150% scaling, touch, more than one screen | **NOT RUN** | |

### Failures found (status in the Fix and Re-test columns)

| ID | What went wrong | Found | Likely cause | Fix | Re-test |
|---|---|---|---|---|---|
| W10B-F1 (test W10B-20) | Startup takes about 0.3 s, over the 0.1 s target | 2026-12-13, x64 and x86, virtual machine without a graphics card | Not investigated | No change: accepted by the owner, 2026-12-13 | Not needed |

### Problems during the run and retries

These were problems with the test scripts, not with ReadMD.

| # | What happened | What was done | Outcome on retry |
|---|---|---|---|
| 1 | Two copies of the in-VM test script ran at once, so a process went missing and counts were wrong. Crash records seen then were the old build's from 2026-12-12 | Closed one copy and repeated the title bar tests | Clean |
| 2 | The last run's scripts used menu command numbers that have since moved by one | Updated the numbers | Passed |
| 3 | The test script in the VM stopped after the random-bytes file, cause unknown. ReadMD was still responding | Restarted the script and ran the remaining files | All passed |
| 4 | A variable name in a test script overwrote the script runner's counter and stalled it | Renamed it | Ran |
| 5 | Copying the 50 MB file first read as 1 character because the clipboard was read too early | Waited for the clipboard | Full text copied (W10B-06) |

## Run BIG2-2026-12-21: reader features on the new big-file layout (Windows 10, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-21 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with a PowerShell script inside the Hyper-V virtual machine (simulated keyboard and mouse, clipboard, registry, window titles, screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10` on the Windows 11 test PC (a VM, not real hardware, so timings are only a guide). Windows Sandbox could not be used: Smart App Control blocks unsigned builds there too |
| **Windows** | Windows 10 Pro 22H2, 1600×900, 100% scaling, signed in as a local user with no password |
| **Builds tested** | `main` at `92d604c` (PR #3 merged). x64 SHA-256 `2589774DD7F630F251082AE4605F020F0FA87DCBA7710206E0342F61691C342E`, x86 SHA-256 `2AFC0891F1E20FCDF4A8870D477116B5163A0D5B3282D9ADB863451E06F009B8` |
| **Test files** | A feature document (headings, links, table, lists, note box, code, image, a search word), a second `.md` file, 10 MB and 50 MB documents, one file 1 byte over 50 MB, a document with 3000 images, UTF-16 little and big endian and UTF-8 BOM files, an empty file, 1 MB of random bytes |
| **Evidence** | Screenshots taken during the run and looked at by Claude. They are not stored in the repository |

### Results

Every row gave the same result on x64 and on x86 unless the notes say otherwise.

| ID | What was tested | Result | Notes |
|---|---|---|---|
| BIG2-01 | Open the feature file; the window responds; the title shows the file name | **PASSED** | 0.07 s (x64), 0.12 s (x86) |
| BIG2-02 | Top of the document drawn: heading, links, table, list, note, code, image | **PASSED** | Screenshot checked |
| BIG2-03 | Page Down ×3 then Page Up ×3 returns to the exact same view | **PASSED** | |
| BIG2-04 | Mouse wheel down and up returns to the same view | **PASSED** | |
| BIG2-05 | Ctrl+End shows the end of the document; Ctrl+Home returns to the same top view | **PASSED** | End marker visible |
| BIG2-06 | Select all and copy returns the whole document, including parts not yet laid out | **PASSED** | 16,801 characters (x64), 16,832 (x86) |
| BIG2-07 | Double-click selects a word; triple-click selects a paragraph | **PASSED** | |
| BIG2-08 | Mouse drag selects text across blocks, highlight drawn | **PASSED** | 173 characters. First scripted badly, see "Problems during the run" |
| BIG2-09 | Ctrl+plus, Ctrl+minus, Ctrl+0: zoom changes, is saved, keeps the place in the document | **PASSED** | Zoom 125, 100, 80 saved in the registry |
| BIG2-10 | Find (Ctrl+F): jumps to a match far down, match highlighted, F3 after closing, a missing word gives a message and the app stays responsive | **PASSED** | Highlight confirmed with the dialog moved aside |
| BIG2-11 | Contents panel: show and hide, saved setting, four headings, click jumps | **PASSED** | See observation BIG2-O1 |
| BIG2-12 | Link `#heading` scrolls to it; Backspace returns | **PASSED** | |
| BIG2-13 | Link to a relative `.md` file opens in the same window; Alt+Left, Alt+Right and Backspace move through history | **PASSED** | |
| BIG2-14 | Middle-click a link opens it in a new window | **PASSED** | 1 → 2 processes |
| BIG2-15 | Automatic reload and F5 pick up a change and keep the scroll position | **PASSED** | |
| BIG2-16 | Dark theme drawn and saved; light theme drawn and saved | **PASSED** | Screenshot checked |
| BIG2-17 | A narrow window lays out and stays responsive | **PASSED** | Screenshot checked |
| BIG2-18 | Ctrl+N opens another window | **PASSED** | 1 → 2 processes |
| BIG2-19 | UTF-16 little endian, UTF-16 big endian and UTF-8 BOM files read correctly (accents, euro, emoji, Japanese) | **PASSED** | Was a known failure (W11-F1). Fixed |
| BIG2-20 | Empty file and 1 MB of random bytes open and the app stays up | **PASSED** | 0.1 s each |
| BIG2-21 | 10 MB file: opens, Ctrl+End, Page Up, wheel, Ctrl+Home return to exact views | **PASSED** | x86 crashed here before (W11-F2). Fixed |
| BIG2-22 | 10 MB file: select all and copy; find a missing word | **PASSED** | 6,519,661 characters copied; the find took 3.0 s |
| BIG2-23 | 50 MB file: opens, Ctrl+End, Page Up, wheel, Ctrl+Home return to exact views | **PASSED** | |
| BIG2-24 | A file 1 byte over 50 MB is refused with the message "ReadMD opens files up to 50 MB." | **PASSED** | |
| BIG2-25 | A document with 3000 images: opens, jumps to the end, stays responsive, images drawn at the top and at the end | **PASSED** | 0.1 s to the title; 25 MB (x64), 24 MB (x86) |
| BIG2-26 | Windows 10 title bar repainted after a theme change (W10-F3) | **NOT RUN** | The script did not switch theme while the window was unfocused. Still to test |
| BIG2-27 | Touch, high DPI, several monitors, screen reader | **NOT RUN** | Not possible in this VM |

### Measurements (not pass or fail)

| | x64 | x86 |
|---|---|---|
| Start to window with the title, 5 runs, in a VM | 94, 82, 82, 95, 67 ms | 82 to 93 ms |
| Time to open 50 MB | 2.4 s | 2.3 s |
| Peak memory, 10 MB file | 190 MB | 151 MB |
| Peak memory, 50 MB file | 863 MB | 618 MB |

### Observations (not counted as failures)

- **BIG2-O1:** after a contents entry or a link jumps to the last heading, the contents panel highlights the one before ("Section Three" instead of "The End"). Probably because the last heading cannot reach the top of the window. Cosmetic. Fixed afterwards, see run TOC.

### Problems during the run and retries

- The first full run reported four failures. The mouse drag started after the first letter, so "FIRST-MARKER" lost its first letter. The link tests clicked the coloured edge of the page heading, not the link. Both were mistakes in the script, not in ReadMD. This was confirmed by running the link test on both the new and the old layout (same result); the script was then corrected and everything run again. The table shows the second run.
- Windows Sandbox could not run the builds, so the Hyper-V VM was used.
- The VM could not be controlled with PowerShell Direct, so the script was copied in as a file, started with the keyboard, and results were read back from screenshots of the VM screen.

### Limits of this run

- A virtual machine with no graphics card: timings are slower than real hardware and drawing may differ slightly.
- Windows 10 only. Windows 7 and 8.1 not re-run on the new layout.
- Input is simulated; no real touch, pen or Explorer drag and drop.
- Screenshots were judged by Claude, not by a person.

## Run TB-2026-12-21: Windows 10 title bar after a theme change (W10-F3)

| | |
|---|---|
| **Date** | 2026-12-21 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with a PowerShell script inside the Hyper-V virtual machine (theme commands sent to the window, screenshots of the title bar, one pixel of the caption read back) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10` on the Windows 11 test PC; Windows 10 Pro 22H2, 1600×900, 100% scaling |
| **Builds tested** | New: `main` at `92d604c`, x64 SHA-256 `2589774DD7F630F251082AE4605F020F0FA87DCBA7710206E0342F61691C342E`, x86 SHA-256 `2AFC0891F1E20FCDF4A8870D477116B5163A0D5B3282D9ADB863451E06F009B8`. Old (before the fix): commit `cbb283c`, x64 |
| **Test files** | The feature document used in run BIG2 |
| **Evidence** | Screenshots of the title bar taken during the run and looked at by Claude. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| TB-01 | Old build: View → Dark on a focused window | **FAILED** | Caption stays white, the title is drawn on a dark box and the window buttons are missing. This is W10-F3, reproduced |
| TB-02 | Old build: View → Dark on an unfocused window | **FAILED** | Same |
| TB-03 | New build x64: Dark and then Light on a focused window | **PASSED** | Caption turns black, then white. Title and the three window buttons drawn each time |
| TB-04 | New build x64: Dark and then Light on an unfocused window | **PASSED** | Caption turns dark grey, then white, with the dimmed unfocused colours. Buttons drawn |
| TB-05 | New build x86: the same four cases as TB-03 and TB-04 | **PASSED** | Same as x64 |

### Problems during the run and retries

- The first run listed no screenshots on the results pages (a script mistake), so the title bar images were not seen. The script was fixed and the test run again; the table shows the second run, and the pixel results were the same both times.

### Limits of this run

- The theme was changed with the menu command message sent to the window, not by clicking the View menu. The code path is the same.
- A virtual machine with 100% scaling. Other DPI settings and the Windows 10 versions before 22H2 were not tested.
- Windows 11 was not re-run (it repainted correctly before).
## Run TOC-2026-12-21: contents panel highlight at the end of a document (BIG2-O1)

| | |
|---|---|
| **Date** | 2026-12-21 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the app with a PowerShell script inside the Hyper-V virtual machine (keyboard, mouse, screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10` on the Windows 11 test PC; Windows 10 Pro 22H2, 1600×900, 100% scaling |
| **Builds tested** | Built from this branch after the fix, x64 and x86. Before the fix: `main` at `92d604c` |
| **Test files** | The feature document used in run BIG2 (headings: FIRST-MARKER Heading One, Section Two, Section Three, The End) |
| **Evidence** | Screenshots taken during the run and looked at by Claude. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| TOC-01 | Before the fix: click "The End" in the contents panel | **FAILED** | Highlight stayed on "Section Three" (the BIG2-O1 problem, seen in run BIG2) |
| TOC-02 | After the fix, x64 and x86: Ctrl+End highlights "The End" | **PASSED** | |
| TOC-03 | After the fix, x64 and x86: click "The End" in the panel highlights "The End" | **PASSED** | |
| TOC-04 | After the fix, x64 and x86: Page Up twice from the end moves the highlight back to "Section Three" | **PASSED** | The highlight follows the reading position again once the view leaves the bottom |
| TOC-05 | After the fix, x64 and x86: at the top of the document the panel looks as before | **PASSED** | No entry is highlighted at the very top; this is unchanged from before and was not part of this fix |

### Problems during the run and retries

- The first attempt at starting the script failed because of a quoting mistake in the command, so nothing ran; it was sent again and ran once.
- The "before the fix" screenshots were not captured in this run (the result pages were advanced past them). The failure in TOC-01 is the one recorded with a screenshot in run BIG2.

### Limits of this run

- Only the document in the test file; a very short document that fits the window, many headings, and a document with a long last section were not tested. For a document that fits the window no scrolling is possible, so the highlight keeps its old rule (the fix applies only after scrolling down).
- Windows 10 virtual machine only.
## Run MSIX-2026-12-26: the Microsoft Store package (Windows 11, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), driving the app with a PowerShell script inside Windows Sandbox (keyboard input and screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (Windows 11, build 26100) on the test PC, no network |
| **Builds tested** | `ReadMD-1.0.0.0.msixbundle` and its x86 package, from commit `cc17d43`, signed inside the Sandbox with a temporary certificate. The Store signs with Microsoft's |
| **Security setting** | Smart App Control was turned off inside the Sandbox only, with the owner's approval. With it on, `ReadMD.exe` signed with the temporary certificate was blocked from starting |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| MSIX-01 | The bundle installs; package family name matches Partner Center | **PASSED** | `RaysStudio.ReadMD_z04ytw4zfy0ea` |
| MSIX-02 | Starts from the Start menu entry; Ctrl+O opens a file | **PASSED** | |
| MSIX-03 | Ctrl+N opens a second window | **PASSED** | Two processes |
| MSIX-04 | Opening a `.markdown` file from Windows starts ReadMD with it | **PASSED** | Nothing else in the Sandbox opens these files |
| MSIX-05 | Zoom and recent files are kept after closing | **PASSED** | 125% kept; both files listed |
| MSIX-06 | Make default, when ReadMD already opens `.md`: says so | **PASSED** | |
| MSIX-07 | Make default, when another app has `.md`: opens Default apps | **NOT RUN** | The Sandbox has no other Markdown app |
| MSIX-08 | Settings and file types are not written to the real registry | **PASSED** | |
| MSIX-09 | Uninstall removes the package | **PASSED** | |
| MSIX-10 | The x86 package installs and opens a file | **PASSED** | On 64-bit Windows |
| MSIX-11 | Windows App Certification Kit | **NOT RUN** | The kit, run from a mapped folder, could not read the bundle |

### Limits of this run

- Windows 11 Sandbox only; Windows 10 (the oldest supported is 1809) was not tried.
- Start menu, taskbar and file icons were not checked one by one.

## Run MSIX10-2026-12-26: the Microsoft Store package on Windows 10 (x64)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), driving the app with a PowerShell script inside the Hyper-V virtual machine (keyboard input, screenshots from the host) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10`, Windows 10 Pro 22H2 (build 19045), no network |
| **Builds tested** | `ReadMD-1.0.0.0.msixbundle` built from commit `35a0c52` (the Store branch with `main` merged in), signed with a temporary certificate. The Store signs with Microsoft's |
| **Security setting** | The VM was made to trust the temporary certificate, with the owner's approval. A checkpoint was restored afterwards, removing it |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| MSIX10-01 | The bundle installs | **PASSED** | The x64 package was chosen |
| MSIX10-02 | Starts from the Start menu entry; Ctrl+O opens a file | **PASSED** | |
| MSIX10-03 | Ctrl+N opens a second window | **PASSED** | Two processes |
| MSIX10-04 | Opening a `.markdown` file from Windows starts the packaged ReadMD with it | **PASSED** | |
| MSIX10-05 | Zoom and recent files are kept after closing | **PASSED** | Settings left by the plain `.exe` used earlier in the VM were also picked up |
| MSIX10-06 | Make default, when ReadMD already opens `.md`: says so | **PASSED** | |
| MSIX10-07 | Make default, when another app has `.md`: opens Default apps | **NOT RUN** | ReadMD already had `.md` in the VM |
| MSIX10-08 | Zoom changed in the package is not written to the real registry | **PASSED** | |
| MSIX10-09 | Uninstall removes the package | **PASSED** | |

### Limits of this run

- Windows 10 22H2 only; 1809, the oldest version the package allows, was not tried.
- x86 was not installed (it was on Windows 11, run MSIX-2026-12-26).

### Follow-up on the same day (same build, same VM and method)

| ID | What was tested | Result | Notes |
|---|---|---|---|
| MSIX10-10 | Make default, when another app has `.md` (Notepad): explains, then opens Default apps | **PASSED** | Windows 10 opens the general Default apps page |
| MSIX10-11 | The x86 package installs and starts from the Start menu | **PASSED** | On 64-bit Windows |
| MSIX10-12 | x86: Ctrl+O, Ctrl+N, recent files and zoom | **PASSED** | |
| MSIX10-13 | x86 uninstalls | **PASSED** | |

Still not run: Windows 10 1809 (no image for it on the test PC).

After this run the Make default message was reworded for Windows 10 (it points to **Choose default apps by file type**). The new message was seen on Windows 10 22H2 with the plain x64 `.exe`; the Windows 11 wording was not re-run.

## Run FBK-2026-12-26: installer text, feedback and crash reports by email (Windows 11, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), driving the app with a PowerShell script inside Windows Sandbox (window messages and screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (build 26100) on the test PC, no network, 125% scaling |
| **Builds tested** | The code of `main` after pull request 11 (worktree commit `bb37662`, which differs only in documents), built locally, unsigned. `ReadMD-Setup.exe` SHA-256 `CDE3EE47B2A8970B9D68F1049CD597A743267FD3E0DD2226462A02CE323AC716`; x86 `ReadMD.exe` SHA-256 `3F1A3286AE9FA8DE89E6ADEA72939348DE74835BF188813B8F367BED0DB4FBF1` |
| **Email** | No real email program. A stand-in script took the `mailto:` link and saved it, so the address, subject and text ReadMD hands over were checked, not the sending of a message |
| **Security setting** | Smart App Control was turned off inside the Sandbox only, with the owner's approval. With it on, the unsigned installer was blocked from starting |
| **Evidence** | Screenshots and the saved links were taken during the run. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| FBK-01 | The installer window opens with its new text (licence, privacy) | **PASSED** | Closed with Cancel; Install was not clicked |
| FBK-02 | Silent install (`/S`) | **PASSED** | |
| FBK-03 | `LICENSES.txt` is installed, with the GPL and MIT texts | **PASSED** | |
| FBK-04 | About box: version, licence, privacy | **PASSED** | |
| FBK-05 | Help: Send Feedback window opens with version and Windows filled in | **PASSED** | See FBK-F2 |
| FBK-06 | Copy puts the address, subject and text on the clipboard | **PASSED** | |
| FBK-07 | Open email with **no** email program set up: the user is told what to do | **FAILED** | See FBK-F1 |
| FBK-08 | Feedback: address, subject `ReadMD 1.0.0 feedback` and text reach the email program | **PASSED** | |
| FBK-09 | Report a Problem: opens, and the email has subject `ReadMD 1.0.0 problem report` | **PASSED** | |
| FBK-10 | x64 forced crash: ReadMD closes and writes one report | **PASSED** | |
| FBK-11 | x64 report holds no folder path, user name or document text | **PASSED** | |
| FBK-12 | x64 next start offers the report | **PASSED** | |
| FBK-13 | x64 crash email: subject, exception and architecture | **PASSED** | |
| FBK-14 | x64 the same crash is not offered a second time | **PASSED** | |
| FBK-15 | x64 Report a Problem includes the saved crash | **PASSED** | |
| FBK-16 | x64 Delete saved reports removes them | **PASSED** | |
| FBK-17 | x86: FBK-10 to FBK-16 repeated | **PASSED** | All seven. The x86 call stack is shorter (5 frames) than the x64 one |
| FBK-18 | Uninstall leaves no program folder | **PASSED** | |
| FBK-19 | A real email sent from a real email program | **NOT RUN** | The Sandbox has no email program or network |
| FBK-20 | A very long report is shortened to fit the link | **NOT RUN** | The test reports were short |
| FBK-21 | Windows 7 and Windows 10 | **NOT RUN** | This run was Windows 11 only |

### Failures found (status in the Fix and Re-test columns)

| ID | What went wrong | Found | Fix | Re-test |
|---|---|---|---|---|
| FBK-F1 | With no email program, Windows 11 gives the link to Edge, which shows a blank new tab. ReadMD takes this as success, closes its window and never says that no email program answered | 2026-12-26, Sandbox | Open | Open |
| FBK-F2 | The text in the feedback, problem and crash report windows opens fully selected, so the first key typed would replace all of it, including the version and crash details | 2026-12-26, seen in the screenshots; typing over it was not tried | **Wrong finding:** the box was read-only, so typing could not replace anything | Corrected the same day; see run SEND-2026-12-26 |

### Problems during the run and retries

| # | Problem | What was done | Outcome |
|---|---|---|---|
| 1 | Smart App Control in the Sandbox blocked the unsigned installer | Turned it off inside the Sandbox, with approval | Ran |
| 2 | The stand-in email program was not used, because Edge owns `mailto:`, so the email checks failed | The stand-in was also set on Edge's handler, and the whole run repeated | All email checks passed |
| 3 | The second Sandbox did not start | Started again | Ran |

### Limits of this run

- Windows 11 Sandbox only, unsigned local builds.
- Buttons were pressed by window messages, not by mouse.
- The email program was a stand-in.

## Run SEND-2026-12-26: sending reports to the report server (Windows 11, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), driving the app with a PowerShell script inside Windows Sandbox (window messages and screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (build 26100) on the test PC, no network, 125% scaling |
| **Builds tested** | Commit `5997579` (branch `claude/report-server`), built locally, unsigned. `ReadMD-Setup.exe` SHA-256 `50CA7A83947E92DA7B7F9FFC3DFEF33E43926F5B360FFDFAC5D166CA489A66D1`; x86 `ReadMD.exe` SHA-256 `9586CBF27FCE175BBB6BD32AF1007A1A2D647A7F530ECA619B5121A99727CA70` |
| **Server** | A stand-in inside the Sandbox: `report.readmd.org` pointed at the Sandbox itself, with a temporary certificate. The real Cloudflare receiver is not deployed; its own tests run with `node --test` |
| **Security setting** | Smart App Control was turned off inside the Sandbox only, with the owner's approval |
| **Evidence** | Screenshots and the received requests were taken during the run. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| SEND-01 | Silent install | **PASSED** | |
| SEND-02 | Feedback: Send posts the kind, version and text over HTTPS, and says Sent | **PASSED** | |
| SEND-03 | Typing in the box adds to the text and wipes nothing | **PASSED** | |
| SEND-04 | No document text in what is sent | **PASSED** | |
| SEND-05 | Server error: says it could not be sent, and the window stays open | **PASSED** | |
| SEND-06 | Report a Problem sends | **PASSED** | |
| SEND-07 | Crash report: nothing is sent before Send is pressed (x64 and x86) | **PASSED** | Watched for 3 seconds |
| SEND-08 | Crash report sends, without the user name (x64 and x86) | **PASSED** | |
| SEND-09 | No server: says it could not be sent | **PASSED** | |
| SEND-10 | Copy includes what was typed | **PASSED** | |
| SEND-11 | Open email includes what was typed | **PASSED** | Stand-in email program |
| SEND-12 | A real report through the deployed receiver to the inbox | **NOT RUN** | The receiver is not deployed yet |
| SEND-13 | Windows 7 and Windows 10 | **NOT RUN** | This run was Windows 11 only |

### Limits of this run

- Windows 11 Sandbox only, unsigned local builds.
- The server was a stand-in. Nothing was tried against Cloudflare.
- Text was typed by sending characters to the box, not with a keyboard.

## Run SEND2-2026-12-26: locked details, comment box, anonymous Send (Windows 11, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), driving the app with a PowerShell script inside Windows Sandbox (window messages and screenshots) |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (build 26100) on the test PC, no network, 125% scaling |
| **Builds tested** | Commit `94ce857`, built locally, unsigned. `ReadMD-Setup.exe` SHA-256 `8451D6430A4D67BDA5E1D9736A6101527E47FEB04E59DAD54752FC03FA3D51C3`; x86 `ReadMD.exe` SHA-256 `554D491B6950D551122F92D8E6153E93EA4179611DDA7C5335EE8DFA0D2A1657` |
| **Server** | The same stand-in as run SEND |
| **Security setting** | Smart App Control was turned off inside the Sandbox only, with the owner's approval |
| **Evidence** | Screenshots and the received requests were taken during the run. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| SEND2-01 | Silent install | **PASSED** | |
| SEND2-02 | Feedback with an empty comment is not sent | **PASSED** | Asks for a comment first |
| SEND2-03 | The details box cannot be typed into | **PASSED** | |
| SEND2-04 | Send posts the comment, then the details, over HTTPS, and says Sent | **PASSED** | |
| SEND2-05 | No name, email address, machine name or document text is sent | **PASSED** | |
| SEND2-06 | Server error: says it could not be sent, and the window stays open | **PASSED** | |
| SEND2-07 | Report a Problem sends | **PASSED** | |
| SEND2-08 | Crash report: nothing is sent before Send; the comment and report arrive (x64 and x86) | **PASSED** | |
| SEND2-09 | No server: says it could not be sent | **PASSED** | |
| SEND2-10 | Copy and Open email include the comment | **PASSED** | Stand-in email program |
| SEND2-11 | A real report through the deployed receiver | **NOT RUN** | Not deployed yet |
| SEND2-12 | Windows 7 and Windows 10 | **NOT RUN** | Windows 11 only |

### Problems during the run and retries

| # | Problem | What was done | Outcome |
|---|---|---|---|
| 1 | The test script's changes were not applied, so it typed into the locked box and many checks failed | Script corrected | Passed |
| 2 | One check pressed Send with an empty comment | The script now types first | Passed |
| 3 | The Sandbox sometimes did not start its test after the last one was closed | Closed it, waited, started again | Ran |

### Limits of this run

- Windows 11 Sandbox only, unsigned local builds.
- The server was a stand-in. Nothing was tried against Cloudflare.

## Run W10C-2026-12-26: crash reports, installer, bad files and leaks (Windows 10, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), with PowerShell scripts run inside the Hyper-V virtual machine, including the repository's `smoke.ps1` and `installer.ps1` |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10` on the Windows 11 test PC, 1600×900, 100% scaling |
| **Windows** | Windows 10 Pro 22H2, build 19045.3803 |
| **Security setting** | User Account Control turned off in this virtual machine only, at the owner's request (`EnableLUA` = 0), and left off. Test scripts ran as administrator |
| **Builds tested** | Built locally from `main` at `7c2595e`, unsigned. SHA-256 starts: x64 `0EDB4347A4945D63`, x86 `D79F31D43529438A`, setup `EA70A8127232044F` |
| **Test files** | The smoke test's files; 24 hand-made bad or huge files (deep nesting, very long lines, 30,000 headings, a 600-column table, broken images, broken UTF-8 and UTF-16, control characters, long and non-English names); 150 random mutations of a feature document |
| **Evidence** | Results and screenshots read from the virtual machine's screen. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W10C-01 | Forced crash leaves one report with the exception and call stack, without paths or the user name, x64 and x86 | **PASSED** | See "Problems during the run" |
| W10C-02 | The next start offers the report, once, x64 and x86 | **PASSED** | |
| W10C-03 | The crash report window on screen, x64 and x86 | **PASSED** | Text, comment box, locked details and the four buttons drawn. Nothing was sent |
| W10C-04 | Smoke test files (sample, empty, 1 MB random bytes, deeply nested, 10 MB) open and stay up, x64 and x86 | **PASSED** | |
| W10C-05 | Silent install then uninstall, for one user: nothing left behind | **PASSED** | |
| W10C-06 | Silent install then uninstall, for everyone (`/allusers`): nothing left behind | **PASSED** | Run already elevated |
| W10C-07 | `/desktop` makes a shortcut; the installed app opens a file; opening a `.md` file starts ReadMD | **PASSED** | |
| W10C-08 | Silent upgrade is refused while ReadMD is open, and works when it is closed | **PASSED** | Exit code 2 when refused |
| W10C-09 | Uninstall removes the program folder and the desktop shortcut | **PASSED** | |
| W10C-10 | The setup window on screen | **PASSED** | Drawn correctly. Not clicked through |
| W10C-11 | 174 bad, huge and random files open, then scroll, zoom, contents panel and select all, without closing or hanging, x64 and x86 | **PASSED** | |
| W10C-12 | A missing file gives a message and no crash | **PASSED** | x64 |
| W10C-13 | 600 cycles of reload, zoom, theme, contents panel and scrolling: handles, GDI objects, USER objects and memory stay level | **PASSED** | x64: 255 to 256 handles, 16 GDI, 24 USER, 14 MB. x86: 270 to 271 handles, 16 GDI, 24 USER, 12 to 13 MB |
| W10C-16 | 300 cycles of opening another file by its link, Back, Forward, Back, opening and closing Find, Find Next and Previous: handles, GDI objects, USER objects and memory stay level, x64 and x86 | **PASSED** | The link opened 300 times on each. x64: 254 to 250 handles, 21 GDI, 23 USER, 9 MB. x86: 268 to 265 handles, 21 GDI, 23 USER, 8 MB |
| W10C-14 | Administrator prompt for an everyone install from a normal account | **NOT RUN** | User Account Control was off, so no prompt can appear |
| W10C-15 | Sending a report to the server or by email | **NOT RUN** | The receiver is not deployed and the machine has no email program or network |

### Problems during the run and retries

- The first attempt to turn off User Account Control failed: the keypress did not reach the prompt, which timed out. The machine was restarted, the change was made again and checked before testing.
- In the first test run the smoke test reported "report lacks the crash" on x64 and x86. The copies under test had been renamed `ReadMD-x64.exe` and `ReadMD-x86.exe`, and the test looks for `ReadMD.exe` in the report. Run again under the right name, both passed. This was a mistake in the run, not in ReadMD.

### Limits of this run

- A virtual machine with no graphics card. Windows 7 and Windows 11 were not part of this run.
- The first run of W10C-16 opened the link only once in 300 cycles: the clicks were read as double-clicks, and Find Next had scrolled the link off screen. The script was fixed and run again; the row above is that run.
- Bad files were generated by a script; this is not coverage-guided fuzzing.

## Run W7C-2026-12-26: crash reports, installer, bad files, leaks and secure connection (Windows 7, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), with PowerShell scripts run inside the Hyper-V virtual machine, including copies of the repository's `smoke.ps1` and `installer.ps1` adjusted for PowerShell 2.0 |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win7` (generation 1) on the Windows 11 test PC, 800×600, 100% scaling |
| **Windows** | Windows 7 Ultimate SP1 x64, build 7601, July 2015 Ultimate SP1 x64 build from the owner's own drive, used only inside this virtual machine. No product key; licence terms accepted with the owner's approval. Local account `tester` |
| **Security setting** | User Account Control off in this virtual machine. Network disconnected except for the secure connection check |
| **Builds tested** | Built locally from `main` at `7c2595e`, unsigned. SHA-256 starts: x64 `0EDB4347A4945D63`, x86 `D79F31D43529438A`, setup `EA70A8127232044F` |
| **Test files** | As in run W10C |
| **Evidence** | Results and screenshots read from the virtual machine's screen. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| W7C-01 | Forced crash leaves one report with the exception and call stack, without paths or the user name, x64 and x86 | **PASSED** | |
| W7C-02 | The next start offers the report, once, x64 and x86 | **PASSED** | |
| W7C-03 | The crash report window on screen, x64 and x86 | **PASSED** | Text, comment box, locked details and the four buttons drawn. Nothing was sent |
| W7C-04 | Smoke test files (sample, empty, 1 MB random bytes, deeply nested, 10 MB) open and stay up, x64 and x86 | **PASSED** | |
| W7C-05 | Silent install then uninstall, for one user and for everyone: nothing left behind, x64 system | **PASSED** | Run already elevated |
| W7C-06 | `/desktop` makes a shortcut; the installed app opens a file; opening a `.md` file starts ReadMD | **PASSED** | |
| W7C-07 | Silent upgrade is refused while ReadMD is open, and works when it is closed; uninstall removes folder and shortcut | **PASSED** | Exit code 2 when refused |
| W7C-08 | The setup window on screen | **PASSED** | Drawn correctly. Not clicked through |
| W7C-09 | 174 bad, huge and random files open, then scroll, zoom, contents panel and select all, without closing or hanging, x64 and x86 | **PASSED** | |
| W7C-10 | A missing file gives a message and no crash | **PASSED** | x64 |
| W7C-11 | 600 cycles of reload, zoom, theme, contents panel and scrolling: handles, GDI objects, USER objects and memory stay level | **PASSED** | x64: 120 to 121 handles, 24 GDI, 24 USER, 13 MB. x86: 123 to 126 handles, 24 GDI, 23 to 24 USER, 11 to 12 MB |
| W7C-12 | Secure connection with the same Windows calls and TLS 1.2 setting as ReadMD, without update KB3140245 or registry changes | **PASSED** | `readmd.org` answered with status 200. Without the TLS 1.2 setting it failed (error 12175) |
| W7C-13 | Sending a report to `report.readmd.org` | **NOT RUN** | The name does not resolve: the receiver is not deployed |
| W7C-14 | Administrator prompt for an everyone install from a normal account | **NOT RUN** | User Account Control was off |

### Observations

- W7C-O1: when ReadMD crashes on Windows 7, Windows first shows its own "ReadMD has stopped working" box. The report is already written by then, and ReadMD offers it at the next start. This is standard Windows behaviour.

### Problems during the run and retries

- The first runs of the test script were unusable and were thrown away: a redirect that PowerShell 2.0 does not have; the programs under test renamed, so the smoke test did not find `ReadMD.exe` in the report; and several copies of the script left running at once. The virtual machine was restarted, the leftover installation removed, and one copy run. The results above are from that run.
- For the automated crash tests the Windows error box was hidden (`DontShowUI`), and shown only for the screenshot.

### Limits of this run

- A virtual machine with no graphics card: it may differ from a real Windows 7 PC.
- Windows 7 32-bit was not tested; the x86 build ran on 64-bit Windows 7.
- The connection check used PowerShell making the same calls, not ReadMD's Send button.

## Run ADM10-2026-12-26: administrator prompt for an everyone install from a normal account (Windows 10, x64)

| | |
|---|---|
| **Date** | 2026-12-26 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by simulated keyboard and mouse in the Hyper-V virtual machine |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine `Win10` on the Windows 11 test PC |
| **Windows** | Windows 10 Pro 22H2, build 19045.3803 |
| **Accounts** | `normal`: standard user, made for this run with the owner's approval. `tester`: administrator. Both with blank passwords, at the owner's choice |
| **Security setting** | User Account Control turned back on for this run, and left on |
| **Builds tested** | `ReadMD-Setup.exe` built from `main` at `7c2595e`, unsigned, SHA-256 starts `EA70A8127232044F` |
| **Evidence** | Screenshots read from the virtual machine's screen. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| ADM10-01 | As `normal`, "Install for everyone on this PC" brings up the administrator prompt | **PASSED** | It asks for an administrator's user name and password. Publisher shows as Unknown (unsigned build) |
| ADM10-02 | Approving it installs for everyone | **PASSED** | Program Files, common Start menu and `HKLM` entry; nothing in the user's own folders |
| ADM10-03 | "Open ReadMD now?" starts ReadMD as the normal user, without administrator rights | **PASSED** | Process owner `normal` |
| ADM10-04 | Uninstall from `normal` asks for the administrator, then removes ReadMD | **PASSED** | |
| ADM10-05 | Answering No at the prompt installs nothing | **PASSED** | See ADM10-O1 |
| ADM10-06 | After the fix for ADM10-O1: No at the prompt says an administrator's approval is needed and how to install just for yourself | **PASSED** | Setup rebuilt from branch `claude/setup-admin-message`, SHA-256 starts `F821C87E54C8B411` |

### Observations

- ADM10-O1: after No at the prompt, the setup says only "ReadMD could not be installed." It does not say that administrator approval is needed, or that unticking "Install for everyone" would work. A clearer message is suggested. Fixed the same day; see ADM10-06.

### Limits of this run

- The administrator account had a blank password, which Windows accepted at the prompt on this machine. Typing a password there was not tried.
- Windows 10 only; the prompt was not tried on Windows 7 or 11.

## Run RCV-2026-12-27: the live report receiver

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Owner (deployed the receiver and set the address); Claude Code (AI assistant, model Claude Sonnet 5.6) sent the test request |
| **Verified by** | Owner saw the email arrive and sent a screenshot. Owner sign-off: ____________  Date: __________ |
| **Receiver** | `server/report/` deployed with Wrangler 4.177.0 to https://report.readmd.org |
| **Evidence** | The owner's screenshot of the email. It is not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| RCV-01 | A GET request is refused | **PASSED** | 405 |
| RCV-02 | A feedback report posted over HTTPS is accepted | **PASSED** | 200 "Sent" |
| RCV-03 | The email arrives in the inbox | **PASSED** | 27/12/2026 13:54, from `reports@readmd.org`, subject "ReadMD 1.0.1 feedback", signed by readmd.org, TLS |
| RCV-04 | **Send** in ReadMD 1.0.1 (x64, built from `894eaeb`, unsigned) in Windows Sandbox reaches the live receiver | **PASSED** | Windows 11 build 26100; the app said "Sent. Thank you." and the owner confirmed the email |

### Limits of this run

- RCV-01 to 03 were sent from the development PC; RCV-04 covers feedback from the app, on x64 and Windows 11 only.
- Crash and problem reports, the size limit and the flood limits were not tried on the live receiver (the last two are covered by the unit tests).

## Run LIVE-2026-12-27: another program writing to the open file (Windows 10, x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6) |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Build** | Branch `claude/smooth-scroll-version`, local build, not released |
| **Where** | Windows 10 VM; a PowerShell script wrote to the file and watched the window |

### Results

Times are from the write to the window showing it, including the app's 0.3 s wait for writing to stop. "Froze" is the longest time the window did not answer.

| ID | What was tested | Result | Notes |
|---|---|---|---|
| LIVE-01 | Text appended to the open file (20 KB) | **PASSED** | Shown after 0.32 s, froze 2 ms or less, place kept |
| LIVE-02 | File replaced by renaming a new one over it | **PASSED** | 0.33 s |
| LIVE-03 | Writer holds the file locked for 2 s | **PASSED** | The write succeeded; shown after the lock ended |
| LIVE-04 | 40 writes, 100 ms apart | **PASSED** | None failed. The window updates only after the writing pauses |
| LIVE-05 | Append to a 1 MB file | **PASSED** | 0.34 s, froze about 20 ms |
| LIVE-06 | Append to a 10 MB file | **PASSED** | 0.58 s, froze about 0.26 s |

### Limits of this run

- Files over 10 MB, Windows 7 and Windows 11 were not tried.
- The writer was a script, not an AI assistant.

## Run MD11-2026-12-27: first-start question and new Markdown features (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script in Windows Sandbox |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox on the Windows 11 test PC, build 26100, networking off. Smart App Control turned off inside the Sandbox only, with the owner's approval |
| **Builds tested** | `ReadMD.exe` x64 and x86, unsigned, built on the development PC from the unpushed 1.1.0 changes |
| **Evidence** | Results file and screenshots from the Sandbox. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| MD11-01 | First start asks "Open .md files with ReadMD?" over the open file; **No** closes it and it is not asked again | **PASSED** | x64 and x86 |
| MD11-02 | After a crash, the report window comes first and the question follows | **PASSED** | x64 |
| MD11-03 | **Yes** when nothing else owns `.md` | **PASSED** | ReadMD said it opens `.md` files |
| MD11-04 | **Yes** leads to the Settings instructions when another app owns `.md` | **NOT RUN** | The Sandbox could not be set up so that another app truly owned `.md`; this path is the existing File menu item |
| MD11-05 | Front matter, highlight, superscript, subscript, underline, keys, emoji, code colours (C, Python, HTML) and HTML paragraphs are drawn | **PASSED** | Screenshots, x64, light and dark |
| MD11-06 | A fold-out section opens and closes when its line is clicked | **PASSED** | x64, light and dark |
| MD11-07 | Core tests with AddressSanitizer: parsing, UTF-16 and 6000 random inputs | **PASSED** | |

### Findings

- MD11-F1: a linked picture or bold text at the start of an HTML paragraph lost its link or style. Found by MD11-07 and fixed the same day.
- `align="center"` in HTML is ignored; the text stays on the left.

### Limits of this run

- Not tried: the Store package, Windows 7 and 10, the installer with this build, Android, and large documents on screen.
- The screenshots ran on the build before the MD11-F1 fix; the core tests ran after it.

## Run PRN-2026-12-27: Print and Page setup (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script in Windows Sandbox |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox on the Windows 11 test PC, build 26100, networking off. Smart App Control turned off inside the Sandbox only, with the owner's approval. Microsoft Print To PDF driver added inside the Sandbox, printing to a file |
| **Builds tested** | `ReadMD.exe` x64 (790,528 bytes) and x86 (693,248 bytes), unsigned, built on the development PC from the unpushed 1.1.0 changes |
| **Evidence** | Results file, PDFs and screenshots from the Sandbox. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PRN-01 | Print opens the Windows print dialog, with printer, pages, copies and Preferences | **PASSED** | x64; screenshot |
| PRN-02 | A4 portrait: a long document with headings, code, emoji, a picture, task list, table and footnote | **PASSED** | x64; 6 pages, light colours, closed section printed open, text selectable |
| PRN-03 | A4 landscape, taken from the saved page setup | **PASSED** | x86; 8 pages |
| PRN-04 | Page Setup opens; landscape and margins are saved | **PASSED** | x64 |
| PRN-05 | Text lines and table rows are not cut between pages | **PASSED** | After the fix for PRN-F1 |

### Findings

- PRN-F1: a table row was split across two pages. Found by PRN-02, fixed and reprinted the same day.
- Emoji print as black outlines, not in colour.
- Text copied from the PDF puts superscripts and subscripts out of order.
- A table's header row is not repeated on the next page. There are no page numbers.

### Limits of this run

- Not tried: a physical printer, page ranges, more than one copy, Letter paper, margins typed by hand, Windows 7 and 10, the Store package, and very large documents.
- An earlier Sandbox run listed this PC's printers inside the Sandbox. The job went only to the test PDF printer; later runs had printer sharing off.

## Run TXT-2026-12-27: text and log files, and page numbers (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script in Windows Sandbox |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox on the Windows 11 test PC, build 26100, networking and printer sharing off. Smart App Control turned off inside the Sandbox only, with the owner's approval. Microsoft Print To PDF driver added inside the Sandbox, printing to a file |
| **Builds tested** | `ReadMD.exe` x64 (797,184 bytes) and x86 (697,856 bytes), unsigned, built on the development PC from the unpushed 1.1.0 changes |
| **Evidence** | Results files, PDFs and screenshots from the Sandbox. They are not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| TXT-01 | A `.txt` file with `#`, `*`, HTML tags, an emoji name and extra spaces shows exactly as typed | **PASSED** | x64 |
| TXT-02 | A `.log` file in the old Windows code page shows accented letters and the pound sign | **PASSED** | x64; after the fix for TXT-F1 |
| TXT-03 | The Print window has a **Page numbers** box; ticking it prints numbers at the bottom right | **PASSED** | x64; 5 pages |
| TXT-04 | The choice is remembered, and unticking it prints no numbers | **PASSED** | x64 and x86 |
| TXT-05 | No slivers of another page's line, and no empty last page | **PASSED** | After the fix for TXT-F3 |
| TXT-06 | Core tests with AddressSanitizer: parsing, plain text and 6000 random inputs | **PASSED** | |

### Findings

- TXT-F1: old code page letters showed as replacement characters. Fixed the same day.
- TXT-F2: the Page numbers box did not appear, then its tick was not saved. Both fixed the same day.
- TXT-F3: slivers of the previous page's last line at the top of a page, and an empty extra page. Found by TXT-03, fixed the same day.

### Limits of this run

- Some script runs reported one print as failed because the Print window did not have the keyboard when the script pressed Enter; this is a fault of the test script.
- Not tried: a physical printer, page ranges, a large log file, a log that grows while open, Windows 7 and 10, the Store package and Android.

## Run PRB-2026-12-27: printing large files, and the frozen feedback window (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-27 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script in Windows Sandbox |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox with 8 GB of memory on the Windows 11 test PC (16 GB), networking and printer sharing off. Smart App Control turned off inside the Sandbox only, with the owner's approval. Microsoft Print To PDF, printing to a file |
| **Builds tested** | `ReadMD.exe` x64 (797,184 bytes) and x86 (698,880 bytes) with the feedback fix, unsigned; an earlier 1.1.0 x64 build without the fix for comparison |
| **Test files** | Generated: Markdown of 5 MB and 50 MB (headings, styled text, emoji names, lists, tables, code) and log files of 5 MB and 50 MB |
| **Evidence** | Results, progress logs, Windows print events, PDFs and screenshots. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PRB-01 | Send Feedback to a server that never answers, build without the fix | **FAILED** | The window stopped responding, as the owner saw |
| PRB-02 | The same with the fix, x64 and x86 | **PASSED** | Window answered 8 of 8 checks, Send greyed out, "could not be sent" after 32 s |
| PRB-03 | Print a 5 MB log to PDF | **PASSED** | 1,919 pages. Not responding for 34 s, finished in about 3 minutes |
| PRB-04 | Print a 50 MB log to PDF | **PASSED** | 18,805 pages. Not responding for 5.4 minutes, finished in about 30 minutes, ReadMD peak 278 MB |
| PRB-05 | Print a 5 MB Markdown file to PDF | **FAILED** | 1,205 of 3,861 pages. Not responding for 1.6 to 1.8 minutes (two runs) |
| PRB-06 | Print a 50 MB Markdown file to PDF | **FAILED** | 1,103 of 38,157 pages. Not responding for about 15 minutes (two runs), ReadMD peak 785 MB |

### Findings

- PRB-F1: Send Feedback did the network request on the window's own thread. Fixed. The case where the report leaves but no answer comes back (a new message says it may have arrived) was not exercised.
- PRB-F2: for both Markdown files Windows' PDF printing ran out of memory (error 0x8007000E, print events 824 and 372) after ReadMD had handed over the document. ReadMD shows no error and a shortened PDF is left. Open. The cause has not been looked for.
- PRB-F3: during a long print the window does not respond, with no progress and no Cancel. Open.

### Limits of this run

- Not tried: a physical printer or another PDF driver, a PC with more memory, x86 printing of large files, the size at which Markdown printing starts to fail.
- The PDFs were not looked through page by page; page counts come from Windows' print events and the log PDFs.

## Run PRF-2026-12-28: fixes for printing long documents (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-28 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script in Windows Sandbox |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox with 8 GB of memory on the Windows 11 test PC, networking and printer sharing off. Smart App Control turned off inside the Sandbox only, with the owner's approval. Microsoft Print To PDF, printing to a file |
| **Builds tested** | `ReadMD.exe` x64 and x86, unsigned, from the unpushed 1.1.0 changes (final sizes 803,328 and 704,000 bytes) |
| **Evidence** | Results, PDFs and screenshots from the Sandbox. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PRF-01 | 314 pages with many emoji, before the fix | | PDF printer used 2,681 MB; reusing fonts did not help (2,588 MB) |
| PRF-02 | The same with emoji drawn as shapes, x64 and x86 | **PASSED** | 329 MB and 326 MB |
| PRF-03 | 170 pages of Chinese text | **PASSED** | 302 MB |
| PRF-04 | The 5 MB Markdown file that failed in PRB-05 | **PASSED** | All 3,861 pages, PDF printer 4,930 MB, 8.5 minutes, window answered throughout. The warning for long documents was shown |
| PRF-05 | Another 5 MB Markdown file, 6,295 pages | **PASSED** | PDF printer 7,624 MB, 19 minutes, window answered throughout |
| PRF-06 | Cancel while pages are prepared | **PASSED** | Nothing sent to the printer, ReadMD's window usable again |
| PRF-07 | Cancel while pages are printing | **PASSED** | No print job or file left, ReadMD's window usable again |
| PRF-08 | Emoji on the printed page; page count asked above 50 pages | **PASSED** | Emoji drawn in one colour, as before |

### Findings

- PRF-F1: the emoji font made Windows' PDF printer keep about 8 MB for every page. Fixed by drawing emoji as shapes; printed emoji can no longer be searched or copied as text.
- PRF-F2: ordinary formatted text still costs about 1.2 MB a page inside the PDF printer, so very long documents can run out of memory and lose pages with no error. Open; ReadMD warns above 3,000 pages.

### Limits of this run

- The 50 MB Markdown file was not printed again; at about 38,000 pages it is expected to fail on this machine.
- The warning text was added after PRF-02 to PRF-07 ran; PRF-04 and the x86 run used the final build.
- Not tried: a physical printer or another PDF driver, Windows 7 and 10, page ranges, several copies, page numbers together with these changes.

## Run AND11-2026-12-29: Android app with the Windows 1.1.0 features (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-28 to 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script over adb |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Android emulator, Android 16 (API 36), x86_64, 420 dpi, on the Windows 11 test PC |
| **Builds tested** | Debug APK, and the release APK signed with the local debug key |
| **Evidence** | Screenshots on the test PC. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| AND11-01 | `assembleDebug`, `lintDebug`, `assembleRelease` | **PASSED** | Lint warnings only, no errors. Signed release APK 1.7 MB |
| AND11-02 | Front matter box, highlight, sub and superscript, underline, `<mark>`, emoji names, strikethrough, footnotes | **PASSED** | |
| AND11-03 | Lists, task lists, note box, rules, small table | **PASSED** | |
| AND11-04 | Code colouring with sideways scrolling | **PASSED** | |
| AND11-05 | Folded sections: closed and open at start, tap to open and close, a link into a closed one opens it | **PASSED** | Find does not look inside closed sections |
| AND11-06 | Link to another `.md` file and Back; link to a heading | **PASSED** | |
| AND11-07 | `.txt` and `.log` as typed, including a Windows-1252 file and tabs; 6,000-line log | **PASSED** | Two faults found and fixed first: AND11-F1 |
| AND11-08 | A `.txt` shared to ReadMD from the Files app | **PASSED** | |
| AND11-09 | Reload after a line is added to the open file | **PASSED** | |
| AND11-10 | Print: page setup, preview, page numbers, folded sections printed open, saved as PDF | **PASSED** | |
| AND11-11 | Long documents in the print preview: 15 pages of text, 151 pages of log | **PASSED** | Lines are not cut between pages |
| AND11-12 | Backing out while a long document is being prepared for printing | **PASSED** | No crash, reader usable |
| AND11-13 | Default-app question and welcome file | **PASSED** | Temporary build that skipped the check for another app: the emulator has no other app for `.md` |
| AND11-14 | Send feedback: empty comment refused, report received | **PASSED** | Temporary build pointed at a stand-in on the test PC. Nothing was sent to the live server |
| AND11-15 | Send with no network; Copy; Open email with no email app | **PASSED** | |
| AND11-16 | Crash report after a forced Java crash and a forced native crash | **PASSED** | Native crash also on the release build |
| AND11-17 | Dark theme and landscape | **PASSED** | |
| AND11-18 | Home screen with logo and tagline: light, dark, landscape, scrolling | **PASSED** | |
| AND11-19 | Share from the reader menu and from the recent list | **PASSED** | Offered Messaging and Bluetooth; ReadMD leaves itself out of the list |

### Findings

- AND11-F1: text files were first drawn in a grey code box, and tabs were one space wide. Both fixed and retested.

### Limits of this run

- Android 8.0 (the oldest supported) and a real phone or tablet were not tried.
- No real printer. No report was sent to the live report server.
- The case where another app already opens `.md` files was not tried.

## Run TRY-2026-12-29: installer and main 1.1.0 features, watched by the owner (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script inside Windows Sandbox, with the owner watching |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (Windows 10.0.26100), 125% display scaling, no network. Smart App Control turned off inside the Sandbox only |
| **Build tested** | `ReadMD-Setup.exe` 1.1.0, x64, unsigned, built on the test PC |
| **Evidence** | Screenshots on the test PC. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| TRY-01 | Installer window, install for one user | **PASSED** | |
| TRY-02 | A `.md` file opens with ReadMD after installing | **PASSED** | |
| TRY-03 | Front matter, highlight, sub and superscript, underline, keys, emoji, code colouring, table, task list, note box | **PASSED** | |
| TRY-04 | Folded section opens with a click | **PASSED** | |
| TRY-05 | Print to PDF with page numbers | **PASSED** | Emoji print in black and white |
| TRY-06 | The **Page numbers** box in the Print window | **FAILED** | TRY-F1 |
| TRY-07 | Send feedback with no network | **PASSED** | Says it could not be sent; the window keeps responding |
| TRY-08 | Page setup window | **PASSED** | Opened and closed; no setting changed |
| TRY-09 | A `.log` file is shown as typed | **PASSED** | |

### Findings

- TRY-F1: the label reads "Page nu" until the box is clicked, in a different font from the rest of the window. The window holds 29 copies of the box, one on top of another. Open (WIN-061).

### Limits of this run

- One display scaling (125%). No real printer. Windows 7 and 8.1 were not part of this run.

## Run PNB-2026-12-29: fix for the Page numbers box in the Print window (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script inside Windows Sandbox, with the owner watching |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Machine** | Windows Sandbox (Windows 10.0.26100), 125% display scaling, no network. Smart App Control turned off inside the Sandbox only |
| **Build tested** | `ReadMD.exe` 1.1.0, x64 and x86, unsigned, built on the test PC |
| **Evidence** | Screenshots on the test PC. Not stored in the repository |

### Cause of TRY-F1

A temporary logging build showed that the box was added from the dialog's message callback while the page was still being built. Creating the box sends a message to the same callback before the box had been noted, so another was created, about thirty deep. At that moment the other controls had no font yet and the collate picture did not exist. That picture reaches down over the box and painted over its label.

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PNB-01 | One box in the Print window, x64 and x86 | **PASSED** | |
| PNB-02 | Label shown in full, in the same font as the rest, before any click | **PASSED** | |
| PNB-03 | Ticked with Alt+N and printed to PDF | **PASSED** | PDF written; the page number was not read back in this run |
| PNB-04 | The tick is remembered when the window is opened again | **PASSED** | |
| PNB-05 | Box ticked on first use; Cancel saves nothing; unticking and printing is remembered (x64) | **PASSED** | Default changed after PNB-01 to PNB-04 |

### Limits of this run

- One display scaling (125%) and one printer, so changing printer was not tried. Windows 7 and 8.1 were not part of this run.

## Run PND-2026-12-29: page numbers ticked by default on Android and Linux (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Machine** | Android emulator, Android 16 (API 36), x86_64. Linux: Ubuntu 24.04 in Docker on a virtual screen (Xvfb). Both on the Windows 11 test PC |
| **Builds tested** | Android debug APK and Linux build from the branch of pull request 31 |
| **Evidence** | Screenshots on the test PC. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PND-01 | Android: **Page numbers** on at first use | **PASSED** | |
| PND-02 | Android: the print preview shows the page number | **PASSED** | One-page document |
| PND-03 | Android: off is remembered after printing | **PASSED** | |
| PND-04 | Linux: `linux/test.sh` (core tests, view tests, smoke test, package) | **PASSED** | |
| PND-05 | Linux: one **Page numbers** box in the Print window, ticked at first use | **PASSED** | |
| PND-06 | Linux: unticked is remembered after printing | **PASSED** | |
| PND-07 | Linux: printed to PDF with the box ticked | **PASSED** | Two pages, numbered 1 and 2 |

### Limits of this run

- No real Android device, Linux desktop or printer. The Mac app was not run; only its build is checked.

## Run PSZ-2026-12-29: paper size in Page setup on Android (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Machine** | Android emulator, Android 16 (API 36), x86_64, on the Windows 11 test PC |
| **Build tested** | Android release build from the branch of pull request 31, signed with a test key |
| **Evidence** | Screenshots on the test PC. Not stored in the repository |

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PSZ-01 | **Paper size** list under **Page numbers**: A4, A5, Letter, Legal | **PASSED** | |
| PSZ-02 | Size before any choice | **PASSED** | Letter, as the emulator is set to the United States. A4 elsewhere was not tried |
| PSZ-03 | A5 chosen: Android's print screen starts on ISO A5 | **PASSED** | Two-page document |
| PSZ-04 | The choice is remembered after the app is restarted | **PASSED** | |

### Limits of this run

- No real printer. The same build was installed on an Android 10 phone for the owner to test; no result is recorded here.

## Run PSZ2-2026-12-29: Android's full list of paper sizes in Page setup (1.1.0, not released)

| | |
|---|---|
| **Date** | 2026-12-29 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.6), by script |
| **Verified by** | Owner sign-off: ____________  Date: __________ |
| **Machine** | Android emulator, Android 16 (API 36), x86_64, on the Windows 11 test PC |
| **Build tested** | Android release build from the branch of pull request 31, signed with a test key |
| **Evidence** | Screen text read by script on the test PC. Not stored in the repository |

The owner asked for the same list as Android's print screen, in place of the four sizes in run PSZ-2026-12-29.

### Results

| ID | What was tested | Result | Notes |
|---|---|---|---|
| PSZ2-01 | **Paper size** has the same sizes as Android's print screen | **PASSED** | 93 sizes, matched by name. The order differs for a few North American and Japanese sizes |
| PSZ2-02 | ROC 8K chosen: Android's print screen starts on it | **PASSED** | |
| PSZ2-03 | The choice is remembered after the app is restarted | **PASSED** | |

### Limits of this run

- No real printer. A printer may offer fewer sizes than **Save as PDF**. The same build was installed on an Android 10 phone for the owner to test; no result is recorded here.

**Owner's test, 2026-12-29:** the owner tried the build from run PSZ2-2026-12-29 on an Android 10 phone and reported that it looks good. Individual cases were not recorded.

**Owner's test, 2026-12-29:** the owner tried the Windows 1.1.0 installer built from merged `main` in Windows Sandbox (Smart App Control and User Account Control prompts off inside the Sandbox), with four sample files (features, a long document, a text file and a log), and reported that all was good. Individual cases were not recorded.

**Owner's test, 2026-12-30:** the owner tried `ReadMD-Setup.exe` from the `v1.1.0` draft release (tag on commit `7e27cd8`, built by GitHub, checksum matching) in Windows Sandbox, with Smart App Control and User Account Control prompts off inside the Sandbox and no network, and reported that all was good. Individual cases were not recorded.

**Run PDN-2026-12-30, the PDF takes the document's name (Windows 1.1.1, not released):** x64 build from this PC in Windows Sandbox, with Microsoft Print to PDF on its usual port. Printing `Trip planner.md` opened one box, **Save as PDF**, with `Trip planner` filled in; saving wrote `Trip planner.pdf` and no second box appeared; **Cancel** wrote nothing and ReadMD stayed open. Print was started with the menu command, not the keyboard. The Android app built and passed lint but the save screen was not tried. Linux and Mac were not built at that point.

Later the same day, Linux in Docker (Ubuntu 24.04): `linux/test.sh` passed, and on a virtual screen **Print to File** offered `Trip planner.pdf` for `Trip planner.md`. Saving from that window was not tried.

**Run SIG-2026-12-30, installer and report windows before applying to SignPath:** `ReadMD-Setup.exe` 1.1.0 as released (checksum matching) in a new Windows Sandbox with no network and Smart App Control off inside it.

- Installer window: name, version, three choices, "Adds ReadMD to the Start menu. Remove it any time, like any other app." and "Free software under GPL-3.0. Privacy: readmd.org/privacy".
- `ReadMD.exe`, `Uninstall.exe` and the installer carry product name ReadMD and version 1.1.0.
- Crash report (after `--crash-test`), **Send Feedback** and **Report a Problem** state that sending is anonymous and show the details that go with it. Nothing was sent. **About** names the licence and privacy pages.
- Removing asked first, then reported "ReadMD was removed."; the program folder, Start menu shortcut and uninstall entry were gone. Left behind: the saved crash report in `%LOCALAPPDATA%\ReadMD\Crashes`, the settings key `HKCU\Software\ReadMD` and the temporary copy of the uninstaller.
- The screen could not be captured during removal, so those two boxes were read as text.
