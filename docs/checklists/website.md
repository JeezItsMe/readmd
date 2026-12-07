# Website checklist (readmd.org)

Plain static site (HTML/CSS, no framework) in `website/` in this repo.

## Setup
- [ ] Choose hosting. Cloudflare Pages is suggested: you already use it, it's free, and it can deploy from this private repo.
- [ ] Point readmd.org's DNS at Cloudflare (change nameservers at the registrar)
- [ ] Connect the Pages project: production branch `main`, output folder `website/`, no build step
- [ ] HTTPS on, redirect `www.readmd.org` → `readmd.org`
- [ ] Email routing: `hello@readmd.org` → your inbox

## Phase 1: "Coming soon" page (go live early)
- [ ] One page: logo, one-line description, "coming to Windows, Android, Mac, iOS and Linux", "free and open source"
- [ ] Favicon and social preview image (Open Graph) so shared links look good
- [ ] No trackers, no Google Fonts, no external scripts (fonts served from the site)
- [ ] Security headers (`_headers`)

## Phase 2: Launch site
- [ ] Home: what ReadMD is, screenshots, why it's different (tiny, no web engine, works offline, free forever)
- [ ] Download page: one button per platform, file sizes and checksums
- [ ] **Privacy policy (required by every app store):** ReadMD collects nothing
- [ ] Support / contact page
- [ ] Changelog / release notes
- [ ] Simple user guide: opening files, shortcuts, themes
- [ ] License page (GPL-3.0 + App Store exception) and link to source code
- [ ] Store badges (Microsoft Store, Google Play, F-Droid)

## Quality
- [ ] Works well on phones
- [ ] Light and dark mode
- [ ] Fast: tiny pages, compressed images
- [ ] Basic SEO: titles, descriptions, `sitemap.xml`, `robots.txt`
- [ ] Accessibility: alt text, contrast, keyboard navigation
