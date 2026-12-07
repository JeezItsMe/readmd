// ReadMD shared core: parsed Markdown document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// C++ rules for the core (and the apps): C++17, no exceptions, no RTTI,
// RAII for every resource, standard library containers.
//
// Milestone 1 model: a flat list of text blocks (headings, paragraphs,
// code). Inline spans and nesting come in the next milestone.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace readmd {

enum class BlockKind {
    Heading,    // level 1..6
    Paragraph,  // paragraphs, list items, table cells, quotes (for now)
    Code,       // fenced or indented code block, text kept verbatim
};

struct Block {
    BlockKind kind = BlockKind::Paragraph;
    int level = 0;      // heading level 1..6, otherwise 0
    int indent = 0;     // nesting depth (lists, quotes)
    std::string text;   // UTF-8
};

struct Document {
    std::vector<Block> blocks;
};

// Parses UTF-8 Markdown (a leading UTF-8 BOM is skipped) with GitHub
// extensions. Returns false only if md4c fails (out of memory).
bool parse_markdown(const char* text, std::size_t size, Document& out);

}  // namespace readmd
