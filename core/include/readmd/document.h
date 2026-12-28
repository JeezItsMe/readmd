// ReadMD shared core: parsed Markdown document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// C++ rules for the core (and the apps): C++17, no exceptions, no RTTI,
// RAII for every resource, standard library containers.
//
// The document is a flat list of blocks in reading order. Containers
// (block quotes, lists) are flattened into per-block depths and list
// markers, which is all a reader needs to draw them. Text is UTF-8 and
// inline styling is a list of non-overlapping styled runs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace readmd {

// Inline style flags, combined in Span::flags.
enum SpanFlag : unsigned {
    kBold = 1u << 0,
    kItalic = 1u << 1,
    kStrike = 1u << 2,
    kCode = 1u << 3,       // inline code
    kLink = 1u << 4,       // Span::link indexes Document::links (the href)
    kImage = 1u << 5,      // image alt text; Span::image indexes Document::links (the src)
    kSuperscript = 1u << 6,
    kSubscript = 1u << 7,
    kHighlight = 1u << 8,  // ==marked==
    kUnderline = 1u << 9,
    kFootnote = 1u << 10,  // a footnote reference (also kSuperscript)
    // Code colouring, on the spans of a Code block.
    kSynKeyword = 1u << 11,
    kSynString = 1u << 12,
    kSynComment = 1u << 13,
    kSynNumber = 1u << 14,
};

// A styled run of Inline::text, [start, end) in UTF-8 bytes. Runs are
// sorted and never overlap; text outside any run is plain.
struct Span {
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    unsigned flags = 0;
    int link = -1;    // kLink: index into Document::links
    int image = -1;   // kImage: index into Document::links
};

// An image with an empty alt text is a Span with start == end.

struct Inline {
    std::string text;  // UTF-8; '\n' is a hard line break
    std::vector<Span> spans;
};

enum class BlockKind {
    Heading,    // level 1..6
    Paragraph,
    Code,       // fenced or indented code block (and raw HTML blocks), verbatim
    Rule,       // thematic break
    Table,
};

enum class Align { Default, Left, Center, Right };

struct TableRow {
    bool header = false;
    std::vector<Inline> cells;
};

struct Table {
    std::vector<Align> align;  // one per column
    std::vector<TableRow> rows;
    std::size_t column_count() const { return align.size(); }
};

// Set on the first block of a list item.
struct ListMarker {
    bool present = false;
    bool ordered = false;
    unsigned number = 0;      // ordered lists
    char delimiter = '.';     // ordered lists: '.' or ')'
    int task = -1;            // -1 not a task, 0 open, 1 done
};

struct Block {
    BlockKind kind = BlockKind::Paragraph;
    int level = 0;          // heading level 1..6
    // Enclosing containers, outermost first: a positive value is a block
    // quote (or admonition) id, a negative value a list item id. Ids are
    // unique per container, so consecutive blocks with the same id at the
    // same position belong to the same quote or item.
    std::vector<int> containers;
    bool tight = false;     // inside a tight list: less spacing
    ListMarker marker;
    Inline content;         // Heading, Paragraph, Code
    std::string info;       // Code: language from the fence, if any
    Table table;            // Table
    // <details>: the folds this block sits inside (1-based ids), and on a
    // summary line the fold it opens and closes (0 = not a summary).
    std::vector<int> folds;
    int fold_head = 0;
};

struct Document {
    std::vector<Block> blocks;
    std::vector<std::string> links;  // link targets and image sources, UTF-8
    std::vector<bool> fold_open;     // fold id - 1 -> starts open
    bool plain = false;              // a text file, shown as typed
};

// Parses Markdown with GitHub extensions, ==highlight==, ^superscript^,
// ~subscript~, emoji names, front matter and common HTML tags. The input is UTF-8 (a leading BOM
// is skipped), or UTF-16 of either byte order starting with its BOM.
// Returns false only if md4c fails (out of memory).
bool parse_markdown(const char* text, std::size_t size, Document& out);

// A text or log file: one block holding the text exactly as typed, with no
// Markdown read into it. Same encodings as parse_markdown.
void parse_plain(const char* text, std::size_t size, Document& out);

// GitHub-style heading anchor ("My Title!" -> "my-title"), for "#..." links.
std::string heading_slug(const std::string& text);

}  // namespace readmd
