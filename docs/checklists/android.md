# Android app checklist

Kotlin + native Android drawing (no WebView). Calls the shared C++ core through JNI.

## Accounts
- [ ] **Find your Google Play Console account** (you think you opened one): which email, and is identity verification done?
- [ ] Note: new **personal** Play accounts must run a closed test with **at least 12 testers for 14 days** before publishing to everyone. Line up testers early.
- [ ] F-Droid: free, open-source app store, a natural fit for GPL. Plan for its build rules (no Google libraries).

## Setup
- [ ] Install Android Studio + NDK + CMake
- [ ] Choose the minimum Android version (e.g. Android 8.0, as PilcrowMD uses)
- [ ] `android/` folder: Kotlin app + JNI bridge to `core/`

## Milestone 1: first pixels
- [ ] Open a `.md` file from the Files app (Storage Access Framework)
- [ ] "Open with ReadMD" from other apps (file and share intents)
- [ ] Parse with the core, draw headings and paragraphs natively
- [ ] Smooth scrolling

## Milestone 2: full rendering and reader features
- [ ] Every Markdown element the core supports (same list as Windows)
- [ ] Text selection and copy
- [ ] Light, dark and follow-system themes
- [ ] Font size / pinch zoom
- [ ] Table of contents, find in document
- [ ] Recent files
- [ ] Tablets and landscape

## Quality
- [ ] No internet permission (privacy promise)
- [ ] Works on low-end phones
- [ ] TalkBack (screen reader) support

## Release
- [ ] App signing key, stored safely and backed up
- [ ] Play listing: icon, screenshots, description, privacy policy URL, Data safety form ("no data collected")
- [ ] Closed test with 12+ testers for 14 days → production
- [ ] F-Droid submission
- [ ] APK on GitHub Releases
