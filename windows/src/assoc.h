// ReadMD for Windows: Markdown file types.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Registration is per user (HKCU) unless the installer asks for all users
// (HKLM, needs administrator rights). Windows 8 and later do not let any app
// make itself the default: the app registers as a choice and the user picks it
// in Windows' own dialog.
#pragma once

#include <windows.h>

#include <string>

namespace readmd_win {

// Registers an exe for .md and friends, with the Markdown file icon.
// An empty path means the running exe.
bool register_file_types(const std::wstring& exe_file = std::wstring(), bool all_users = false);
// Removes everything register_file_types() wrote (for the uninstaller).
void unregister_file_types(bool all_users = false);
// True when running from the Microsoft Store package. Its file types come from
// the package manifest, and its registry writes are private to it, so it must
// not call register_file_types().
bool is_packaged();
// True if .md files already open with ReadMD.
bool is_default_markdown_app();
// Opens Windows' dialog where the user chooses the default app.
bool show_default_apps(HWND owner);
// True on Windows 10 and later, where that dialog is the Settings app.
bool default_apps_in_settings();
// True on Windows 11, where Settings opens straight on ReadMD's own page.
bool default_apps_has_app_page();

}  // namespace readmd_win
