// ReadMD shared core: md4c callbacks -> readmd::Document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "readmd/document.h"

#include <cstdlib>
#include <cstring>

#include "extras.h"
#include "md4c.h"

namespace readmd {
namespace {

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

// UTF-16 with its byte-order mark already skipped -> UTF-8. Unpaired
// surrogates become U+FFFD; an odd last byte is dropped.
std::string utf16_to_utf8(const unsigned char* s, std::size_t size, bool big_endian) {
    auto unit = [&](std::size_t i) -> unsigned {
        return big_endian ? (s[i] << 8) | s[i + 1] : s[i] | (s[i + 1] << 8);
    };
    std::string out;
    out.reserve(size / 2);
    for (std::size_t i = 0; i + 1 < size; i += 2) {
        unsigned cp = unit(i);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < size) {
            unsigned low = unit(i + 2);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                i += 2;
            }
        }
        append_utf8(out, cp);  // turns 0 and lone surrogates into U+FFFD
    }
    return out;
}

// Decodes numeric entities and common named ones. Unknown named entities
// are kept as written (a full table comes later).
std::string decode_entity(const char* s, std::size_t n) {
    std::string out;
    if (n >= 4 && s[1] == '#') {
        bool hex = (s[2] == 'x' || s[2] == 'X');
        std::string digits(s + (hex ? 3 : 2), s + n - 1);
        unsigned long cp = std::strtoul(digits.c_str(), nullptr, hex ? 16 : 10);
        append_utf8(out, cp > 0x10FFFF ? 0xFFFD : static_cast<unsigned>(cp));
        return out;
    }
    struct Named { const char* name; unsigned cp; };
    static const Named kNamed[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'},
        {"&apos;", '\''}, {"&nbsp;", 0xA0}, {"&copy;", 0xA9},
        {"&reg;", 0xAE}, {"&mdash;", 0x2014}, {"&ndash;", 0x2013},
        {"&hellip;", 0x2026}, {"&trade;", 0x2122}, {"&larr;", 0x2190},
        {"&rarr;", 0x2192}, {"&times;", 0xD7}, {"&deg;", 0xB0},
        {"&euro;", 0x20AC}, {"&laquo;", 0xAB}, {"&raquo;", 0xBB},
    };
    for (const Named& e : kNamed) {
        if (std::strlen(e.name) == n && std::memcmp(e.name, s, n) == 0) {
            append_utf8(out, e.cp);
            return out;
        }
    }
    out.assign(s, n);
    return out;
}

std::string attribute_text(const MD_ATTRIBUTE& a) {
    std::string out;
    if (!a.text) return out;
    if (!a.substr_offsets) return std::string(a.text, a.size);
    for (int i = 0; a.substr_offsets[i] < a.size; ++i) {
        MD_OFFSET b = a.substr_offsets[i], e = a.substr_offsets[i + 1];
        switch (a.substr_types[i]) {
        case MD_TEXT_ENTITY: out += decode_entity(a.text + b, e - b); break;
        case MD_TEXT_NULLCHAR: out += "\xEF\xBF\xBD"; break;
        default: out.append(a.text + b, e - b); break;
        }
    }
    return out;
}

struct ListState {
    bool ordered = false;
    bool tight = false;
    unsigned next_number = 1;
    char delimiter = '.';
};

struct Builder {
    Document* doc = nullptr;

    // Where text goes: a block's content, or a table cell.
    long block = -1;       // open leaf block (Heading/Paragraph/Code)
    long table = -1;       // open table block
    bool in_cell = false;

    std::vector<ListState> lists;
    std::vector<int> containers;   // see Block::containers
    int next_id = 1;
    ListMarker pending_marker;     // for the first block of the current item

    // Inline style state.
    int bold = 0, italic = 0, strike = 0, code = 0, superscript = 0;
    int subscript = 0, highlight = 0, underline = 0, footnote = 0;
    // The same, opened by inline HTML tags; they end with their block.
    int html_bold = 0, html_italic = 0, html_strike = 0, html_code = 0;
    int html_super = 0, html_sub = 0, html_mark = 0, html_under = 0;
    bool html_link = false;
    std::string html;              // the raw HTML block being read
    bool in_html = false;

