// ReadMD for Linux: see view.h. Sizes and rules match windows/src/view.cpp.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "view.h"

#include <gdk/gdk.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>

#include "readmd/theme.h"

namespace readmd_linux {

using readmd::Block;
using readmd::BlockKind;
namespace theme = readmd::theme;

namespace {

constexpr double kMaxContentWidth = 860, kSideMargin = 32, kTopMargin = 28, kBottomMargin = 48;
constexpr double kListIndent = 28, kQuoteIndent = 18, kQuoteBar = 4;
constexpr double kCodePadding = 12, kCellPadX = 10, kCellPadY = 6, kImageGap = 4;
constexpr double kHeadingSizes[6] = {30, 24, 20, 17, 16, 15};
constexpr double kBodySize = 16, kCodeSize = 14;
constexpr const char* kTextFont = "Red Hat Text";
constexpr const char* kMonoFont = "Red Hat Mono";

constexpr std::size_t kMaxSlice = 6000;
constexpr std::size_t kMaxSliceLines = 100;
constexpr std::size_t kRowsPerUnit = 40;
constexpr std::size_t kCachedUnits = 600;

double margin_top_of(const Block& b) {
    if (b.kind == BlockKind::Heading) return b.level <= 2 ? 24 : 20;
    return b.kind == BlockKind::Rule ? 12 : 0;
}

double margin_bottom_of(const Block& b) {
    switch (b.kind) {
    case BlockKind::Heading: return b.level <= 2 ? 16 : 8;
    case BlockKind::Paragraph: return b.tight ? 4 : 12;
    case BlockKind::Code: return 16;
    case BlockKind::Rule: return 20;
    case BlockKind::Table: return 16;
    }
    return 12;
}

int level_of(const Block& b) { return std::min(std::max(b.level, 1), 6); }

double font_size_of(const Block& b) {
    if (b.kind == BlockKind::Heading) return kHeadingSizes[level_of(b) - 1];
    return b.kind == BlockKind::Code ? kCodeSize : kBodySize;
}

// The part [begin, end) of a paragraph or code block, with its styles.
readmd::Inline slice(const readmd::Inline& in, std::uint32_t begin, std::uint32_t end) {
    readmd::Inline out;
    out.text = in.text.substr(begin, end - begin);
    auto it = std::lower_bound(in.spans.begin(), in.spans.end(), begin,
                               [](const readmd::Span& s, std::uint32_t at) { return s.end < at; });
    for (; it != in.spans.end() && it->start < end; ++it) {
        readmd::Span s = *it;
        s.start = std::max(s.start, begin) - begin;
        s.end = std::min(s.end, end) - begin;
        out.spans.push_back(s);
    }
    return out;
}

// Pango needs valid UTF-8. Bad bytes (and NULs) become '?', one for one, so
// that style offsets stay right.
void sanitize(std::string& s) {
    std::size_t at = 0;
    const char* bad = nullptr;
    while (!g_utf8_validate(s.data() + at, static_cast<gssize>(s.size() - at), &bad)) {
        at = static_cast<std::size_t>(bad - s.data());
        s[at] = '?';
    }
}

// The rectangles that bytes [start, end) of a layout cover.
std::vector<Rect> range_rects(PangoLayout* layout, int start, int end) {
    std::vector<Rect> out;
    if (end <= start) return out;
    PangoLayoutIter* it = pango_layout_get_iter(layout);
    do {
        PangoLayoutLine* line = pango_layout_iter_get_line_readonly(it);
        const int a = pango_layout_line_get_start_index(line), b = a + pango_layout_line_get_length(line);
        if (b < start || a >= end) continue;
        PangoRectangle logical;
        pango_layout_iter_get_line_extents(it, nullptr, &logical);
        int* ranges = nullptr;
        int n = 0;
        pango_layout_line_get_x_ranges(line, std::max(a, start), std::min(b, end), &ranges, &n);
        int y0 = 0, y1 = 0;
        pango_layout_iter_get_line_yrange(it, &y0, &y1);
        for (int i = 0; i < n; ++i) {
            // x ranges are from the layout's left edge, alignment included.
            Rect r{pango_units_to_double(ranges[2 * i]), pango_units_to_double(y0),
                   pango_units_to_double(ranges[2 * i + 1] - ranges[2 * i]), pango_units_to_double(y1 - y0)};
            if (r.w > 0) out.push_back(r);
        }
        g_free(ranges);
    } while (pango_layout_iter_next_line(it));
    pango_layout_iter_free(it);
    return out;
}

void layout_size(PangoLayout* layout, double* w, double* h) {
    PangoRectangle logical;
    pango_layout_get_extents(layout, nullptr, &logical);
    if (w) *w = pango_units_to_double(logical.width);
    if (h) *h = pango_units_to_double(logical.height);
}

double first_line_center(PangoLayout* layout) {
    PangoRectangle r;
    pango_layout_index_to_pos(layout, 0, &r);
    return pango_units_to_double(r.y + r.height / 2);
}

const char* bullet_for(int level) {
    return level == 1 ? "\u2022" : level == 2 ? "\u25E6" : "\u25AA";
}

void rounded(cairo_t* cr, const Rect& r, double radius) {
    if (radius <= 0) {
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        return;
    }
    const double q = G_PI / 2;
    cairo_new_sub_path(cr);
    cairo_arc(cr, r.x + r.w - radius, r.y + radius, radius, -q, 0);
    cairo_arc(cr, r.x + r.w - radius, r.y + r.h - radius, radius, 0, q);
    cairo_arc(cr, r.x + radius, r.y + r.h - radius, radius, q, 2 * q);
    cairo_arc(cr, r.x + radius, r.y + radius, radius, 2 * q, 3 * q);
    cairo_close_path(cr);
}

// A text as code points with the byte offset of each (and of the end).
struct Chars {
    std::u32string c;
    std::vector<int> at;
    explicit Chars(const std::string& s, bool lower) {
        const char* p = s.data();
        const char* end = p + s.size();
        while (p < end) {
            gunichar u = g_utf8_get_char(p);
            at.push_back(static_cast<int>(p - s.data()));
            c.push_back(static_cast<char32_t>(lower ? g_unichar_tolower(u) : u));
            p = g_utf8_next_char(p);
        }
        at.push_back(static_cast<int>(s.size()));
    }
    std::size_t index_of(int offset) const {
        return static_cast<std::size_t>(std::lower_bound(at.begin(), at.end(), offset) - at.begin());
    }
};

bool is_word_char(char32_t c) { return g_unichar_isalnum(c) || c == U'_'; }

}  // namespace

std::string percent_decode(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && g_ascii_isxdigit(s[i + 1]) && g_ascii_isxdigit(s[i + 2])) {
            out += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string url_scheme(const std::string& s) {
    const std::size_t colon = s.find(':');
    if (colon == std::string::npos || colon < 2) return std::string();
    std::string scheme;
    for (std::size_t i = 0; i < colon; ++i) {
        const char c = s[i];
        if (!(g_ascii_isalpha(c) || (i > 0 && (g_ascii_isdigit(c) || c == '+' || c == '-' || c == '.'))))
            return std::string();
        scheme += g_ascii_tolower(c);
    }
    return scheme;
}

void set_color(cairo_t* cr, int color, bool dark) {
    const std::uint32_t c = (dark ? theme::kDarkColors : theme::kLightColors)[color];
    cairo_set_source_rgb(cr, ((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0);
}

DocumentView::DocumentView() {
    PangoContext* c = pango_font_map_create_context(pango_cairo_font_map_get_default());
    // The same line breaks at every zoom and on paper.
    cairo_font_options_t* options = cairo_font_options_create();
    cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options(c, options);
    cairo_font_options_destroy(options);
    pango_context_set_round_glyph_positions(c, FALSE);
    pango_.reset(c, g_object_unref);
}

DocumentView::Layout DocumentView::new_layout(const char* family, double size, int weight, double width) const {
    Layout layout(pango_layout_new(pango_.get()), g_object_unref);
    PangoFontDescription* font = pango_font_description_new();
    pango_font_description_set_family(font, family);
    pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
    pango_font_description_set_weight(font, static_cast<PangoWeight>(weight));
    pango_layout_set_font_description(layout.get(), font);
    pango_font_description_free(font);
    if (width > 0) pango_layout_set_width(layout.get(), pango_units_from_double(width));
    pango_layout_set_wrap(layout.get(), PANGO_WRAP_WORD_CHAR);
    return layout;
}

bool DocumentView::make_layout(const readmd::Inline& in, const Block& b, double width, bool header,
                               TextItem& item) const {
    const bool code = b.kind == BlockKind::Code;
    const double size = font_size_of(b);
    int weight = header ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL;
    if (b.kind == BlockKind::Heading) weight = b.level <= 2 ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_BOLD;
    item.text = in.text;
    item.layout = new_layout(code ? kMonoFont : kTextFont, size, weight, std::max(1.0, width));
    pango_layout_set_text(item.layout.get(), item.text.data(), static_cast<int>(item.text.size()));

    PangoAttrList* attrs = pango_attr_list_new();
    const auto n = static_cast<std::uint32_t>(in.text.size());
    for (const readmd::Span& s : in.spans) {
        const int a = static_cast<int>(std::min(s.start, n)), z = static_cast<int>(std::min(s.end, n));
        if (z <= a) continue;
        auto add = [&](PangoAttribute* attr) {
            attr->start_index = static_cast<guint>(a);
            attr->end_index = static_cast<guint>(z);
            pango_attr_list_insert(attrs, attr);
        };
        auto color = [&](int which) {
            const std::uint32_t c = (dark_ ? theme::kDarkColors : theme::kLightColors)[which];
            add(pango_attr_foreground_new(((c >> 16) & 255) * 257, ((c >> 8) & 255) * 257, (c & 255) * 257));
        };
        if (s.flags & readmd::kBold) add(pango_attr_weight_new(PANGO_WEIGHT_BOLD));
        if (s.flags & readmd::kItalic) add(pango_attr_style_new(PANGO_STYLE_ITALIC));
        if (s.flags & readmd::kStrike) add(pango_attr_strikethrough_new(TRUE));
        if (s.flags & readmd::kUnderline) add(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
        if (s.flags & readmd::kCode) {
            add(pango_attr_family_new(kMonoFont));
            add(pango_attr_size_new_absolute(pango_units_from_double(size * 0.88)));
            item.codes.push_back({a, z, -1});
        }
        if (s.flags & readmd::kHighlight) item.marks.push_back({a, z, -1});
        if (s.flags & readmd::kSynKeyword) color(theme::kSynKeyword);
        if (s.flags & readmd::kSynString) color(theme::kSynString);
        if (s.flags & readmd::kSynComment) color(theme::kSynComment);
        if (s.flags & readmd::kSynNumber) color(theme::kSynNumber);
        if (s.flags & (readmd::kSuperscript | readmd::kSubscript)) {
            add(pango_attr_size_new_absolute(pango_units_from_double(size * 0.72)));
            // Raised by a third of the text size, or lowered by a sixth.
            add(pango_attr_rise_new(pango_units_from_double((s.flags & readmd::kSubscript) ? -0.16 * size
                                                                                           : 0.34 * size)));
        }
        if (s.flags & readmd::kFootnote) color(theme::kLink);
        if (s.flags & readmd::kImage) {  // alt text of an image that isn't shown
            add(pango_attr_style_new(PANGO_STYLE_ITALIC));
            color(theme::kMuted);
        }
        if ((s.flags & readmd::kLink) && s.link >= 0) {
            color(theme::kLink);
            if (!item.links.empty() && item.links.back().link == s.link && item.links.back().end == a)
                item.links.back().end = z;
            else
                item.links.push_back({a, z, s.link});
        }
    }
    pango_layout_set_attributes(item.layout.get(), attrs);
    pango_attr_list_unref(attrs);
    return true;
}

// ---- Units ----

void DocumentView::build_units() {
    units_.clear();
    headings_.clear();
    for (std::size_t bi = 0; bi < doc_.blocks.size(); ++bi) {
        const Block& b = doc_.blocks[bi];
        if (hidden(b)) continue;
        Unit u;
        u.block = static_cast<std::uint32_t>(bi);
        if (b.kind == BlockKind::Heading)
            headings_.push_back({static_cast<int>(units_.size()), static_cast<int>(bi), level_of(b)});
        if (b.kind == BlockKind::Rule) {
            units_.push_back(u);
            continue;
        }
        if (b.kind == BlockKind::Table) {
            const std::size_t rows = b.table.rows.size();
            std::size_t from = 0;
            do {
                const std::size_t to = std::min(rows, from + kRowsPerUnit);
                u.begin = static_cast<std::uint32_t>(from);
                u.end = static_cast<std::uint32_t>(to);
                u.lines = static_cast<std::uint32_t>(to - from);
                u.first = from == 0;
                u.last = to == rows;
                units_.push_back(u);
                from = to;
            } while (from < rows);
            continue;
        }
        const std::string& t = b.content.text;
        const bool code = b.kind == BlockKind::Code;
        std::size_t pos = 0;
        bool newline_before = false;
        for (;;) {
            std::size_t end = t.size(), next = t.size(), lines = 1;
            bool cut = false, cut_at_newline = false;
            const std::size_t window = std::min(t.size(), pos + kMaxSlice);
            std::size_t last_newline = std::string::npos, last_space = std::string::npos;
            for (std::size_t i = pos; i < window; ++i) {
                if (t[i] == ' ') last_space = i;
                if (t[i] != '\n' || i + 1 >= t.size()) continue;
                last_newline = i;
                if (code && lines == kMaxSliceLines) {
                    end = i;
                    next = i + 1;
                    cut = cut_at_newline = true;
                    break;
                }
                ++lines;
            }
            if (!cut && window < t.size()) {
                if (last_newline != std::string::npos && last_newline > pos) {
                    end = last_newline;
                    next = last_newline + 1;
                    cut_at_newline = true;
                    --lines;
                } else if (last_space != std::string::npos && last_space > pos) {
                    end = next = last_space + 1;
                } else {
                    end = window;
                    while (end > pos + 1 && (static_cast<unsigned char>(t[end]) & 0xC0) == 0x80) --end;
                    next = end;
                }
            }
            u.begin = static_cast<std::uint32_t>(pos);
            u.end = static_cast<std::uint32_t>(end);
            u.lines = static_cast<std::uint32_t>(lines);
            u.first = pos == 0;
            u.last = next >= t.size();
            u.newline_before = newline_before;
            units_.push_back(u);
            if (next >= t.size()) break;
            pos = next;
            newline_before = cut_at_newline;
        }
    }
}

void DocumentView::set_document(readmd::Document&& doc, const std::string& base_dir) {
    doc_ = std::move(doc);
    has_doc_ = true;
    base_dir_ = base_dir;
    columns_.clear();
    images_.clear();
    image_index_.clear();
    for (Block& b : doc_.blocks) {
        sanitize(b.content.text);
        sanitize(b.info);
        for (auto& row : b.table.rows)
            for (auto& cell : row.cells) sanitize(cell.text);
        // A summary line gets a triangle and becomes a link that opens its section.
        if (!b.fold_head) continue;
        const bool open = doc_.fold_open[static_cast<std::size_t>(b.fold_head) - 1];
        b.content.text.insert(0, open ? "\u25BE " : "\u25B8 ");
        readmd::Span s;
        s.end = static_cast<std::uint32_t>(b.content.text.size());
        s.flags = readmd::kBold | readmd::kLink;
        s.link = static_cast<int>(doc_.links.size());
        doc_.links.push_back("readmd:fold:" + std::to_string(b.fold_head));
        b.content.spans.assign(1, s);
    }
    reset_units();
}

bool DocumentView::hidden(const Block& b) const {
    for (int id : b.folds)
        if (!doc_.fold_open[static_cast<std::size_t>(id) - 1]) return true;
    return false;
}

void DocumentView::toggle_fold(int id) {
    if (id < 1 || static_cast<std::size_t>(id) > doc_.fold_open.size()) return;
    const std::size_t i = static_cast<std::size_t>(id) - 1;
    doc_.fold_open[i] = !doc_.fold_open[i];
    for (Block& b : doc_.blocks)
        if (b.fold_head == id) b.content.text.replace(0, 3, doc_.fold_open[i] ? "\u25BE" : "\u25B8");
    reset_units();
}

void DocumentView::reset_units() {
    cache_.clear();
    build_units();
    heights_.clear();
    sums_.clear();
    ++generation_;
    clear_selection();
    invalidate_layout();
}

void DocumentView::set_dark(bool dark) {
    if (dark == dark_) return;
    dark_ = dark;
    cache_.clear();  // colours are stored in the layouts
}

// ---- Images ----

int DocumentView::load_image(const std::string& src_in) {
    if (src_in.empty()) return -1;
    std::string src = src_in;
    const std::string scheme = url_scheme(src);
    if (scheme == "file") {
        src = src.substr(5);
        while (src.size() > 1 && src[0] == '/' && src[1] == '/') src.erase(0, 1);
    } else if (!scheme.empty()) {
        return -1;  // remote images are not loaded (local files only)
    }
    const std::size_t cut = src.find_first_of("?#");
    if (cut != std::string::npos) src.resize(cut);
    src = percent_decode(src);
    char* full = g_canonicalize_filename(src.c_str(), base_dir_.c_str());
    const std::string path = full;
    g_free(full);
    auto known = image_index_.find(path);
    if (known != image_index_.end()) return images_[static_cast<std::size_t>(known->second)] ? known->second : -1;

    std::shared_ptr<GdkPixbuf> image;
    int w = 0, h = 0;
    // Only ordinary files (a device or pipe would block), and not absurdly big.
    if (g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR) && gdk_pixbuf_get_file_info(path.c_str(), &w, &h) &&
        w > 0 && h > 0 && static_cast<long long>(w) * h <= 64LL * 1024 * 1024) {
        if (GdkPixbuf* p = gdk_pixbuf_new_from_file(path.c_str(), nullptr)) image.reset(p, g_object_unref);
    }
    images_.push_back(image);
    image_index_[path] = static_cast<int>(images_.size()) - 1;
    return image ? static_cast<int>(images_.size()) - 1 : -1;
}

bool DocumentView::image_paragraph(const readmd::Inline& in, std::vector<FoundImage>& list) {
    list.clear();
    if (in.spans.empty() || in.text.size() > 4000) return false;
    for (std::size_t i = 0; i < in.text.size(); ++i) {
        const char c = in.text[i];
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') continue;
        bool covered = false;
        for (const readmd::Span& s : in.spans)
            if ((s.flags & readmd::kImage) && s.start <= i && i < s.end) { covered = true; break; }
        if (!covered) return false;
    }
    std::uint32_t last_end = 0xFFFFFFFF;
    int last_image = -1;
    for (const readmd::Span& s : in.spans) {
        if (!(s.flags & readmd::kImage) || s.image < 0) continue;
        if (s.image == last_image && s.start == last_end) { last_end = s.end; continue; }
        const int idx = load_image(doc_.links[static_cast<std::size_t>(s.image)]);
        if (idx < 0) return false;
        list.push_back({idx, (s.flags & readmd::kLink) ? s.link : -1});
        last_image = s.image;
        last_end = s.end;
    }
    return !list.empty();
}

// ---- Tables ----

const std::vector<double>& DocumentView::column_widths(int block, double avail) {
    auto found = columns_.find(block);
    if (found != columns_.end()) return found->second;

    constexpr std::size_t kSample = 200;
    const Block& b = doc_.blocks[static_cast<std::size_t>(block)];
    const readmd::Table& t = b.table;
    const std::size_t cols = t.column_count();
    std::vector<std::size_t> longest(cols, 0);
    for (std::size_t r = 0; r < t.rows.size(); ++r)
        for (std::size_t c = 0; c < cols && c < t.rows[r].cells.size(); ++c) {
            const auto& cells = t.rows[longest[c]].cells;
            if (c >= cells.size() || t.rows[r].cells[c].text.size() > cells[c].text.size()) longest[c] = r;
        }

    std::vector<double> natural(cols, 0), minimum(cols, 0);
    auto measure = [&](std::size_t r, std::size_t c) {
        if (c >= t.rows[r].cells.size()) return;
        TextItem item;
        make_layout(t.rows[r].cells[c], b, 100000, t.rows[r].header, item);
        double w = 0, mn = 0;
        layout_size(item.layout.get(), &w, nullptr);
        pango_layout_set_wrap(item.layout.get(), PANGO_WRAP_WORD);
        pango_layout_set_width(item.layout.get(), 1);  // the longest word
        layout_size(item.layout.get(), &mn, nullptr);
        natural[c] = std::max(natural[c], w);
        minimum[c] = std::max(minimum[c], mn);
    };
    for (std::size_t c = 0; c < cols; ++c) {
        for (std::size_t r = 0; r < t.rows.size() && r < kSample; ++r) measure(r, c);
        if (longest[c] >= kSample) measure(longest[c], c);
    }

    // Natural widths if they fit; otherwise the widest columns are capped at a
    // common limit, never below their longest word.
    const double avail_text = avail - static_cast<double>(cols) * 2 * kCellPadX - 1;
    double sum_nat = 0;
    for (std::size_t c = 0; c < cols; ++c) {
        natural[c] = std::ceil(natural[c]) + 1;
        minimum[c] = std::ceil(minimum[c]) + 1;
        sum_nat += natural[c];
    }
    auto capped = [&](std::size_t c, double limit) { return std::max(minimum[c], std::min(natural[c], limit)); };
    double limit = 1e9;
    if (sum_nat > avail_text) {
        double lo = 0, hi = 0;
        for (double n : natural) hi = std::max(hi, n);
        for (int iter = 0; iter < 30; ++iter) {
            const double mid = (lo + hi) / 2;
            double sum = 0;
            for (std::size_t c = 0; c < cols; ++c) sum += capped(c, mid);
            if (sum <= avail_text) lo = mid; else hi = mid;
        }
        limit = lo;
    }
    std::vector<double> width(cols);
    for (std::size_t c = 0; c < cols; ++c) width[c] = std::floor(capped(c, limit));
    return columns_.emplace(block, std::move(width)).first->second;
}

void DocumentView::layout_table(const Unit& u, double x, double& y, double avail, Laid& out) {
    const Block& b = doc_.blocks[u.block];
    const readmd::Table& t = b.table;
    const std::size_t cols = t.column_count();
    if (cols == 0 || t.rows.empty()) return;
    const std::vector<double>& width = column_widths(static_cast<int>(u.block), avail);
    std::vector<double> col_x(cols + 1);
    col_x[0] = x;
    for (std::size_t c = 0; c < cols; ++c) col_x[c + 1] = col_x[c] + width[c] + 2 * kCellPadX;

    std::size_t headers = 0;
    while (headers < t.rows.size() && t.rows[headers].header) ++headers;

    const readmd::Inline empty;
    const double top = y;
    for (std::size_t r = u.begin; r < u.end; ++r) {
        const double row_top = y;
        double row_h = 0;
        const std::size_t first_item = out.items.size();
        for (std::size_t c = 0; c < cols; ++c) {
            const readmd::Inline& in = c < t.rows[r].cells.size() ? t.rows[r].cells[c] : empty;
            TextItem item;
            make_layout(in, b, width[c], t.rows[r].header, item);
            if (t.align[c] == readmd::Align::Center) pango_layout_set_alignment(item.layout.get(), PANGO_ALIGN_CENTER);
            if (t.align[c] == readmd::Align::Right) pango_layout_set_alignment(item.layout.get(), PANGO_ALIGN_RIGHT);
            layout_size(item.layout.get(), nullptr, &item.h);
            item.x = col_x[c] + kCellPadX;
            item.y = y + kCellPadY;
            item.w = width[c];
            row_h = std::max(row_h, item.h);
            out.items.push_back(std::move(item));
        }
        row_h += 2 * kCellPadY;
        if (t.rows[r].header)
            out.fills.push_back({{x, y, col_x[cols] - x, row_h}, theme::kTableHeadBg, 0});
        else if ((r - headers) % 2 == 1)
            out.fills.push_back({{x, y, col_x[cols] - x, row_h}, theme::kZebra, 0});
        y += row_h;
        for (std::size_t i = first_item; i < out.items.size(); ++i) {
            add_backgrounds(out.items[i].marks, out.items[i], theme::kMark, out);
            add_backgrounds(out.items[i].codes, out.items[i], theme::kInlineCodeBg, out);
        }
        out.lines.push_back({x, row_top + 0.5, col_x[cols], row_top + 0.5, theme::kRule, 1});
    }
    if (u.last) out.lines.push_back({x, y + 0.5, col_x[cols], y + 0.5, theme::kRule, 1});
    for (std::size_t c = 0; c <= cols; ++c)
        out.lines.push_back({col_x[c] + 0.5, top, col_x[c] + 0.5, y, theme::kRule, 1});
    if (u.last) y += 1;
}

void DocumentView::add_backgrounds(const std::vector<Range>& ranges, const TextItem& item, int color,
                                   Laid& out) const {
    for (const Range& range : ranges)
        for (const Rect& r : range_rects(item.layout.get(), range.start, range.end))
            out.fills.push_back({{item.x + r.x - 3, item.y + r.y + 1, r.w + 6, r.h - 2}, color, 3});
}

// ---- Heights ----

double DocumentView::block_width(const Block& b) const {
    double x = left_;
    for (int c : b.containers) x += c > 0 ? kQuoteIndent : kListIndent;
    return std::max(80.0, left_ + content_w_ - x);
}

double DocumentView::gap_of(int unit) const {
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    if (!u.first) return 0;
    if (u.block == 0) return kTopMargin;
    return std::max(margin_bottom_of(doc_.blocks[u.block - 1]), margin_top_of(doc_.blocks[u.block]));
}

double DocumentView::estimate(int unit) const {
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    const Block& b = doc_.blocks[u.block];
    const double size = font_size_of(b), line = std::ceil(size * 1.33);
    double h = gap_of(unit);
    switch (b.kind) {
    case BlockKind::Rule: h += 2; break;
    case BlockKind::Table: h += u.lines * (line + 2 * kCellPadY); break;
    default: {
        const bool code = b.kind == BlockKind::Code;
        const double width = block_width(b) - (code ? 2 * kCodePadding : 0);
        const double per_line = std::max(1.0, std::floor(width / (size * (code ? 0.6 : 0.5))));
        const double wrapped = std::ceil((u.end - u.begin) / per_line);
        h += std::max(static_cast<double>(u.lines), wrapped) * line;
        if (code) h += (u.first ? kCodePadding : 0) + (u.last ? kCodePadding : 0);
        if (b.kind == BlockKind::Heading && b.level <= 2) h += 8;
        break;
    }
    }
    if (static_cast<std::size_t>(unit) + 1 == units_.size()) h += kBottomMargin;
    return h;
}

double DocumentView::top_of(int unit) const {
    double sum = 0;
    for (std::size_t i = std::min(static_cast<std::size_t>(std::max(unit, 0)), heights_.size()); i > 0; i &= i - 1)
        sum += sums_[i];
    return sum;
}

int DocumentView::unit_at(double y) const {
    const std::size_t n = heights_.size();
    if (n == 0) return 0;
    std::size_t step = 1, pos = 0;
    while (step * 2 <= n) step *= 2;
    for (; step > 0; step /= 2)
        if (pos + step <= n && sums_[pos + step] <= y) {
            pos += step;
            y -= sums_[pos];
        }
    return static_cast<int>(std::min(pos, n - 1));
}

void DocumentView::set_height(int unit, double height) {
    const std::size_t i = static_cast<std::size_t>(unit);
    const double delta = height - heights_[i];
    if (delta == 0) return;
    heights_[i] = height;
    for (std::size_t k = i + 1; k <= heights_.size(); k += k & (0 - k)) sums_[k] += delta;
}

void DocumentView::layout(double width) {
    laid_out_width_ = width;
    cache_.clear();
    columns_.clear();
    content_w_ = std::min(kMaxContentWidth, std::max(160.0, width - 2 * kSideMargin));
    left_ = std::max(kSideMargin, std::floor((width - content_w_) / 2));
    const std::size_t n = units_.size();
    heights_.resize(n);
    sums_.assign(n + 1, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        heights_[i] = estimate(static_cast<int>(i));
        sums_[i + 1] += heights_[i];
        const std::size_t parent = (i + 1) + ((i + 1) & (0 - (i + 1)));
        if (parent <= n) sums_[parent] += sums_[i + 1];
    }
}

// ---- Laying out one unit ----

void DocumentView::build(int unit, Laid& out) {
    const Unit u = units_[static_cast<std::size_t>(unit)];
    const Block& b = doc_.blocks[u.block];

    double x = left_, marker_x = -1;
    int list_level = 0;
    bool in_quote = false;
    std::vector<double> quote_x(b.containers.size(), 0);
    for (std::size_t p = 0; p < b.containers.size(); ++p) {
        if (b.containers[p] > 0) {
            quote_x[p] = x;
            x += kQuoteIndent;
            in_quote = true;
        } else {
            marker_x = x;
            x += kListIndent;
            ++list_level;
        }
    }
    const double avail = block_width(b);
    double y = gap_of(unit);
    const double block_top = y;
    const bool whole = u.first && u.last;
    TextItem item;
    item.muted = in_quote;
    bool has_text_item = false;
    std::vector<FoundImage> pictures;

    auto text_item = [&](double left, double top, double width) {
        make_layout(whole ? b.content : slice(b.content, u.begin, u.end), b, width, false, item);
        layout_size(item.layout.get(), nullptr, &item.h);
        item.x = left;
        item.y = top;
        item.w = width;
        has_text_item = true;
    };

    switch (b.kind) {
    case BlockKind::Heading:
    case BlockKind::Paragraph: {
        if (b.kind == BlockKind::Paragraph && whole && image_paragraph(b.content, pictures)) {
            double cx = x, line_h = 0;
            for (const FoundImage& p : pictures) {
                GdkPixbuf* img = images_[static_cast<std::size_t>(p.image)].get();
                double w = gdk_pixbuf_get_width(img), h = gdk_pixbuf_get_height(img);
                if (w > avail) {
                    h *= avail / w;
                    w = avail;
                }
                if (cx > x && cx + w > x + avail) {
                    y += line_h + kImageGap;
                    cx = x;
                    line_h = 0;
                }
                out.images.push_back({{cx, y, w, h}, p.image, p.link});
                cx += w + kImageGap;
                line_h = std::max(line_h, h);
            }
            y += line_h;
            break;
        }
        text_item(x, y, avail);
        y += item.h;
        if (b.kind == BlockKind::Heading && b.level <= 2 && u.last) {
            y += 8;
            out.lines.push_back({x, y - 0.5, x + avail, y - 0.5, theme::kRule, 1});
        }
        break;
    }
    case BlockKind::Code: {
        const double pad = doc_.plain ? 0 : kCodePadding;  // a text file has no box
        text_item(x + pad, y + (u.first ? pad : 0), avail - 2 * pad);
        item.muted = false;
        const double bottom = item.y + item.h + (u.last ? pad : 0);
        // The backgrounds of neighbouring slices overlap, hiding the corners.
        if (!doc_.plain) {
            const double top = y - (u.first ? 0 : 8);
            out.fills.push_back({{x, top, avail, bottom + (u.last ? 0 : 8) - top}, theme::kCodeBg, 6});
        }
        y = bottom;
        break;
    }
    case BlockKind::Rule:
        out.fills.push_back({{x, y, avail, 2}, theme::kRule, 0});
        y += 2;
        break;
    case BlockKind::Table:
        layout_table(u, x, y, avail, out);
        break;
    }

    if (u.first && b.marker.present && marker_x >= 0) {
        const double line_top = has_text_item ? item.y : block_top;
        const double center = has_text_item ? item.y + first_line_center(item.layout.get()) : block_top + 11;
        if (b.marker.task >= 0) {
            const double s = 14, cx = marker_x + kListIndent - 8 - s;
            out.checks.push_back({{cx, center - s / 2, s, s}, b.marker.task == 1});
        } else {
            const std::string text = b.marker.ordered ? std::to_string(b.marker.number) + b.marker.delimiter
                                                      : std::string(bullet_for(list_level));
            Marker mk;
            mk.layout = new_layout(kTextFont, font_size_of(b), PANGO_WEIGHT_NORMAL, 0);
            pango_layout_set_text(mk.layout.get(), text.c_str(), -1);
            double w = 0;
            layout_size(mk.layout.get(), &w, nullptr);
            mk.x = marker_x + kListIndent - 8 - w;
            mk.y = line_top;
            mk.muted = in_quote;
            out.markers.push_back(mk);
        }
    }

    if (has_text_item) {
        add_backgrounds(item.marks, item, theme::kMark, out);
        add_backgrounds(item.codes, item, theme::kInlineCodeBg, out);
        out.items.push_back(std::move(item));
    }

    const Block* above = !u.first ? &b : (u.block > 0 ? &doc_.blocks[u.block - 1] : nullptr);
    for (std::size_t p = 0; p < b.containers.size(); ++p) {
        if (b.containers[p] <= 0) continue;
        const bool joined = above && p < above->containers.size() && above->containers[p] == b.containers[p];
        const double top = joined ? 0 : block_top;
        out.fills.push_back({{quote_x[p], top, kQuoteBar, y - top}, theme::kRule, 0});
    }

    if (static_cast<std::size_t>(unit) + 1 == units_.size()) y += kBottomMargin;
    out.height = y;
}

const DocumentView::Laid& DocumentView::ensure(int unit) {
    auto found = cache_.find(unit);
    if (found == cache_.end()) {
        found = cache_.emplace(unit, Laid()).first;
        build(unit, found->second);
        set_height(unit, found->second.height);
    }
    return found->second;
}

const DocumentView::Laid* DocumentView::laid(int unit) const {
    auto found = cache_.find(unit);
    return found == cache_.end() ? nullptr : &found->second;
}

void DocumentView::trim_cache(int first, int last) {
    if (cache_.size() <= kCachedUnits) return;
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it->first < first - 100 || it->first > last + 100) it = cache_.erase(it);
        else ++it;
    }
}

double DocumentView::realize(double scroll, double view_height) {
    const int n = static_cast<int>(units_.size());
    if (!has_doc_ || n == 0 || heights_.empty()) return 0;

    bool at_end = scroll > 0 && scroll >= content_height() - view_height - 0.5;
    double result = scroll;
    if (!at_end) {
        int first = unit_at(scroll);
        int anchor = first;
        for (int k = first; k < n && k < first + 20; ++k)
            if (laid(k)) { anchor = k; break; }
        const double offset = scroll - top_of(anchor);
        ensure(anchor);
        int j = anchor;
        while (j > 0 && (j > first || top_of(anchor) - top_of(j) < -offset)) ensure(--j);
        for (int k = 0; k < 3 && j > 0; ++k) ensure(--j);
        result = std::max(0.0, top_of(anchor) + offset);
        first = unit_at(result);
        int k = first;
        while (k < n && top_of(k) < result + view_height + 200) ensure(k++);
        trim_cache(first, k);
        at_end = result > content_height() - view_height;
    }
    if (at_end) {
        int k = n;
        double covered = 0;
        while (k > 0 && covered < view_height + 200) covered += ensure(--k).height;
        result = std::max(0.0, content_height() - view_height);
        trim_cache(k, n);
    }
    return result;
}

double DocumentView::position_at(double scroll) const {
    if (heights_.empty()) return 0;
    const int u = unit_at(scroll);
    const double h = heights_[static_cast<std::size_t>(u)];
    const double fraction = h > 0 ? (scroll - top_of(u)) / h : 0.0;
    return u + std::min(std::max(fraction, 0.0), 0.999);
}

double DocumentView::scroll_for_position(double position) {
    if (heights_.empty()) return 0;
    const int u = std::min(std::max(static_cast<int>(position), 0), static_cast<int>(heights_.size()) - 1);
    ensure(u);
    return top_of(u) + (position - std::floor(position)) * heights_[static_cast<std::size_t>(u)];
}

// ---- Drawing ----

void DocumentView::draw_unit_fills(cairo_t* cr, const Laid& l) const {
    for (const Fill& f : l.fills) {
        set_color(cr, f.color, dark_);
        rounded(cr, f.r, f.radius);
        cairo_fill(cr);
    }
}

void DocumentView::draw_unit(cairo_t* cr, const Laid& l) {
    for (const ImageBox& box : l.images) {
        GdkPixbuf* img = images_[static_cast<std::size_t>(box.image)].get();
        cairo_save(cr);
        cairo_translate(cr, box.r.x, box.r.y);
        cairo_scale(cr, box.r.w / gdk_pixbuf_get_width(img), box.r.h / gdk_pixbuf_get_height(img));
        gdk_cairo_set_source_pixbuf(cr, img, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    }
    for (const TextItem& it : l.items) {
        set_color(cr, it.muted ? theme::kMuted : theme::kText, dark_);
        cairo_move_to(cr, it.x, it.y);
        pango_cairo_show_layout(cr, it.layout.get());
    }
    for (const Marker& mk : l.markers) {
        set_color(cr, mk.muted ? theme::kMuted : theme::kText, dark_);
        cairo_move_to(cr, mk.x, mk.y);
        pango_cairo_show_layout(cr, mk.layout.get());
    }
    for (const Line& line : l.lines) {
        set_color(cr, line.color, dark_);
        cairo_set_line_width(cr, line.width);
        cairo_move_to(cr, line.x1, line.y1);
        cairo_line_to(cr, line.x2, line.y2);
        cairo_stroke(cr);
    }
    for (const Checkbox& c : l.checks) {
        if (c.checked) {
            set_color(cr, theme::kCheckFill, dark_);
            rounded(cr, c.r, 3);
            cairo_fill(cr);
            set_color(cr, theme::kWhite, dark_);
            cairo_set_line_width(cr, 2);
            cairo_move_to(cr, c.r.x + c.r.w * 0.22, c.r.y + c.r.w * 0.52);
            cairo_line_to(cr, c.r.x + c.r.w * 0.42, c.r.y + c.r.w * 0.72);
            cairo_line_to(cr, c.r.x + c.r.w * 0.78, c.r.y + c.r.w * 0.30);
        } else {
            set_color(cr, theme::kCheckBorder, dark_);
            cairo_set_line_width(cr, 1);
            rounded(cr, {c.r.x + 0.5, c.r.y + 0.5, c.r.w - 1, c.r.h - 1}, 3);
        }
        cairo_stroke(cr);
    }
}

void DocumentView::paint(cairo_t* cr, double scroll, double, double view_height) {
    if (!has_doc_ || heights_.empty()) return;
    struct Shown { const Laid* laid; int unit; double shift; };
    std::vector<Shown> shown;
    const int n = static_cast<int>(units_.size());
    for (int u = unit_at(scroll); u < n; ++u) {
        const double top = top_of(u) - scroll;
        if (top > view_height + 4) break;
        const Laid& l = ensure(u);
        shown.push_back({&l, u, std::round(top)});
    }
    auto at = [&](const Shown& s, auto&& draw) {
        cairo_save(cr);
        cairo_translate(cr, 0, s.shift);
        draw();
        cairo_restore(cr);
    };
    // Backgrounds for every unit first, so none covers its neighbour's text.
    for (const Shown& s : shown) at(s, [&] { draw_unit_fills(cr, *s.laid); });
    if (has_selection()) {
        const TextPos a = std::min(anchor_, focus_), z = std::max(anchor_, focus_);
        for (const Shown& sh : shown) {
            if (sh.unit < a.unit || sh.unit > z.unit) continue;
            at(sh, [&] {
                for (std::size_t i = 0; i < sh.laid->items.size(); ++i) {
                    const TextItem& it = sh.laid->items[i];
                    const TextPos begin = {sh.unit, static_cast<int>(i), 0};
                    const TextPos end = {sh.unit, static_cast<int>(i), static_cast<int>(it.text.size())};
                    if (end < a || z < begin) continue;
                    set_color(cr, theme::kSelection, dark_);
                    for (const Rect& r : range_rects(it.layout.get(), begin < a ? a.offset : 0,
                                                     z < end ? z.offset : end.offset))
                        cairo_rectangle(cr, it.x + r.x, it.y + r.y, r.w, r.h);
                    cairo_fill(cr);
                }
            });
        }
    }
    for (const Shown& s : shown) at(s, [&] { draw_unit(cr, *s.laid); });
}

// ---- Hit testing ----

TextPos DocumentView::hit_test(double x, double y, bool char_under) const {
    TextPos best;
    const TextItem* best_item = nullptr;
    double best_dy = 1e300, best_dx = 1e300, best_top = 0;
    if (heights_.empty()) return best;
    const int n = static_cast<int>(units_.size()), mid = unit_at(y);
    for (int u = std::max(0, mid - 4); u < n && u <= mid + 4; ++u) {
        const Laid* l = laid(u);
        if (!l) continue;
        const double top = top_of(u);
        for (std::size_t i = 0; i < l->items.size(); ++i) {
            const TextItem& it = l->items[i];
            const double local = y - top;
            const double dy = local < it.y ? it.y - local : (local > it.y + it.h ? local - (it.y + it.h) : 0.0);
            const double dx = x < it.x ? it.x - x : (x > it.x + it.w ? x - (it.x + it.w) : 0.0);
            if (dy < best_dy || (dy == best_dy && dx < best_dx)) {
                best_dy = dy;
                best_dx = dx;
                best_top = top;
                best_item = &it;
                best = {u, static_cast<int>(i), 0};
            }
        }
    }
    if (!best_item) return best;
    int index = 0, trailing = 0;
    pango_layout_xy_to_index(best_item->layout.get(), pango_units_from_double(x - best_item->x),
                             pango_units_from_double(y - best_top - best_item->y), &index, &trailing);
    const char* text = best_item->text.c_str();
    const char* p = text + index;
    if (!char_under)
        for (; trailing > 0 && *p; --trailing) p = g_utf8_next_char(p);
    best.offset = std::min(static_cast<int>(p - text), static_cast<int>(best_item->text.size()));
    return best;
}

bool DocumentView::link_at(double x, double y, std::string* href) const {
    if (heights_.empty()) return false;
    const int u = unit_at(y);
    const Laid* l = laid(u);
    if (!l) return false;
    const double local = y - top_of(u);
    for (const ImageBox& box : l->images)
        if (box.link >= 0 && x >= box.r.x && x <= box.r.x + box.r.w && local >= box.r.y && local <= box.r.y + box.r.h) {
            if (href) *href = doc_.links[static_cast<std::size_t>(box.link)];
            return true;
        }
    for (const TextItem& it : l->items) {
        if (it.links.empty() || local < it.y || local > it.y + it.h || x < it.x || x > it.x + it.w) continue;
        int index = 0, trailing = 0;
        if (!pango_layout_xy_to_index(it.layout.get(), pango_units_from_double(x - it.x),
                                      pango_units_from_double(local - it.y), &index, &trailing))
            return false;
        for (const Range& r : it.links)
            if (index >= r.start && index < r.end) {
                if (href) *href = doc_.links[static_cast<std::size_t>(r.link)];
                return true;
            }
        return false;
    }
    return false;
}

bool DocumentView::over_text(double x, double y) const {
    if (heights_.empty()) return false;
    const int u = unit_at(y);
    const Laid* l = laid(u);
    if (!l) return false;
    const double local = y - top_of(u);
    for (const TextItem& it : l->items) {
        if (local < it.y || local > it.y + it.h || x < it.x || x > it.x + it.w) continue;
        int index = 0, trailing = 0;
        return pango_layout_xy_to_index(it.layout.get(), pango_units_from_double(x - it.x),
                                        pango_units_from_double(local - it.y), &index, &trailing);
    }
    return false;
}

// ---- Selection and find, without laying anything out ----

void DocumentView::item_texts(int unit, std::vector<ItemText>& out) {
    out.clear();
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    const Block& b = doc_.blocks[u.block];
    switch (b.kind) {
    case BlockKind::Rule: break;
    case BlockKind::Table: {
        const std::size_t cols = b.table.column_count();
        for (std::size_t r = u.begin; r < u.end; ++r)
            for (std::size_t c = 0; c < cols; ++c)
                out.push_back({c < b.table.rows[r].cells.size() ? b.table.rows[r].cells[c].text : std::string(),
                               static_cast<int>(r)});
        break;
    }
    default: {
        std::vector<FoundImage> pictures;
        if (b.kind == BlockKind::Paragraph && u.first && u.last && image_paragraph(b.content, pictures)) break;
        out.push_back({b.content.text.substr(u.begin, u.end - u.begin), -1});
        break;
    }
    }
}

void DocumentView::select_all() {
    if (units_.empty()) return;
    anchor_ = {0, 0, 0};
    focus_ = {static_cast<int>(units_.size()) - 1, INT_MAX, 0};
}

std::string DocumentView::selected_text() {
    std::string out;
    if (!has_selection()) return out;
    const TextPos s = std::min(anchor_, focus_), e = std::max(anchor_, focus_);
    std::vector<ItemText> texts;
    bool have = false;
    std::uint32_t prev_block = 0;
    int prev_row = -1;
    for (int u = s.unit; u <= e.unit && u < static_cast<int>(units_.size()); ++u) {
        item_texts(u, texts);
        const Unit& unit = units_[static_cast<std::size_t>(u)];
        for (std::size_t i = 0; i < texts.size(); ++i) {
            const std::string& t = texts[i].text;
            const TextPos begin = {u, static_cast<int>(i), 0};
            const TextPos end = {u, static_cast<int>(i), static_cast<int>(t.size())};
            if (end < s || e < begin) continue;
            if (have) {
                if (prev_block != unit.block)
                    out += (doc_.blocks[prev_block].tight && doc_.blocks[unit.block].tight) ? "\n" : "\n\n";
                else if (texts[i].row >= 0)
                    out += texts[i].row == prev_row ? "\t" : "\n";
                else if (unit.newline_before)
                    out += "\n";
            }
            have = true;
            prev_block = unit.block;
            prev_row = texts[i].row;
            const int a = begin < s ? s.offset : 0, z = e < end ? e.offset : end.offset;
            if (z > a) out += t.substr(static_cast<std::size_t>(a), static_cast<std::size_t>(z - a));
        }
    }
    return out;
}

void DocumentView::select_word(TextPos p) {
    if (!p.valid()) return;
    const Laid* l = laid(p.unit);
    if (!l || p.item >= static_cast<int>(l->items.size())) return;
    const Chars t(l->items[static_cast<std::size_t>(p.item)].text, false);
    if (t.c.empty()) return;
    const std::size_t i = std::min(t.index_of(p.offset), t.c.size() - 1);
    auto kind = [](char32_t c) { return is_word_char(c) ? 0 : (c == U' ' || c == U'\t' || c == 0xA0) ? 1 : 2; };
    const int k = kind(t.c[i]);
    std::size_t a = i, b = i + 1;
    if (k != 2) {
        while (a > 0 && kind(t.c[a - 1]) == k) --a;
        while (b < t.c.size() && kind(t.c[b]) == k) ++b;
    }
    anchor_ = {p.unit, p.item, t.at[a]};
    focus_ = {p.unit, p.item, t.at[b]};
}

void DocumentView::select_paragraph(TextPos p) {
    if (!p.valid()) return;
    const Laid* l = laid(p.unit);
    if (!l || p.item >= static_cast<int>(l->items.size())) return;
    anchor_ = {p.unit, p.item, 0};
    focus_ = {p.unit, p.item, static_cast<int>(l->items[static_cast<std::size_t>(p.item)].text.size())};
}

bool DocumentView::find(const std::string& needle_in, bool forward, bool match_case, bool whole_word,
                        int start_unit) {
    const int n = static_cast<int>(units_.size());
    if (needle_in.empty() || n == 0 || !g_utf8_validate(needle_in.c_str(), -1, nullptr)) return false;
    const std::u32string needle = Chars(needle_in, !match_case).c;
    const std::size_t len = needle.size();

    TextPos start;
    if (has_selection())
        start = forward ? std::max(anchor_, focus_) : std::min(anchor_, focus_);
    else
        start = {std::min(std::max(start_unit, 0), n - 1), forward ? 0 : INT_MAX, forward ? 0 : INT_MAX};

    std::vector<ItemText> texts;
    for (int step = 0; step <= n; ++step) {
        const int u = forward ? (start.unit + step) % n : ((start.unit - step) % n + n) % n;
        item_texts(u, texts);
        const int count = static_cast<int>(texts.size());
        for (int k = 0; k < count; ++k) {
            const int i = forward ? k : count - 1 - k;
            if (step == 0 && (forward ? i < start.item : i > start.item)) continue;
            const bool partial = step == 0 && i == start.item;
            const Chars t(texts[static_cast<std::size_t>(i)].text, !match_case);
            if (t.c.size() < len) continue;
            auto whole_at = [&](std::size_t p) {
                return !whole_word || ((p == 0 || !is_word_char(t.c[p - 1])) &&
                                       (p + len >= t.c.size() || !is_word_char(t.c[p + len])));
            };
            std::size_t found = std::u32string::npos;
            if (forward) {
                const std::size_t from = partial ? t.index_of(start.offset) : 0;
                for (std::size_t p = t.c.find(needle, from); p != std::u32string::npos; p = t.c.find(needle, p + 1))
                    if (whole_at(p)) { found = p; break; }
            } else {
                std::size_t limit = t.c.size() - len;
                if (partial) {
                    const std::size_t at = t.index_of(start.offset);
                    if (at == 0) continue;
                    limit = std::min(limit, at - 1);
                }
                for (std::size_t p = t.c.rfind(needle, limit); p != std::u32string::npos;
                     p = (p == 0 ? std::u32string::npos : t.c.rfind(needle, p - 1)))
                    if (whole_at(p)) { found = p; break; }
            }
            if (found != std::u32string::npos) {
                anchor_ = {u, i, t.at[found]};
                focus_ = {u, i, t.at[found + len]};
                return true;
            }
        }
    }
    return false;
}

bool DocumentView::position_extent(TextPos p, double* top, double* bottom) {
    if (!p.valid() || p.unit >= static_cast<int>(heights_.size())) return false;
    const Laid& l = ensure(p.unit);
    if (p.item >= static_cast<int>(l.items.size())) return false;
    const TextItem& it = l.items[static_cast<std::size_t>(p.item)];
    PangoRectangle r;
    pango_layout_index_to_pos(it.layout.get(), p.offset, &r);
    *top = top_of(p.unit) + it.y + pango_units_to_double(r.y);
    *bottom = *top + pango_units_to_double(r.height);
    return true;
}

// ---- Headings ----

std::string DocumentView::heading_text(int index) const {
    const int block = headings_[static_cast<std::size_t>(index)].block;
    std::string text = doc_.blocks[static_cast<std::size_t>(block)].content.text.substr(0, 1000);
    sanitize(text);  // the cut may split a character
    for (char& c : text)
        if (c == '\n' || c == '\t') c = ' ';
    return text;
}

double DocumentView::heading_top(int index) const {
    const int u = headings_[static_cast<std::size_t>(index)].unit;
    return top_of(u) + (heights_.empty() ? 0.0 : gap_of(u));
}

double DocumentView::measure_heading(int index) {
    if (!heights_.empty()) ensure(headings_[static_cast<std::size_t>(index)].unit);
    return heading_top(index);
}

double DocumentView::heading_y(const std::string& slug) {
    std::string want = slug;
    for (char& c : want) c = g_ascii_tolower(c);
    for (std::size_t i = 0; i < headings_.size(); ++i) {
        const Block& b = doc_.blocks[static_cast<std::size_t>(headings_[i].block)];
        if (readmd::heading_slug(b.content.text) == want) return measure_heading(static_cast<int>(i));
    }
    return -1;
}

// ---- Printing ----

void DocumentView::copy_for_print(DocumentView& out) const {
    out.doc_ = doc_;
    out.base_dir_ = base_dir_;
    out.has_doc_ = has_doc_;
    out.images_.clear();
    out.image_index_.clear();
    out.dark_ = false;
    for (std::size_t i = 0; i < out.doc_.fold_open.size(); ++i) out.doc_.fold_open[i] = true;
    for (Block& b : out.doc_.blocks)
        if (b.fold_head) b.content.text.replace(0, 3, "\u25BE");
    out.reset_units();
}

void DocumentView::paginate_begin(double width, double page_height) {
    layout(width + 2 * kSideMargin);  // the screen's side margins, not printed
    page_height_ = page_height;
    breaks_.assign(1, 0.0);
    paginated_ = false;
}

double DocumentView::paginate_progress() const {
    const double total = content_height();
    return total > 0 ? std::min(1.0, breaks_.back() / total) : 1.0;
}

// Each page ends above the first line, table row or picture that would be cut.
bool DocumentView::paginate_step(int budget) {
    const int n = static_cast<int>(units_.size());
    while (!paginated_ && budget > 0) {
        if (n == 0) {
            breaks_.push_back(page_height_);
            paginated_ = true;
            break;
        }
        const double top = breaks_.back();
        std::vector<std::pair<double, double>> whole;
        const int first = unit_at(top);
        int k = first;
        for (; k < n && top_of(k) < top + page_height_; ++k, --budget) {
            const Laid& l = ensure(k);
            const double y = top_of(k);
            const bool table = doc_.blocks[units_[static_cast<std::size_t>(k)].block].kind == BlockKind::Table;
            for (const TextItem& it : l.items) {
                if (table) whole.emplace_back(y + it.y - 5.5, y + it.y + it.h + 5.5);
                PangoLayoutIter* iter = pango_layout_get_iter(it.layout.get());
                do {
                    int y0 = 0, y1 = 0;
                    pango_layout_iter_get_line_yrange(iter, &y0, &y1);
                    whole.emplace_back(y + it.y + pango_units_to_double(y0), y + it.y + pango_units_to_double(y1));
                } while (pango_layout_iter_next_line(iter));
                pango_layout_iter_free(iter);
            }
            for (const ImageBox& box : l.images) whole.emplace_back(y + box.r.y, y + box.r.y + box.r.h);
        }
        double end = top + page_height_;
        // Not past the end of what has been measured.
        if (end >= content_height() && k >= n) {
            breaks_.push_back(end);
            paginated_ = true;
            break;
        }
        std::sort(whole.begin(), whole.end());
        for (bool moved = true; moved;) {
            moved = false;
            for (const auto& span : whole)
                if (span.first < end - 0.01 && span.second > end + 0.01 && span.first > top + 1) {
                    end = span.first;
                    moved = true;
                }
        }
        breaks_.push_back(end);
        trim_cache(first, k);
    }
    return paginated_;
}

void DocumentView::print_page(cairo_t* cr, double top, double bottom) {
    const int n = static_cast<int>(units_.size());
    // Colour emoji reach a little below their line, more than their reported
    // size says. The page with the line keeps that strip and the next page
    // leaves it out; no letters start that close to the top of a line.
    constexpr double kOverhang = 2;
    const double above = top > 0 ? kOverhang : 0;
    cairo_save(cr);
    cairo_rectangle(cr, 0, above, content_w_, bottom - top + kOverhang - above);
    cairo_clip(cr);
    cairo_translate(cr, -left_, -top);
    for (int pass = 0; pass < 2; ++pass)
        for (int u = unit_at(top); u < n && top_of(u) < bottom; ++u) {
            const Laid& l = ensure(u);
            cairo_save(cr);
            cairo_translate(cr, 0, top_of(u));
            if (pass == 0) draw_unit_fills(cr, l); else draw_unit(cr, l);
            cairo_restore(cr);
        }
    cairo_restore(cr);
    trim_cache(unit_at(top), unit_at(bottom));
}

}  // namespace readmd_linux
