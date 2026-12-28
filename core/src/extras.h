// ReadMD shared core: code colouring, emoji names and HTML tags.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <string>
#include <vector>

#include "readmd/document.h"

namespace readmd {

// Adds colouring spans (kSyn...) for a code block in a known language.
// Unknown languages and very large blocks are left as they are.
void highlight_code(const std::string& language, const std::string& text, std::vector<Span>& spans);

// Appends `n` bytes to `out`, turning ":rocket:" and friends into emoji.
void replace_emoji(const char* s, std::size_t n, std::string& out);

// One HTML tag or comment.
struct HtmlTag {
    std::string name;  // lower case; "!--" for a comment
    bool closing = false;
    std::string href, src, alt;
    bool open_attribute = false;  // <details open>
};

// Reads the tag or comment that starts at s[pos] == '<'. Returns the position
// after it, or 0 if there is none.
std::size_t read_html_tag(const std::string& s, std::size_t pos, HtmlTag& tag);

}  // namespace readmd