    // <details>. A fold waits for its <summary> line before it takes blocks.
    std::vector<int> folds;
    int pending_fold = 0;
    std::vector<int> link_stack;   // indexes into doc->links
    std::vector<int> image_stack;
    std::vector<std::uint32_t> image_start;  // text offset where each open image began

    bool tight() const { return !lists.empty() && lists.back().tight; }

    Block& open(BlockKind kind, int level) {
        doc->blocks.emplace_back();
        Block& b = doc->blocks.back();
        b.kind = kind;
        b.level = level;
        b.containers = containers;
        b.folds = folds;
        b.tight = tight();
        b.marker = pending_marker;
        pending_marker = ListMarker();
        return b;
    }

    void end_html_styles() {
        html_bold = html_italic = html_strike = html_code = 0;
        html_super = html_sub = html_mark = html_under = 0;
        if (html_link && !link_stack.empty()) link_stack.pop_back();
        html_link = false;
    }

    // The summary line of a <details> that had none.
    void flush_fold() {
        if (pending_fold <= 0) return;
        const int id = pending_fold;
        pending_fold = 0;
        close_leaf();
        open(BlockKind::Paragraph, 0).fold_head = id;
        block = static_cast<long>(doc->blocks.size()) - 1;
        append("Details", 7);
        close_leaf();
        folds.push_back(id);
    }

    void open_leaf(BlockKind kind, int level) {
        flush_fold();
        close_leaf();
        open(kind, level);
        block = static_cast<long>(doc->blocks.size()) - 1;
    }

    void close_leaf() {
        if (block < 0) return;
        end_html_styles();  // not before: <a> or <b> may come ahead of the block's first text
        Block& b = doc->blocks[static_cast<std::size_t>(block)];
        std::string& t = b.content.text;
        std::size_t keep = t.size();
        if (b.kind == BlockKind::Code) {
            if (keep && t[keep - 1] == '\n') --keep;
        } else {
            // Not past a picture with no description: it sits between characters.
            const Span* last = b.content.spans.empty() ? nullptr : &b.content.spans.back();
            const std::size_t least = last && (last->flags & kImage) && last->start == last->end ? last->end : 0;
            while (keep > least && (t[keep - 1] == ' ' || t[keep - 1] == '\n')) --keep;
        }
        t.resize(keep);
        std::vector<Span>& spans = b.content.spans;
        while (!spans.empty() && (spans.back().start > keep ||
                                  (spans.back().start == keep && spans.back().end > keep)))
            spans.pop_back();
        if (!spans.empty() && spans.back().end > keep) spans.back().end = static_cast<std::uint32_t>(keep);
        block = -1;
    }

    Inline* target() {
        if (in_cell && table >= 0) {
            Table& t = doc->blocks[static_cast<std::size_t>(table)].table;
            if (!t.rows.empty() && !t.rows.back().cells.empty()) return &t.rows.back().cells.back();
            return nullptr;
        }
        if (block < 0) open_leaf(BlockKind::Paragraph, 0);  // tight list items
        return &doc->blocks[static_cast<std::size_t>(block)].content;
    }

    unsigned flags() const {
        unsigned f = 0;
        if (bold || html_bold) f |= kBold;
        if (italic || html_italic) f |= kItalic;
        if (strike || html_strike) f |= kStrike;
        if (code || html_code) f |= kCode;
        if (superscript || html_super) f |= kSuperscript;
        if (subscript || html_sub) f |= kSubscript;
        if (highlight || html_mark) f |= kHighlight;
        if (underline || html_under) f |= kUnderline;
        if (footnote) f |= kFootnote;
        if (!link_stack.empty()) f |= kLink;
        if (!image_stack.empty()) f |= kImage;
        return f;
    }

    int link() const { return link_stack.empty() ? -1 : link_stack.back(); }
    int image() const { return image_stack.empty() ? -1 : image_stack.back(); }

