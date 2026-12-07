// ReadMD shared core: md4c callbacks -> readmd::Document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "readmd/document.h"

#include <cstdlib>
#include <cstring>

#include "md4c.h"

namespace readmd {
namespace {

struct ListState {
    bool ordered = false;
    unsigned next_number = 1;
};

struct Builder {
    Document* doc = nullptr;
    long current = -1;                 // index of the open leaf block, or -1
    std::vector<ListState> lists;      // open lists, innermost last
    std::string pending_prefix;        // list marker for the next block
    int quote_depth = 0;

    int indent() const { return static_cast<int>(lists.size()) + quote_depth; }

    Block& open(BlockKind kind, int level) {
        doc->blocks.emplace_back();
        Block& b = doc->blocks.back();
        b.kind = kind;
        b.level = level;
        b.indent = indent();
        b.text = pending_prefix;
        pending_prefix.clear();
        current = static_cast<long>(doc->blocks.size()) - 1;
        return b;
    }

    void close() {
        if (current < 0) return;
        Block& b = doc->blocks[static_cast<std::size_t>(current)];
        std::string& t = b.text;
        if (b.kind == BlockKind::Code) {
            if (!t.empty() && t.back() == '\n') t.pop_back();
        } else {
            // Trim trailing spaces/newlines left by soft breaks.
            while (!t.empty() && (t.back() == ' ' || t.back() == '\n')) t.pop_back();
        }
        current = -1;
    }

    void append(const char* s, std::size_t n) {
        // Tight list items and table cells have text without a paragraph.
        if (current < 0) open(BlockKind::Paragraph, 0);
        doc->blocks[static_cast<std::size_t>(current)].text.append(s, n);
    }
};

void append_utf8(std::string& out, unsigned cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Decodes numeric entities and the common named ones. Unknown named
// entities are kept as written (a full table comes later).
void append_entity(Builder& b, const char* s, std::size_t n) {
    std::string decoded;
    if (n >= 4 && s[1] == '#') {
        bool hex = (s[2] == 'x' || s[2] == 'X');
        std::string digits(s + (hex ? 3 : 2), s + n - 1);
        unsigned long cp = std::strtoul(digits.c_str(), nullptr, hex ? 16 : 10);
        append_utf8(decoded, cp > 0x10FFFF ? 0xFFFD : static_cast<unsigned>(cp));
    } else {
        struct Named { const char* name; unsigned cp; };
        static const Named kNamed[] = {
            {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'},
            {"&apos;", '\''}, {"&nbsp;", 0xA0}, {"&copy;", 0xA9},
            {"&reg;", 0xAE}, {"&mdash;", 0x2014}, {"&ndash;", 0x2013},
            {"&hellip;", 0x2026}, {"&trade;", 0x2122},
        };
        for (const Named& e : kNamed) {
            if (std::strlen(e.name) == n && std::memcmp(e.name, s, n) == 0) {
                append_utf8(decoded, e.cp);
                break;
            }
        }
        if (decoded.empty()) decoded.assign(s, n);
    }
    b.append(decoded.data(), decoded.size());
}

int on_enter_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_BLOCK_H:
        b.close();
        b.open(BlockKind::Heading, static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level));
        break;
    case MD_BLOCK_P:
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        b.close();
        b.open(BlockKind::Paragraph, 0);
        break;
    case MD_BLOCK_CODE:
    case MD_BLOCK_HTML:
        b.close();
        b.open(BlockKind::Code, 0);
        break;
    case MD_BLOCK_QUOTE:
        b.close();
        ++b.quote_depth;
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL: {
        b.close();
        ListState ls;
        ls.ordered = (type == MD_BLOCK_OL);
        if (ls.ordered) ls.next_number = static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start;
        b.lists.push_back(ls);
        break;
    }
    case MD_BLOCK_LI: {
        b.close();
        auto* li = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
        std::string prefix;
        if (li->is_task) {
            prefix = (li->task_mark == ' ') ? "\xE2\x98\x90 " : "\xE2\x98\x91 ";  // ☐ / ☑
        } else if (!b.lists.empty() && b.lists.back().ordered) {
            prefix = std::to_string(b.lists.back().next_number++) + ". ";
        } else {
            prefix = "\xE2\x80\xA2 ";  // •
        }
        b.pending_prefix = prefix;
        break;
    }
    default:
        break;
    }
    return 0;
}

int on_leave_block(MD_BLOCKTYPE type, void* /*detail*/, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_BLOCK_QUOTE:
        b.close();
        if (b.quote_depth > 0) --b.quote_depth;
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        b.close();
        if (!b.lists.empty()) b.lists.pop_back();
        break;
    case MD_BLOCK_LI:
        b.close();
        b.pending_prefix.clear();
        break;
    case MD_BLOCK_H:
    case MD_BLOCK_P:
    case MD_BLOCK_CODE:
    case MD_BLOCK_HTML:
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        b.close();
        break;
    default:
        break;
    }
    return 0;
}

int on_enter_span(MD_SPANTYPE, void*, void*) { return 0; }
int on_leave_span(MD_SPANTYPE, void*, void*) { return 0; }

int on_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_TEXT_NULLCHAR:
        b.append("\xEF\xBF\xBD", 3);  // U+FFFD
        break;
    case MD_TEXT_BR:
        b.append("\n", 1);
        break;
    case MD_TEXT_SOFTBR:
        b.append(" ", 1);
        break;
    case MD_TEXT_ENTITY:
        append_entity(b, text, size);
        break;
    default:
        b.append(text, size);
        break;
    }
    return 0;
}

}  // namespace

bool parse_markdown(const char* text, std::size_t size, Document& out) {
    out.blocks.clear();
    if (size >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text += 3;
        size -= 3;
    }

    Builder b;
    b.doc = &out;
    MD_PARSER parser = {};
    parser.abi_version = 0;
    parser.flags = MD_DIALECT_GITHUB;
    parser.enter_block = on_enter_block;
    parser.leave_block = on_leave_block;
    parser.enter_span = on_enter_span;
    parser.leave_span = on_leave_span;
    parser.text = on_text;

    int rc = md_parse(text, static_cast<MD_SIZE>(size), &parser, &b);
    b.close();
    return rc == 0;
}

}  // namespace readmd
