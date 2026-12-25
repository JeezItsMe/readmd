# Website checklist (readmd.org)

Plain static site (HTML/CSS, no framework) in `website/` in this repo.

## Setup
- [x] Hosting: Cloudflare Pages (tried as a Worker first, then switched back on 2026-12-26)
- [x] Point readmd.org's DNS at Cloudflare (change nameservers at the registrar) (checked 2026-12-12)
- [x] Pages project `readmd` (`readmd-8sg.pages.dev`): production branch `main`, output folder `website/`, no build step. Custom domain `readmd.org`, live since 2026-12-26; repo files are not published
- [x] HTTPS on: `http://` goes to `https://`
- [x] `www.readmd.org` redirects to `readmd.org` (301 redirect rule, 2026-12-26)
- [x] Cloudflare Web Analytics off for readmd.org (it is added by default, and the privacy page says there are no scripts or analytics), checked 2026-12-26
- [x] Email routing: `hello@readmd.org` → your inbox (tested 2026-12-13)

### How to set up Cloudflare Pages (dashboard steps, done by you)
1. **Add the domain.** Cloudflare dashboard → *Add a domain* → `readmd.org` → Free plan. Cloudflare shows two nameservers. At your registrar, replace readmd.org's nameservers with those two. Wait until Cloudflare says the domain is *Active* (minutes to a day).
2. **Create the Pages project.** *Workers & Pages* → *Create* → *Pages* → *Connect to Git* → GitHub. When GitHub asks for access, choose *Only select repositories* → `JeezItsMe/readmd` (private repos work).
3. **Build settings.** Project name `readmd`. Production branch `main`. Framework preset *None*. Build command: leave empty. Build output directory: `website`. Save and deploy. It goes live at a `pages.dev` address (the `_headers` file keeps `*.pages.dev` out of search results).
4. **Only `main` goes live.** *Settings → Builds → Branch control*: production branch `main`, and set preview branches to *None* so work-in-progress branches don't get public preview URLs.
5. **Custom domains.** In the project: *Custom domains* → *Set up a domain* → `readmd.org`. Repeat for `www.readmd.org`. Cloudflare creates the DNS records and the HTTPS certificates itself.
6. **Redirect `www` to `readmd.org`.** *readmd.org → Rules → Redirect Rules → Create rule* (or the *Redirect from WWW to root* template): when hostname equals `www.readmd.org`, redirect dynamically to `concat("https://readmd.org", http.request.uri.path)`, status 301, keep query string.
7. **HTTPS.** *SSL/TLS → Edge Certificates*: turn on *Always Use HTTPS*. Leave HSTS there off: the site already sends it from `_headers`.
8. **Check.** Open https://readmd.org, http://readmd.org and https://www.readmd.org; all should end on `https://readmd.org/`. Paste the link into a chat app to see the preview image.

**The site went live before the conditions under Writing rule were met.** The download buttons only jump back to the download section, so don't share the address yet.

## Writing rule

Site text is written as if ReadMD is already released: no "coming soon", "not yet" or "when it is out". Phase 1 below records the earlier placeholder page.

One exception (2026-12-26): until the downloads exist, the download section is greyed out with a "Coming soon" stamp.

Before removing the stamp these must be true: the addresses in `website/_redirects` are real, the Windows downloads are signed and published with checksums, the coffee button has a real tip page address, and the source repository is public.

## Phase 1: "Coming soon" page (go live early)
- [x] One page: logo, one-line description, "coming to Windows, Android, Mac, iOS and Linux", "free and open source"
- [x] Favicon and social preview image (Open Graph) so shared links look good
- [x] No trackers, no Google Fonts, no external scripts (system fonts only, so nothing is loaded from anywhere)
- [x] Security headers (`_headers`)
- [x] Light theme only (no dark mode, by choice), works on phones, 404 page

The favicon and iPhone icon are made from `branding/icon.svg`; the header logo and preview image use `branding/logo.svg` (see Branding in [PROJECT.md](PROJECT.md)).

## Phase 2: Launch site
- [ ] Home: what ReadMD is, screenshots, why it's different (tiny, no web engine, works offline, free forever). Built 2026-12-12; screenshots are on the user guide, not yet on the home page
- [ ] Download section on the home page (the separate page was removed 2026-12-26): one button per platform, file sizes and checksums. Buttons built (they point at `website/_redirects`, which needs the real addresses); sizes and checksums still to add
- [x] **Privacy policy (required by every app store):** ReadMD collects nothing
- [x] Code signing policy page (needed to apply to SignPath): readmd.org/code-signing, live since 2026-12-26
- [x] Support / contact page
- [x] Changelog / release notes
- [x] Simple user guide: opening files, shortcuts, themes (Windows app; shortcuts copied from its F1 list)
- [ ] License page (GPL-3.0 + App Store exception) and link to source code. Page built; add the source link when the repo goes public
- [ ] Store badges (Microsoft Store, Google Play, App Store, F-Droid): the official badge on each card once that app is listed, unchanged, stored in `website/`, never loaded from the store's servers. No Windows or bare Apple logo
- [ ] Just before going live, recount the prompts and update the number on the Author page (more than 350 on 2026-12-26; it shows in red until the `update-me` tag is removed from `website/author.html`)

## Quality
- [x] Works well on phones
- [x] Light theme only (decided 2026-12-07: no dark mode)
- [x] Fast: tiny pages, compressed images
- [x] Basic SEO: titles, descriptions, `sitemap.xml`, `robots.txt`
- [x] Accessibility: alt text, contrast, keyboard navigation, skip link