    void append(const char* s, std::size_t n) {
        if (n == 0) return;
        Inline* in = target();
        if (!in) return;
        auto start = static_cast<std::uint32_t>(in->text.size());
        in->text.append(s, n);
        auto end = static_cast<std::uint32_t>(in->text.size());
        unsigned f = flags();
        if (f == 0) return;
        int l = link(), im = image();
        if (!in->spans.empty()) {
            Span& last = in->spans.back();
            if (last.end == start && last.flags == f && last.link == l && last.image == im) {
                last.end = end;
                return;
            }
        }
        Span sp;
        sp.start = start;
        sp.end = end;
        sp.flags = f;
        sp.link = l;
        sp.image = im;
        in->spans.push_back(sp);
    }

    void append(const std::string& s) { append(s.data(), s.size()); }

    int add_link(const std::string& target_text) {
        doc->links.push_back(target_text);
        return static_cast<int>(doc->links.size()) - 1;
    }
};

// Text outside code: emoji names become emoji.
void append_prose(Builder& b, const char* s, std::size_t n) {
    if (b.code || b.html_code || !std::memchr(s, ':', n)) {
        b.append(s, n);
        return;
    }
    std::string out;
    replace_emoji(s, n, out);
    b.append(out);
}

// A picture from <img>, shown the same way as ![alt](src).
void append_image(Builder& b, const std::string& src, const std::string& alt) {
    Inline* in = b.target();
    if (!in || src.empty()) return;
    b.image_stack.push_back(b.add_link(src));
    if (alt.empty()) {
        Span sp;
        sp.start = sp.end = static_cast<std::uint32_t>(in->text.size());
        sp.flags = b.flags();
        sp.link = b.link();
        sp.image = b.image();
        in->spans.push_back(sp);
    } else {
        b.append(alt);
    }
    b.image_stack.pop_back();
}

// Handles a tag that changes how text looks. False if it is not one we know.
bool inline_tag(Builder& b, const HtmlTag& t) {
    struct Style { const char* name; int Builder::*count; };
    static const Style kStyles[] = {
        {"b", &Builder::html_bold},      {"strong", &Builder::html_bold}, {"i", &Builder::html_italic},
        {"em", &Builder::html_italic},   {"s", &Builder::html_strike},    {"del", &Builder::html_strike},
        {"strike", &Builder::html_strike}, {"code", &Builder::html_code}, {"kbd", &Builder::html_code},
        {"sup", &Builder::html_super},   {"sub", &Builder::html_sub},     {"mark", &Builder::html_mark},
        {"u", &Builder::html_under},     {"ins", &Builder::html_under},
    };
    for (const Style& s : kStyles) {
        if (t.name != s.name) continue;
        int& count = b.*s.count;
        if (!t.closing) ++count;
        else if (count) --count;
        return true;
    }
    if (t.name == "!--" || t.name == "span" || t.name == "font" || t.name == "small" || t.name == "big") return true;
    if (t.name == "br") {
        b.append("\n", 1);
        return true;
    }
    if (t.name == "img") {
        append_image(b, t.src, t.alt);
        return true;
    }
    if (t.name == "a") {
        if (b.html_link && !b.link_stack.empty()) b.link_stack.pop_back();
        b.html_link = false;
        if (!t.closing && !t.href.empty()) {
            b.link_stack.push_back(b.add_link(t.href));
            b.html_link = true;
        }
        return true;
    }
    return false;
}

int heading_level(const std::string& name) {
    return name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6' ? name[1] - '0' : 0;
}

bool block_tag(const std::string& name) {
    return name == "p" || name == "div" || name == "center" || name == "details" || name == "summary" ||
           name == "hr" || heading_level(name) != 0;
}

