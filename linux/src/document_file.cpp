// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "document_file.h"

#include <glib.h>
#include <glib/gstdio.h>

#include <cerrno>
#include <cstdio>

namespace readmd_linux {

namespace {

bool ends_with(const std::string& path, const char* extension) {
    const std::string ext = extension;
    return path.size() > ext.size() &&
           g_ascii_strcasecmp(path.c_str() + path.size() - ext.size(), ext.c_str()) == 0;
}

// Older tools write text in a Western code page. If it isn't UTF-8 (or UTF-16
// with its mark), read it that way.
void to_utf8(std::string& bytes) {
    if (bytes.empty()) return;
    const auto first = static_cast<unsigned char>(bytes[0]);
    if (first == 0xFF || first == 0xFE) return;
    if (g_utf8_validate(bytes.data(), static_cast<gssize>(bytes.size()), nullptr)) return;
    gsize written = 0;
    char* out = g_convert_with_fallback(bytes.data(), static_cast<gssize>(bytes.size()), "UTF-8", "WINDOWS-1252",
                                        "?", nullptr, &written, nullptr);
    if (out) bytes.assign(out, written);
    g_free(out);
}

}  // namespace

bool is_plain_text_path(const std::string& path) { return ends_with(path, ".txt") || ends_with(path, ".log"); }

bool is_markdown_path(const std::string& path) {
    for (const char* ext : {".md", ".markdown", ".mdown", ".mkd", ".mkdn"})
        if (ends_with(path, ext)) return true;
    return is_plain_text_path(path);
}

bool load_document(const std::string& path, readmd::Document& out, std::string& error) {
    GStatBuf info;
    if (g_stat(path.c_str(), &info) != 0) {
        error = g_strerror(errno);
        return false;
    }
    if (!S_ISREG(info.st_mode)) {  // a folder, device or pipe
        error = "This is not a file.";
        return false;
    }
    if (info.st_size > static_cast<long long>(kMaxFileMB) * 1024 * 1024) {
        error = "ReadMD opens files up to " + std::to_string(kMaxFileMB) + " MB.";
        return false;
    }
    char* data = nullptr;
    gsize size = 0;
    GError* failure = nullptr;
    if (!g_file_get_contents(path.c_str(), &data, &size, &failure)) {
        error = failure->message;
        g_error_free(failure);
        return false;
    }
    std::string bytes(data, size);
    g_free(data);
    if (is_plain_text_path(path)) {
        to_utf8(bytes);
        readmd::parse_plain(bytes.data(), bytes.size(), out);
    } else if (!readmd::parse_markdown(bytes.data(), bytes.size(), out)) {
        error = "Could not read this file as Markdown.";
        return false;
    }
    return true;
}

}  // namespace readmd_linux
