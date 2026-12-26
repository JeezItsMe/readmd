# ReadMD

A free, open-source, super lightweight Markdown reader for desktop and mobile. Website: https://readmd.org

This file holds the settled decisions and the project-wide to-dos. Each platform has its own checklist:
[core](core.md) · [website](website.md) · [windows](windows.md) · [android](android.md). Linux, macOS and iOS get theirs when they start.

---

## Decisions (2026-12-07)

**Name and domain.** The name is ReadMD, styled exactly like that, and the domain is readmd.org. Similar names exist (the commercial "Read.md" app, and iPriyadarshi/ReadMD on Android). We keep the name anyway and aim to do it better.

**One native app per platform.** No frameworks (Tauri, Electron, Flutter) and no webview. Zero runtime dependencies, like Notepad: ReadMD draws Markdown itself with each OS's own drawing APIs. Why: the apps must keep working and stay buildable even if third-party projects disappear.

**Languages.**
| Part | Language |
|---|---|
| Shared core (parsing, layout, search, TOC) | C++17 |
| Windows | C++17 + Win32 + Direct2D/DirectWrite |
| Linux | C++17 + GTK 4 (C API) |
| macOS / iOS | Swift, calling the core through a plain C interface |
| Android | Kotlin, calling the core through JNI |

- C++ rules: no exceptions, no RTTI, standard library containers, automatic cleanup with RAII.
- Parser: [md4c](https://github.com/mity/md4c) (MIT), our own copy in `core/third_party/md4c`. It must pass the CommonMark and GFM spec tests and be fuzzed.
- Ruled out: Pascal (existing parsers are deprecated or incomplete), C# and F# (need .NET), Rust and Go (need Windows 10+).

**Windows.** Supports 7 SP1, 8, 8.1, 10 and 11, as a single `ReadMD.exe`. Distributed as a custom C++ `ReadMD-Setup.exe`, a portable zip and the Microsoft Store, with `.msi` and winget later.

**Code signing.** Every file we ship is signed through SignPath Foundation. No unsigned releases: Windows 11 Smart App Control blocks them outright, as we saw with Tinta's unsigned exe. The one exception is the first GitHub pre-release, which SignPath requires before it will take a project on; it is marked unsigned and the website does not link to it. Until SignPath approves the project, the Store build (signed by Microsoft) is the safe way to distribute.

**One design system.** Colours, text sizes and spacing live in the core (`core/include/readmd/theme.h`) so every app looks the same. The document text uses the same fonts everywhere, from `core/fonts/`: Red Hat Text, and Red Hat Mono for code. On Windows, menus, dialogs and other window parts keep the native Windows font.

**License.** GPL-3.0 (`LICENSE`) plus an App Store exception (`LICENSE-EXCEPTION.md`, an additional permission under GPL v3 section 7). Nobody can make a closed-source copy, and the app can still ship on the Apple, Microsoft and Google stores. Contributions come in under the same terms. md4c's MIT license is compatible. The ReadMD name and domain aren't covered by the license.

**Repo.** One repo for every platform (`core/`, `windows/`, `linux/`, `apple/`, `android/`, `website/`): `JeezItsMe/readmd`, **private until ReadMD is ready**. Then it becomes public, possibly with the early history squashed first.

**Reference.** [Tinta](https://github.com/oipoistar/tinta) (MIT) uses the same Windows stack. ReadMD stands out with Windows 7/8 support, native apps on every platform, and staying a pure, small reader.

## How we work

- **Code goes through a pull request:** a branch, a pull request, the checks pass, then merge. **Documentation only** may go straight to `main`.
- **GitHub runs the checks for what changed** (`.github/workflows/`):

| Changed | Checks |
|---|---|
| `core/` | Core tests, Windows build and tests, Android build and lint |
| `windows/` | Windows build, smoke test, silent install and uninstall |
| `android/` | Android build and lint |
| Documentation | None |

- **Before changing the app, installer, website or release steps,** read [Signing readiness](#signing-readiness-signpath) and keep every ticked line true.
- **A fixed bug gets a test** in the core tests or the smoke test. A test for a bug that is still open is marked as expected to fail, and the fix removes the mark.
- The checks do not judge how things look: try each release by hand.
- While the repo is private GitHub cannot enforce this. When it goes public, protect `main` (path-filtered checks that are skipped would block a required check, so plan for that).

---

## Project to-dos

### Done
- [x] Name, domain, decisions, license, private repo (2026-12-07)

### Repo
- [x] `README.md` for the repo: what ReadMD is, status, link to readmd.org. Its Status table is updated whenever a milestone or checklist section is finished.
- [x] `.gitattributes` (line endings) and `.editorconfig`

### Accounts
- [x] **Publisher name: "Rays Studio"** (2026-12-08), the same on every store so it can cover future apps too. The app itself is listed as "ReadMD".
- [x] Microsoft Store developer account (individual, via storedeveloper.microsoft.com): identity verified (2026-12-08)
- [x] Microsoft Store: publisher display name "Rays Studio" set, and the app name **"ReadMD" reserved as an MSIX product** (2026-12-08). The `.exe`/`.msi` downloads are a separate channel (readmd.org / GitHub), not a Store product.
- [x] Google Play Console account created as "Rays Studio" (2026-12-08)
- [ ] Google Play: finish identity verification and plan the app ID (e.g. `org.readmd.app`)
- [ ] Apple Developer Program ($99/year), when the Mac/iOS apps start
- [ ] SignPath Foundation: apply once the repo is public and has a first release
- [x] `hello@readmd.org` (Cloudflare Email Routing to your inbox, send-as from Gmail): set up and tested (2026-12-13)
- [ ] Tip page for the website's "Buy me a coffee" button: set it up (Ko-fi with Stripe, paying into Wise, is the suggested route), then put its address in `website/_redirects`

### Launch (readmd.org is live, with the code signing policy, since 2026-12-26)
In order, for code signing:
- [ ] Make the repo public (see Before going public below)
- [ ] First release on GitHub, unsigned, built by GitHub Actions
- [ ] Apply to SignPath Foundation
- [ ] Add the SignPath signing step to the build and release signed files

#### Signing readiness (SignPath)
From [SignPath's terms](https://signpath.org/terms), checked 2026-12-26. **A ticked line must stay true:** check this list before changing the app, installer, website or release steps, and again before applying.

Done:
- [x] Open source licence with no proprietary parts: GPL-3.0 with App Store exception; md4c is MIT
- [x] Licence notices travel with the program: `LICENSES.txt` is installed with the app and packed in the Store package
- [x] About box: version, licence and privacy links
- [x] Installer says what it adds before installing and where the privacy policy is; file association is a checkbox
- [x] Can be uninstalled: `Uninstall.exe` and Windows Settings, tested on every build
- [x] One product name and version on every program: `windows/src/version.h` (plus the numeric `FILEVERSION` lines in both `.rc` files); GitHub checks it
- [x] Privacy policy matches what the app does: nothing is sent on its own, reports go only by the user's own email
- [x] Code signing policy page: required wording, roles with names linked to GitHub, privacy statement; linked from the home page and release notes
- [x] Built from our source by GitHub-hosted runners; a version tag makes the draft release
- [x] What ReadMD does is described on readmd.org and in the README
- [x] Two-factor sign-in on GitHub

Open:
- [ ] Ask SignPath whether the App Store licence exception is acceptable
- [ ] Make the repo public, then point the website's `/get/source` link at it (it goes to the licence page for now)
- [ ] Publish the first pre-release on GitHub (they only take released projects)
- [ ] Verifiable reputation (their judgement, no stated threshold): see the list below
- [ ] SignPath account with two-factor sign-in, and manual approval of every signing
- [ ] Look at the installer text and the feedback and crash report window on screen

Before applying to SignPath, so the project can be verified (they ask for a "verifiable reputation" and give no threshold). The front page is the repo's `README.md`; readmd.org stays the site for users:
- [x] `README.md` as the project front page: what ReadMD is, screenshots (`branding/store/`), link to readmd.org, how to get it, how to build it
- [x] Repo settings: description, website readmd.org, topics, Issues turned on
- [x] Short `SECURITY.md` (report privately to hello@readmd.org) and `CONTRIBUTING.md`, plus issue templates and labels
- [ ] Once the Microsoft Store listing is live, link it from the README (probably the strongest outside evidence)

Website:
- [ ] Downloads live: put the real addresses in `website/_redirects`, publish checksums, then remove the "Coming soon" stamp (the `soon` wrapper in `website/index.html`) and give the buttons their links back (`<a class="get" href="/get/<platform>">`)
- [ ] Recount the prompts on the Author page and remove the red highlight (`update-me` in `website/author.html`)

### Branding
- [x] App icon chosen (2026-12-07): white page with a monospace ".md" on a blue tile (`#3451d1`). Master file: `branding/icon.svg`; other drafts in `branding/icon-options/`. Every platform's icons are made from the master.
- [x] Logo chosen (2026-12-07): `branding/logo.svg`, the icon's page beside "Read" over "MD" on a wide blue tile. Typeface Red Hat Mono (SIL Open Font License): "MD" Bold, "Read" Medium shrunk to the same width. Letters are outlines, so no font is needed. App icons and favicons use only the icon, never the logo. Drafts in `branding/logo-options/`.
- [ ] Icon sets for every platform. At 16 px the ".md" is too small to read; if needed, use `branding/icon-options/f-mono-md.svg` (big ".md" on the tile) for the smallest sizes.
- [ ] Colors and typography for the website and store listings
- [ ] One-line and one-paragraph descriptions, reused everywhere

### Crash reports and feedback (every app)
Windows first: [Milestone 8](windows.md#milestone-8-crash-reports-and-feedback). The other apps follow the same rules.
- [ ] Every app collects its own crash reports and sends them only with the user's consent, never with document content
- [ ] Every app has menu entries for Send Feedback (comments and suggestions) and Report a Problem
- [ ] One place receives reports and feedback from all apps (to be decided)
- [ ] The privacy policy covers both

### Going public
- [ ] Decide whether to squash early history
- [ ] Flip the repo to public and pin it on your profile