// A block of raw HTML. If every tag in it is one we know, it is drawn as
// text; otherwise it is shown as written, in a code box.
void finish_html(Builder& b) {
    const std::string& s = b.html;
    HtmlTag t;
    bool known = true;
    for (std::size_t i = s.find('<'); known && i != std::string::npos; i = s.find('<', i)) {
        const std::size_t next = read_html_tag(s, i, t);
        if (!next) {
            ++i;
            continue;
        }
        Builder probe;  // asks inline_tag whether it knows the name, without output
        static const char* const kOther[] = {"br", "img", "a", "!--"};
        bool ok = block_tag(t.name);
        for (const char* o : kOther) ok = ok || t.name == o;
        if (!ok) {
            HtmlTag style = t;
            Document scratch;
            probe.doc = &scratch;
            ok = inline_tag(probe, style);
        }
        known = ok;
        i = next;
    }
    if (!known) {
        b.open_leaf(BlockKind::Code, 0);
        std::size_t n = s.size();
        if (n && s[n - 1] == '\n') --n;
        b.append(s.data(), n);
        b.close_leaf();
        return;
    }

    std::string text;
    bool space = false, in_summary = false;
    int level = 0;
    auto flush = [&] {
        if (text.empty()) return;
        if (b.block < 0) b.open_leaf(level ? BlockKind::Heading : BlockKind::Paragraph, level);
        append_prose(b, text.data(), text.size());
        text.clear();
    };
    for (std::size_t i = 0; i < s.size();) {
        std::size_t next = s[i] == '<' ? read_html_tag(s, i, t) : 0;
        if (next) {
            flush();
            i = next;
            if (block_tag(t.name)) {
                if (t.name == "summary" && b.pending_fold) {
                    if (!t.closing) {
                        const int id = b.pending_fold;
                        b.pending_fold = 0;
                        b.close_leaf();
                        b.open(BlockKind::Paragraph, 0).fold_head = id;
                        b.block = static_cast<long>(b.doc->blocks.size()) - 1;
                        b.pending_fold = -id;  // pushed when the summary ends
                        in_summary = true;
                    }
                } else if (t.name == "summary") {
                    if (t.closing && in_summary) {
                        b.close_leaf();
                        b.folds.push_back(-b.pending_fold);
                        b.pending_fold = 0;
                        in_summary = false;
                    }
                } else if (t.name == "details") {
                    b.close_leaf();
                    if (!t.closing) {
                        b.flush_fold();
                        b.doc->fold_open.push_back(t.open_attribute);
                        b.pending_fold = static_cast<int>(b.doc->fold_open.size());
                    } else {
                        b.flush_fold();
                        if (!b.folds.empty()) b.folds.pop_back();
                    }
                } else {
                    b.close_leaf();
                    level = t.closing ? 0 : heading_level(t.name);
                    if (t.name == "hr") b.open(BlockKind::Rule, 0);
                }
                space = false;
                continue;
            }
            if (space && b.block >= 0) b.append(" ", 1);
            space = false;
            inline_tag(b, t);
            continue;
        }
        const char c = s[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            flush();
            space = true;
            ++i;
            continue;
        }
        if (space && (b.block >= 0 || !text.empty())) text += ' ';
        space = false;
        if (c == '&') {
            const std::size_t end = s.find(';', i);
            if (end != std::string::npos && end - i < 12) {
                text += decode_entity(s.data() + i, end - i + 1);
                i = end + 1;
                continue;
            }
        }
        text += c;
        ++i;
    }
    flush();
    b.end_html_styles();
    // A summary left open still has to take its fold.
    if (in_summary && b.pending_fold < 0) {
        b.close_leaf();
        b.folds.push_back(-b.pending_fold);
        b.pending_fold = 0;
    }
    b.close_leaf();
}

const char* admonition_title(const std::string& type) {
    if (type == "note") return "Note";
    if (type == "tip") return "Tip";
    if (type == "important") return "Important";
    if (type == "warning") return "Warning";
    if (type == "caution") return "Caution";
    return nullptr;
}

