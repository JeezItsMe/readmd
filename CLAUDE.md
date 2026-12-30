# Project rules (every session)

## Versions and releases

- **One number per release**, `X.Y.Z`. The Windows Store shows it as `X.Y.Z.0`. Windows and Android have their own numbers.
- **Never change what a number means.** Once a version is released anywhere, new builds carry a higher number. Raise it straight after each release, with `windows\set-version.ps1 X.Y.Z`.
- **Tags:** `vX.Y.Z` for Windows, `android-vX.Y.Z` for Android. A tag points at the exact commit that shipped. Never move, delete or reuse a tag.
- **Release only from a tag.** Pushing `vX.Y.Z` makes GitHub build the installer, the Store package, checksums and debug symbols into a draft release. Stores get those files, never a package built by hand on a PC.
- **Keep a copy** of every released package in `D:\readmd-releases\X.Y.Z\`.
- **Record it** in the release table of `docs/authors-checklist.html`: version, date, commit, where it went.
- **Show it:** when a release goes live, update the version on the readmd.org home page and in `README.md`.
- **Keep all history:** no squashing, no force-pushes to `main`. Merge pull requests with a merge commit.
- Tagging, publishing a release and submitting to a store need the owner's yes.

## This repo will be public

Everyone will be able to read everything committed: code, the checklist, test records, commit messages and pull requests.

- Write it professionally: plain facts, no chat wording, nothing you wouldn't want a stranger to read.
- Never commit passwords, keys, tokens, personal email addresses, home folder paths or details of private tools.

## The checklist

`docs/authors-checklist.html` is the one list of plans and decisions. Read its "How to keep this list" box before editing. After changing it, list the changed line codes in the chat so the owner can check them.

- **There is only one checklist.** Never make a second copy or a separate list for a session or a branch.
- **Tick what you finish**, in the same piece of work: set the line to done with a dated note. If there is no line for the work, add one.
- **Every session updates it the same way:** pull, edit the file on this PC, commit. It goes up with the next push and counts only once it is on `main` on GitHub. If the pull or push clashes, keep both sets of lines.

## Committing and pushing

- **Commit often, push seldom.** Commit each finished piece of work on this PC and keep testing. Push to GitHub and merge once or twice a day, not after every change. It is fine for the checklist on GitHub to be some hours behind.
- **Push sooner** only when the owner asks, or when something has to be on GitHub now: a release, a website change going live, or a `core/` change another platform needs.

## `D:\readmd` is always up to date

`D:\readmd` stays on `main` and is the source of truth on this PC: it holds all finished work, and is ahead of GitHub until the next push.

- **Start from it:** run `git fetch`, then merge both local `main` and `origin/main` into your branch.
- **Finish into it:** when a piece of work is committed and tested, update your branch the same way, then run `git -C D:\readmd merge --ff-only <your-branch>`. Do this every time, without waiting for a push.
- **Only finished work goes in**, because the next push sends all of it. A website change that must not go live yet stays on its branch.
- **Push from it:** send local `main` to a new branch, open a pull request and merge it with a merge commit, then run `git -C D:\readmd pull --ff-only`.
- If `D:\readmd` has uncommitted changes or another branch checked out, leave it as it is and tell the owner.

## Several platforms

Windows, Android, Mac and Linux are built in separate sessions at the same time.

- **Own branch, own worktree** for each. Don't switch branches in `D:\readmd`.
- **Stay in your folder** (`windows/`, `android/`, `macos/`, `linux/`).
- **`core/` is shared.** Change it in a small pull request of its own, only by adding where possible, and merge it early. Every platform that uses the core must still build.
- **Checklist:** add lines only to your own section or group, take the next free number from the latest `main`, and commit straight after editing.
- **Parity:** when a feature ships on one platform, update the parity table in the checklist.
