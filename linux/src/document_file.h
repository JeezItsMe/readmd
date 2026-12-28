// Reading a file into a readmd::Document, as the Windows app does.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <string>

#include "readmd/document.h"

namespace readmd_linux {

constexpr int kMaxFileMB = 50;

bool is_plain_text_path(const std::string& path);  // .txt, .log: shown as typed
bool is_markdown_path(const std::string& path);    // and the plain text ones
// False with a reason when the file can't be shown.
bool load_document(const std::string& path, readmd::Document& out, std::string& error);

}  // namespace readmd_linux