int on_enter_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_BLOCK_H:
        b.open_leaf(BlockKind::Heading, static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level));
        break;
    case MD_BLOCK_P:
        b.open_leaf(BlockKind::Paragraph, 0);
        break;
    case MD_BLOCK_CODE: {
        b.open_leaf(BlockKind::Code, 0);
        auto* d = static_cast<MD_BLOCK_CODE_DETAIL*>(detail);
        b.doc->blocks.back().info = attribute_text(d->lang);
        break;
    }
    case MD_BLOCK_HTML:
        b.close_leaf();
        b.html.clear();
        b.in_html = true;
        break;
    case MD_BLOCK_HR:
        b.close_leaf();
        b.open(BlockKind::Rule, 0);
        break;
    case MD_BLOCK_QUOTE:
        b.close_leaf();
        b.containers.push_back(b.next_id++);
        break;
    case MD_BLOCK_ADMONITION: {
        b.close_leaf();
        b.containers.push_back(b.next_id++);
        std::string kind = attribute_text(static_cast<MD_BLOCK_ADMONITION_DETAIL*>(detail)->type);
        const char* title = admonition_title(kind);
        b.open_leaf(BlockKind::Paragraph, 0);
        ++b.bold;
        b.append(title ? std::string(title) : kind);
        --b.bold;
        b.close_leaf();
        break;
    }
    case MD_BLOCK_UL:
    case MD_BLOCK_OL: {
        b.close_leaf();
        ListState ls;
        ls.ordered = (type == MD_BLOCK_OL);
        if (ls.ordered) {
            auto* d = static_cast<MD_BLOCK_OL_DETAIL*>(detail);
            ls.next_number = d->start;
            ls.tight = d->is_tight != 0;
            ls.delimiter = d->mark_delimiter;
        } else {
            ls.tight = static_cast<MD_BLOCK_UL_DETAIL*>(detail)->is_tight != 0;
        }
        b.lists.push_back(ls);
        break;
    }
    case MD_BLOCK_LI: {
        b.close_leaf();
        b.containers.push_back(-(b.next_id++));
        auto* li = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
        ListMarker m;
        m.present = true;
        if (!b.lists.empty()) {
            ListState& ls = b.lists.back();
            m.ordered = ls.ordered;
            m.delimiter = ls.delimiter;
            if (ls.ordered) m.number = ls.next_number++;
        }
        if (li->is_task) m.task = (li->task_mark == ' ') ? 0 : 1;
        b.pending_marker = m;
        break;
    }
    case MD_BLOCK_TABLE: {
        b.close_leaf();
        b.open(BlockKind::Table, 0);
        b.table = static_cast<long>(b.doc->blocks.size()) - 1;
        auto* d = static_cast<MD_BLOCK_TABLE_DETAIL*>(detail);
        b.doc->blocks.back().table.align.assign(d->col_count, Align::Default);
        break;
    }
    case MD_BLOCK_TR:
        if (b.table >= 0) {
            TableRow row;
            row.header = false;
            b.doc->blocks[static_cast<std::size_t>(b.table)].table.rows.push_back(row);
        }
        break;
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        if (b.table >= 0) {
            Table& t = b.doc->blocks[static_cast<std::size_t>(b.table)].table;
            if (t.rows.empty()) t.rows.emplace_back();
            TableRow& row = t.rows.back();
            if (type == MD_BLOCK_TH) row.header = true;
            std::size_t col = row.cells.size();
            if (col < t.align.size()) {
                switch (static_cast<MD_BLOCK_TD_DETAIL*>(detail)->align) {
                case MD_ALIGN_LEFT: t.align[col] = Align::Left; break;
                case MD_ALIGN_CENTER: t.align[col] = Align::Center; break;
                case MD_ALIGN_RIGHT: t.align[col] = Align::Right; break;
                default: break;
                }
            }
            row.cells.emplace_back();
            b.in_cell = true;
        }
        break;
    case MD_BLOCK_FOOTNOTE_DEF_SECTION: {
        b.close_leaf();
        b.open(BlockKind::Rule, 0);
        break;
    }
    case MD_BLOCK_FOOTNOTE_DEF: {
        b.close_leaf();
        b.containers.push_back(-(b.next_id++));
        ListMarker m;
        m.present = true;
        m.ordered = true;
        m.number = static_cast<MD_BLOCK_FOOTNOTE_DEF_DETAIL*>(detail)->id;
        m.delimiter = '.';
        b.pending_marker = m;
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
    case MD_BLOCK_ADMONITION:
        b.close_leaf();
        if (!b.containers.empty()) b.containers.pop_back();
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        b.close_leaf();
        if (!b.lists.empty()) b.lists.pop_back();
        break;
    case MD_BLOCK_LI:
    case MD_BLOCK_FOOTNOTE_DEF:
        b.close_leaf();
        // An empty item still shows its marker.
        if (b.pending_marker.present) b.open(BlockKind::Paragraph, 0);
        b.pending_marker = ListMarker();
        if (!b.containers.empty()) b.containers.pop_back();
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        b.end_html_styles();
        b.in_cell = false;
        break;
    case MD_BLOCK_TABLE:
        b.table = -1;
        b.in_cell = false;
        break;
    case MD_BLOCK_H:
    case MD_BLOCK_P:
        b.close_leaf();
        break;
    case MD_BLOCK_CODE:
        if (b.block >= 0) {
            Block& code = b.doc->blocks[static_cast<std::size_t>(b.block)];
            b.close_leaf();
            highlight_code(code.info, code.content.text, code.content.spans);
        }
        break;
    case MD_BLOCK_HTML:
        b.in_html = false;
        finish_html(b);
        break;
    default:
        break;
    }
    return 0;
}

