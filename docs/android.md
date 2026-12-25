# Android app checklist

Kotlin + Android's own views (no WebView, no Jetpack Compose). Calls the shared C++ core through JNI.

**Goal:** the snappiest reader: tap a file, read it, close it.

## Speed rules
- No third-party or support libraries; unused code stripped from release builds
- One screen, straight to the document: no splash screen of our own, accounts, ads or analytics
- Draw the first screenful first, lay out the rest in the background
- Nothing left running after closing

## Decisions
- [x] Oldest Android supported: 8.0
- [ ] App ID, permanent once published (proposed: `org.readmd.app`)
- [x] Line layout in Kotlin, using Android's text engine; the core does parsing and the design values (find and contents are in Kotlin, which compares all languages correctly)

## Setup
- [x] Android Studio, SDK and emulator installed
- [x] Install the NDK and CMake
- [x] Install the SDK platform Google Play requires (Android 16, API 36)
- [x] `android/` folder: Gradle project, Kotlin app, `.gitignore` entries
- [x] JNI bridge to `core/`
- [ ] A real phone for testing (USB debugging on)

## Milestone 1: first pixels
- [x] Open a `.md` file from inside the app (system file picker)
- [x] "Open with ReadMD" and "Share to ReadMD" from other apps
- [x] Parse with the core, draw headings and paragraphs
- [ ] Smooth scrolling
- [ ] Measure the time from tap to text on screen

## Milestone 2: full rendering
- [x] Bold, italic, strikethrough, inline code
- [ ] Lists and task lists
- [ ] Block quotes and note boxes
- [x] Code blocks (sideways scrolling)
- [x] Tables (sideways scrolling for wide ones)
- [x] Images: `data:` pictures, and files next to the document after the reader picks the folder. Web pictures are not fetched (no internet permission); a tap opens them in the browser
- [ ] Images: SVG (Android has no built-in reader); animated GIFs show the first frame
- [ ] Links: web links open in the browser, `#heading` links jump, links to other `.md` files
- [ ] Footnotes and horizontal rules

## Milestone 3: reader features
- [ ] Decide: should menus, buttons and settings use the phone's own font, keeping Red Hat for the document text only (as on Windows)?
- [x] Reader bar while a page is open: find, contents, text size, settings
- [x] Settings screen (theme, text size, font, keep screen on, clear recent files, about)
- [x] Home page with recent files
- [x] Text selection, copy, select all and share
- [x] Light, dark and follow-system themes
- [ ] Text size and pinch zoom (pinch built, needs testing on a real device)
- [x] Table of contents
- [x] Find in document: highlight matches, next and previous
- [x] Recent files
- [x] Keep the reading position on rotation and app switching
- [ ] Back gesture, and content that fits around the system bars and camera cutout
- [ ] Tablets, foldables and landscape

## Quality
- [x] No internet permission (privacy promise)
- [ ] Fast and light on low-end phones
- [ ] Huge files stay responsive
- [ ] UTF-8, UTF-16 and broken text files don't crash it
- [ ] TalkBack (screen reader) support and large system fonts
- [x] Native code works on phones with 16 KB memory pages
- [ ] Test on the oldest and newest supported Android
- [ ] Automatic builds on GitHub

## Accounts
- [x] Google Play Console account created as "Rays Studio" (2026-12-08)
- [ ] Finish Google Play identity verification
- [ ] Check Google's developer verification rules for APKs installed outside Play
- [ ] Line up at least 12 testers (new personal Play accounts need them for 14 days)

## Release
- [ ] App icon in Android's formats (from `branding/icon.svg`)
- [ ] App signing key, stored safely and backed up
- [ ] Privacy policy page on readmd.org
- [ ] Play listing: description, screenshots, feature graphic, Data safety form ("no data collected"), content rating
- [ ] Closed test with 12+ testers for 14 days, then production
- [ ] APK on GitHub Releases
- [ ] F-Droid submission (no Google libraries)
- [ ] Update the README Status table and website

## Build

Needs Android Studio's SDK with platform 36, NDK 29.0.14206865 and CMake 3.31.6, plus Java 17. From `android/`:

```powershell
.\gradlew assembleDebug
```

The app is `android/app/build/outputs/apk/debug/app-debug.apk`. `assembleRelease` makes the small, unsigned release build.

## Tested so far (2026-12-12)

Android 16 emulator only, not a real phone and not Android 8.0: home page and recent files, open from the file picker, open and share by intent, a 2 MB file (first build), bold and other inline styles, selection with handles, find, contents, settings (theme, text size, font), saved reading place, rotation (first build), Bangla, Arabic and emoji. Added 13/12/2026: tables (alignment, wide, 8,000 rows), code scrolling, find and selection inside a table, pictures (`data:`, web placeholder, next to the file after choosing the folder), dark mode, a 2 MB file. Not tested: pictures in a file opened from another app, pictures from cloud storage, pinch zoom, copy and share of a selection, links opening a browser, keep screen on.
