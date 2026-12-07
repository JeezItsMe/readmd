# Project checklist

## Foundations
- [x] Name: ReadMD (2026-12-07)
- [x] Domain: readmd.org (2026-12-07)
- [x] Architecture and language decisions → [DECISIONS.md](../DECISIONS.md)
- [x] License: GPL-3.0 + App Store exception
- [x] Private GitHub repo `JeezItsMe/readmd`
- [ ] `README.md` for the repo: what ReadMD is, status, link to readmd.org
- [ ] `.gitattributes` (line endings) and `.editorconfig`

## Accounts
- [ ] **Find the publisher account you already opened.** Which store is it (Google Play Console or Microsoft Partner Center)? Which email? Is identity verification complete?
- [ ] Microsoft Store: Partner Center developer account (individual registration is currently free; check before signing up)
- [ ] Google Play Console ($25 one-time)
- [ ] Apple Developer Program ($99/year), only when the Mac/iOS apps start
- [ ] SignPath Foundation: apply once the repo is public and has a first release
- [ ] Project email, e.g. `hello@readmd.org` (Cloudflare Email Routing to your inbox)

## Branding
- [ ] Logo and app icon (simple, readable at 16 px)
- [ ] Icon set for every platform: Windows `.ico` (16–256 px), Android adaptive icon, Store tiles
- [ ] Colors and typography for the website and store listings
- [ ] Short description (one line) and long description (one paragraph), reused everywhere

## Going public (when ReadMD is cooked)
- [ ] Decide whether to squash early history into one "Initial release" commit
- [ ] `CONTRIBUTING.md`: how to build, coding rules, GPL + exception terms
- [ ] `SECURITY.md`: how to report vulnerabilities privately
- [ ] `CODE_OF_CONDUCT.md`
- [ ] Issue templates and labels (`platform: windows`, `platform: android`, `core`, `website`, `bug`, `feature`)
- [ ] Flip the repo to public: Settings → Change visibility
- [ ] Pin the repo on your GitHub profile

## Later platforms
- [ ] Linux app (C++ / GTK 4): start its checklist
- [ ] macOS + iOS apps (Swift): needs a Mac, start its checklist