int on_enter_span(MD_SPANTYPE type, void* detail, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_SPAN_EM: ++b.italic; break;
    case MD_SPAN_STRONG: ++b.bold; break;
    case MD_SPAN_DEL: ++b.strike; break;
    case MD_SPAN_CODE: ++b.code; break;
    case MD_SPAN_MARK: ++b.highlight; break;
    case MD_SPAN_SUPERSCRIPT: ++b.superscript; break;
    case MD_SPAN_SUBSCRIPT: ++b.subscript; break;
    case MD_SPAN_A:
        b.link_stack.push_back(b.add_link(attribute_text(static_cast<MD_SPAN_A_DETAIL*>(detail)->href)));
        break;
    case MD_SPAN_IMG: {
        Inline* in = b.target();
        b.image_start.push_back(in ? static_cast<std::uint32_t>(in->text.size()) : 0);
        b.image_stack.push_back(b.add_link(attribute_text(static_cast<MD_SPAN_IMG_DETAIL*>(detail)->src)));
        break;
    }
    case MD_SPAN_FOOTNOTE_REF: {
        auto* d = static_cast<MD_SPAN_FOOTNOTE_REF_DETAIL*>(detail);
        ++b.superscript;
        ++b.footnote;
        b.append("[" + std::to_string(d->id) + "]");
        --b.footnote;
        --b.superscript;
        break;
    }
    default:
        break;
    }
    return 0;
}

int on_leave_span(MD_SPANTYPE type, void* /*detail*/, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_SPAN_EM: if (b.italic) --b.italic; break;
    case MD_SPAN_STRONG: if (b.bold) --b.bold; break;
    case MD_SPAN_DEL: if (b.strike) --b.strike; break;
    case MD_SPAN_CODE: if (b.code) --b.code; break;
    case MD_SPAN_MARK: if (b.highlight) --b.highlight; break;
    case MD_SPAN_SUPERSCRIPT: if (b.superscript) --b.superscript; break;
    case MD_SPAN_SUBSCRIPT: if (b.subscript) --b.subscript; break;
    case MD_SPAN_A: if (!b.link_stack.empty()) b.link_stack.pop_back(); break;
    case MD_SPAN_IMG: {
        if (b.image_stack.empty()) break;
        Inline* in = b.target();
        if (in && in->text.size() == b.image_start.back()) {
            // Empty alt text: keep the image as an empty span.
            Span sp;
            sp.start = sp.end = static_cast<std::uint32_t>(in->text.size());
            sp.flags = b.flags();
            sp.link = b.link();
            sp.image = b.image();
            in->spans.push_back(sp);
        }
        b.image_stack.pop_back();
        b.image_start.pop_back();
        break;
    }
    default: break;
    }
    return 0;
}

int on_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
    Builder& b = *static_cast<Builder*>(userdata);
    switch (type) {
    case MD_TEXT_NULLCHAR: b.append("\xEF\xBF\xBD", 3); break;
    case MD_TEXT_BR: b.append("\n", 1); break;
    case MD_TEXT_SOFTBR: b.append(" ", 1); break;
    case MD_TEXT_ENTITY: b.append(decode_entity(text, size)); break;
    case MD_TEXT_CODE: b.append(text, size); break;
    case MD_TEXT_HTML: {
        if (b.in_html) {
            b.html.append(text, size);
            break;
        }
        const std::string raw(text, size);
        HtmlTag t;
        if (read_html_tag(raw, 0, t) != raw.size() || !inline_tag(b, t)) b.append(raw);
        break;
    }
    case MD_TEXT_NORMAL: append_prose(b, text, size); break;
    default: b.append(text, size); break;
    }
    return 0;
}

