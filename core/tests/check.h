// Checks that a parsed Document keeps the promises made in document.h.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The apps index into the document without re-checking, so a violation here
// is a crash waiting to happen in an app.
#pragma once

#include <string>

#include "readmd/document.h"

namespace readmd_test {

inline std::string check_inline(const readmd::Document& doc, const readmd::Inline& in, const char* where) {
    const std::size_t n = in.text.size();
    std::uint32_t prev_end = 0;
    for (std::size_t i = 0; i < in.spans.size(); ++i) {
        const readmd::Span& s = in.spans[i];
        std::string at = std::string(where) + " span " + std::to_string(i) + ": ";
        if (s.start > s.end) return at + "start > end";
        if (s.end > n) return at + "end " + std::to_string(s.end) + " past text size " + std::to_string(n);
        if (s.start < prev_end) return at + "overlaps or is out of order";
        prev_end = s.end;
        if ((s.flags & readmd::kLink) && (s.link < 0 || static_cast<std::size_t>(s.link) >= doc.links.size()))
            return at + "link index out of range";
        if ((s.flags & readmd::kImage) && (s.image < 0 || static_cast<std::size_t>(s.image) >= doc.links.size()))
            return at + "image index out of range";
        if (!(s.flags & readmd::kLink) && s.link >= 0 && static_cast<std::size_t>(s.link) >= doc.links.size())
            return at + "stray link index out of range";
    }
    return std::string();
}

// Returns "" if the document is fine, otherwise a description of the first problem.
inline std::string check_document(const readmd::Document& doc) {
    for (std::size_t bi = 0; bi < doc.blocks.size(); ++bi) {
        const readmd::Block& b = doc.blocks[bi];
        std::string at = "block " + std::to_string(bi) + ": ";
        switch (b.kind) {
        case readmd::BlockKind::Heading:
            if (b.level < 1 || b.level > 6) return at + "heading level " + std::to_string(b.level);
            break;
        case readmd::BlockKind::Paragraph:
        case readmd::BlockKind::Code:
        case readmd::BlockKind::Rule:
        case readmd::BlockKind::Table:
            break;
        default:
            return at + "unknown kind";
        }
        for (int c : b.containers)
            if (c == 0) return at + "container id 0";
        if (b.marker.task < -1 || b.marker.task > 1) return at + "task state " + std::to_string(b.marker.task);
        std::string p = check_inline(doc, b.content, (at + "content").c_str());
        if (!p.empty()) return p;
        if (b.kind == readmd::BlockKind::Table) {
            const readmd::Table& t = b.table;
            for (std::size_t r = 0; r < t.rows.size(); ++r)
                for (std::size_t c = 0; c < t.rows[r].cells.size(); ++c) {
                    p = check_inline(doc, t.rows[r].cells[c],
                                     (at + "cell " + std::to_string(r) + "," + std::to_string(c)).c_str());
                    if (!p.empty()) return p;
                }
        }
    }
    return std::string();
}

}  // namespace readmd_test
