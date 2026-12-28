// ReadMD for Windows: Page setup and Print.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <string>

namespace readmd_win {

class DocumentView;

// Windows' Page Setup dialog: paper, orientation and margins.
void show_page_setup(HWND owner);

// Windows' Print dialog, then the whole document on the chosen printer.
void print_document(HWND owner, const DocumentView& view, ID2D1Factory* d2d, IDWriteFactory* dwrite,
                    const std::wstring& title);

}  // namespace readmd_win