// If the file starts with front matter, adds it as a YAML code box and returns
// how many bytes it took. A first line of "---" not followed by "key:" and a
// closing "---" is an ordinary divider.
std::size_t front_matter(const char* text, std::size_t size, Builder& b) {
    std::size_t pos = 0;
    auto line = [&](std::string& out) {
        if (pos >= size) return false;
        const char* nl = static_cast<const char*>(std::memchr(text + pos, '\n', size - pos));
        const std::size_t end = nl ? static_cast<std::size_t>(nl - text) : size;
        out.assign(text + pos, end - pos);
        pos = nl ? end + 1 : size;
        while (!out.empty() && (out.back() == '\r' || out.back() == ' ')) out.pop_back();
        return true;
    };
    std::string s, body;
    if (!line(s) || s != "---" || !line(s) || s.find(':') == std::string::npos || s[0] == ' ') return 0;
    while (s != "---" && s != "...") {
        body += s;
        body += '\n';
        if (body.size() > 16 * 1024 || !line(s)) return 0;
    }
    b.open_leaf(BlockKind::Code, 0);
    b.doc->blocks.back().info = "yaml";
    body.pop_back();
    b.append(body);
    b.close_leaf();
    Block& added = b.doc->blocks.back();
    highlight_code(added.info, added.content.text, added.content.spans);
    return pos;
}

}  // namespace

namespace {

// Windows tools often save UTF-16 (PowerShell 5.1's ">" does). Only a
// byte-order mark says so; everything else is read as UTF-8. Moves text past
// the mark; converted holds the UTF-8 of a UTF-16 file.
void decode(const char*& text, std::size_t& size, std::string& converted) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text);
    if (size >= 2 && ((bytes[0] == 0xFF && bytes[1] == 0xFE) || (bytes[0] == 0xFE && bytes[1] == 0xFF))) {
        converted = utf16_to_utf8(bytes + 2, size - 2, bytes[0] == 0xFE);
        text = converted.data();
        size = converted.size();
    } else if (size >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&

        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text += 3;
        size -= 3;
    }
}

}  // namespace

void parse_plain(const char* text, std::size_t size, Document& out) {
    out = Document();
    out.plain = true;
    std::string converted;
    decode(text, size, converted);
    Block block;
    block.kind = BlockKind::Code;
    std::string& s = block.content.text;
    s.reserve(size);
    for (std::size_t i = 0; i < size; ++i) {
        const char c = text[i];
        if (c == '\r') {
            if (i + 1 == size || text[i + 1] != '\n') s += '\n';
        } else {
            s += c == '\0' ? ' ' : c;
        }
    }
    if (!s.empty() && s.back() == '\n') s.pop_back();
    if (!s.empty()) out.blocks.push_back(std::move(block));
}

bool parse_markdown(const char* text, std::size_t size, Document& out) {
    out.blocks.clear();
    out.links.clear();
    out.fold_open.clear();
    out.plain = false;
    std::string converted;
    decode(text, size, converted);

    Builder b;
    b.doc = &out;

    MD_PARSER parser = {};
    parser.abi_version = 0;
    parser.flags = MD_DIALECT_GITHUB | MD_FLAG_HIGHLIGHT | MD_FLAG_SUPERSCRIPTS | MD_FLAG_SUBSCRIPTS;
    parser.enter_block = on_enter_block;
    parser.leave_block = on_leave_block;
    parser.enter_span = on_enter_span;
    parser.leave_span = on_leave_span;
    parser.text = on_text;

    // Front matter: a YAML block between "---" lines at the very top.
    const std::size_t after = front_matter(text, size, b);
    text += after;
    size -= after;

    int rc = md_parse(text, static_cast<MD_SIZE>(size), &parser, &b);
    b.close_leaf();
    return rc == 0;
}

std::string heading_slug(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (c >= 'A' && c <= 'Z') {
            out += static_cast<char>(c - 'A' + 'a');
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out += static_cast<char>(c);
        } else if (c == ' ') {
            out += '-';
        } else if (c >= 0x80) {
            out += static_cast<char>(c);  // keep non-ASCII letters as GitHub does
        }
    }
    return out;
}

}  // namespace readmd
