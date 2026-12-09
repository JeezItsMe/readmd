# ReadMD test report (user acceptance testing)

The record of what was tested, on what, by whom and with what result. Failures are kept in the table, with the fix, so the history stays honest. New test runs are added as new sections at the bottom of the Windows 7 section, or as new sections for other platforms. The to-do list stays in [windows.md](windows.md) and the other platform checklists.

**Result words:** **PASSED**, **FAILED** (a real problem, listed under "Failures found and fixed"), **NOT RUN** (with the reason).
**Performed by** means who ran the test. **Verified by** means who has checked the result themselves. Verification is still empty on purpose until the project owner has looked.

## Run W7-2026-12-09: Windows 7 (x64 and x86)

| | |
|---|---|
| **Date** | 2026-12-09 |
| **Performed by** | Claude Code (AI assistant, model Claude Sonnet 5.5), driving the virtual machine through Hyper-V keyboard, mouse and screenshot control, with the project owner watching and giving instructions |
| **Verified by** | Not yet verified by a person. Owner sign-off: ____________  Date: __________ |
| **Machine** | Hyper-V virtual machine on a Windows 11 PC. No GPU, no network, 1024×768, UK keyboard layout |
| **Windows** | Windows 7 Ultimate with Service Pack 1, build 6.1.7601, 64-bit. Installed from an unofficial July 2015 image that Microsoft did not publish; used only inside this offline VM |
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
- The Windows 7 image is unofficial and was used only in an offline VM. A run on a real Windows 7 PC, or on an official image, would be stronger evidence.
- The virtual machine has no real graphics card (Direct2D draws in software), no touch screen, and one monitor. Multi-monitor scaling is not covered.
- The Windows 11 tests of Milestones 1 to 3 (Windows Sandbox) are recorded as ticks in [windows.md](windows.md) and are not repeated here.
