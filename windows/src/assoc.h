// ReadMD for Windows: Markdown file types.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Registration is per user (HKCU), so it needs no administrator rights.
// Windows 8 and later do not let any app make itself the default: the app
// registers as a choice and the user picks it in Windows' own dialog.
#pragma once

#include <windows.h>

namespace readmd_win {

// Registers this exe for .md and friends, with the Markdown file icon.
bool register_file_types();
// Removes everything register_file_types() wrote (for the uninstaller).
void unregister_file_types();
// True if .md files already open with ReadMD.
bool is_default_markdown_app();
// Opens Windows' dialog where the user chooses the default app.
bool show_default_apps(HWND owner);
// True on Windows 10 and later, where that dialog is the Settings app.
bool default_apps_in_settings();

}  // namespace readmd_win
