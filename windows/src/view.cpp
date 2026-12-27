// ReadMD for Windows: lays out and draws a readmd::Document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "view.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>

namespace readmd_win {

using readmd::Block;
using readmd::BlockKind;

namespace {

// Layout constants, in DIPs.
constexpr float kMaxContentWidth = 860.0f;
constexpr float kSideMargin = 32.0f;
constexpr float kTopMargin = 28.0f;
constexpr float kBottomMargin = 48.0f;
constexpr float kListIndent = 28.0f;
constexpr float kQuoteIndent = 18.0f;
constexpr float kQuoteBar = 4.0f;
constexpr float kCodePadding = 12.0f;
constexpr float kCellPadX = 10.0f;
constexpr float kCellPadY = 6.0f;
constexpr float kImageGap = 4.0f;

constexpr float kHeadingSizes[6] = {30.0f, 24.0f, 20.0f, 17.0f, 16.0f, 15.0f};
constexpr float kBodySize = 16.0f;
constexpr float kCodeSize = 14.0f;

const UINT32 kLightColors[] = {
    0x1F2328,  // kText
    0x59636E,  // kMuted
    0x0969DA,  // kLink
    0xF3F4F6,  // kCodeBg
    0xEAECEF,  // kInlineCodeBg
    0xD1D9E0,  // kRule
    0xF3F4F6,  // kTableHeadBg
    0xF9FAFB,  // kZebra
    0xB4D5FE,  // kSelection
    0x8C959F,  // kCheckBorder
    0x0969DA,  // kCheckFill
    0xFFFFFF,  // kWhite
    0xFFFFFF,  // kBackground
    0xF6F8FA,  // kSidebar
    0xFFF3A3,  // kMark
    0xCF222E,  // kSynKeyword
    0x0A3069,  // kSynString
    0x6E7781,  // kSynComment
    0x0550AE,  // kSynNumber
};
const UINT32 kDarkColors[] = {
    0xE6EDF3,  // kText
    0x9198A1,  // kMuted
    0x4493F8,  // kLink
    0x161B22,  // kCodeBg
    0x2D333B,  // kInlineCodeBg
    0x3D444D,  // kRule
    0x161B22,  // kTableHeadBg
    0x12161C,  // kZebra
    0x264F78,  // kSelection
    0x6E7681,  // kCheckBorder
    0x1F6FEB,  // kCheckFill
    0xFFFFFF,  // kWhite
    0x0D1117,  // kBackground
    0x010409,  // kSidebar
    0x6B5A10,  // kMark
    0xFF7B72,  // kSynKeyword
    0xA5D6FF,  // kSynString
    0x8B949E,  // kSynComment
    0x79C0FF,  // kSynNumber
};
static_assert(sizeof(kLightColors) / sizeof(kLightColors[0]) == kColorCount, "light colors");
static_assert(sizeof(kDarkColors) / sizeof(kDarkColors[0]) == kColorCount, "dark colors");

bool is_space(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }

// Superscript and subscript: a run drawn small and moved up or down.
// DirectWrite 1.0 cannot move a baseline, so the run is laid out on its own and
// placed as an inline object.
class Shifted final : public IDWriteInlineObject {
public:
    Shifted(IDWriteTextLayout* text, float width, float height, float baseline)
        : text_(text), width_(width), height_(height), baseline_(baseline) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWriteInlineObject)) {
            *out = this;
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = InterlockedDecrement(&refs_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE Draw(void* context, IDWriteTextRenderer* renderer, FLOAT x, FLOAT y, BOOL, BOOL,
                                   IUnknown*) override {
        return text_->Draw(context, renderer, x, y);
    }
    HRESULT STDMETHODCALLTYPE GetMetrics(DWRITE_INLINE_OBJECT_METRICS* m) override {
        *m = {width_, height_, baseline_, FALSE};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetOverhangMetrics(DWRITE_OVERHANG_METRICS* o) override {
        *o = {};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBreakConditions(DWRITE_BREAK_CONDITION* before,
                                                 DWRITE_BREAK_CONDITION* after) override {
        *before = *after = DWRITE_BREAK_CONDITION_NEUTRAL;
        return S_OK;
    }

private:
    ComPtr<IDWriteTextLayout> text_;
    float width_, height_, baseline_;
    LONG refs_ = 1;
};

// Windows 8.1 (6.3) added colour fonts to Direct2D.
bool has_color_fonts() {
    OSVERSIONINFOEXW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    v.dwMajorVersion = 6;
    v.dwMinorVersion = 3;
    DWORDLONG mask = VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL);
    mask = VerSetConditionMask(mask, VER_MINORVERSION, VER_GREATER_EQUAL);
    return VerifyVersionInfoW(&v, VER_MAJORVERSION | VER_MINORVERSION, mask) != FALSE;
}

const wchar_t* bullet_for(int list_level) {
    switch (list_level) {
    case 1: return L"\u2022";   // •
    case 2: return L"\u25E6";   // ◦
    default: return L"\u25AA";  // ▪
    }
}

}  // namespace

UINT32 theme_color(Color c, bool dark) { return (dark ? kDarkColors : kLightColors)[c]; }

std::string percent_decode(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// "https://..." -> "https"; "C:\x" or "a/b" -> "".
std::string url_scheme(const std::string& s) {
    std::size_t colon = s.find(':');
    if (colon == std::string::npos || colon < 2) return std::string();
    for (std::size_t i = 0; i < colon; ++i) {
        char c = s[i];
        bool ok = isalpha(static_cast<unsigned char>(c)) || (i > 0 && (isdigit(static_cast<unsigned char>(c)) ||
                                                                       c == '+' || c == '-' || c == '.'));
        if (!ok) return std::string();
    }
    std::string scheme = s.substr(0, colon);
    for (char& c : scheme) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return scheme;
}

std::wstring widen(const std::string& s, std::vector<UINT32>* map) {
    std::wstring out;
    out.reserve(s.size());
    if (map) map->assign(s.size() + 1, 0);
    std::size_t i = 0, n = s.size();
    while (i < n) {
        auto c = static_cast<unsigned char>(s[i]);
        unsigned cp = 0xFFFD;
        std::size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if (c >= 0xC2 && c <= 0xF4) {
            std::size_t need = c < 0xE0 ? 2 : (c < 0xF0 ? 3 : 4);
            unsigned v = c & (need == 2 ? 0x1F : need == 3 ? 0x0F : 0x07);
            bool ok = i + need <= n;
            for (std::size_t k = 1; ok && k < need; ++k) {
                auto cc = static_cast<unsigned char>(s[i + k]);
                if ((cc & 0xC0) != 0x80) ok = false;
                v = (v << 6) | (cc & 0x3F);
            }
            if (ok && ((need == 3 && v < 0x800) || (need == 4 && (v < 0x10000 || v > 0x10FFFF)) ||
                       (v >= 0xD800 && v <= 0xDFFF)))
                ok = false;
            if (ok) {
                cp = v;
                len = need;
            }
        }
        if (map)
            for (std::size_t k = 0; k < len; ++k) (*map)[i + k] = static_cast<UINT32>(out.size());
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out += static_cast<wchar_t>(0xD800 + (cp >> 10));
            out += static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
        } else {
            out += static_cast<wchar_t>(cp);
        }
        i += len;
    }
    if (map) (*map)[n] = static_cast<UINT32>(out.size());
    return out;
}

ComPtr<IDWriteTextFormat> DocumentView::make_format(const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight) {
    ComPtr<IDWriteTextFormat> f;
    if (SUCCEEDED(dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, size, L"", f.GetAddressOf())))
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    return f;
}

bool DocumentView::init(ID2D1Factory* d2d, IDWriteFactory* dwrite) {
    d2d_ = d2d;
    dwrite_ = dwrite;
    color_fonts_ = has_color_fonts();
    body_ = make_format(L"Segoe UI", kBodySize, DWRITE_FONT_WEIGHT_NORMAL);
    code_ = make_format(L"Consolas", kCodeSize, DWRITE_FONT_WEIGHT_NORMAL);
    for (int i = 0; i < 6; ++i)
        heading_formats_[i] = make_format(L"Segoe UI", kHeadingSizes[i],
                                   i < 2 ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_BOLD);
    // WIC 1 is the version available on Windows 7.
    CoCreateInstance(CLSID_WICImagingFactory1, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic_.GetAddressOf()));
    if (!body_ || !code_) return false;
    for (auto& h : heading_formats_)
        if (!h) return false;
    return true;
}

// ---- Units ----

namespace {

constexpr std::size_t kMaxSlice = 6000;      // bytes of text laid out as one piece
constexpr std::size_t kMaxSliceLines = 100;  // lines of code per piece
constexpr std::size_t kRowsPerUnit = 40;
constexpr std::size_t kCachedUnits = 600;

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

float margin_top_of(const Block& b) {
    if (b.kind == BlockKind::Heading) return b.level <= 2 ? 24.0f : 20.0f;
    return b.kind == BlockKind::Rule ? 12.0f : 0.0f;
}

float margin_bottom_of(const Block& b) {
    switch (b.kind) {
    case BlockKind::Heading: return b.level <= 2 ? 16.0f : 8.0f;
    case BlockKind::Paragraph: return b.tight ? 4.0f : 12.0f;
    case BlockKind::Code: return 16.0f;
    case BlockKind::Rule: return 20.0f;
    case BlockKind::Table: return 16.0f;
    }
    return 12.0f;
}

float font_size_of(const Block& b) {
    if (b.kind == BlockKind::Heading) return kHeadingSizes[std::min(std::max(b.level, 1), 6) - 1];
    return b.kind == BlockKind::Code ? kCodeSize : kBodySize;
}

}  // namespace

void DocumentView::build_units() {
    units_.clear();
    headings_.clear();
    for (std::size_t bi = 0; bi < doc_.blocks.size(); ++bi) {
        const Block& b = doc_.blocks[bi];
        if (hidden(b)) continue;
        Unit u;
        u.block = static_cast<std::uint32_t>(bi);
        if (b.kind == BlockKind::Heading)
            headings_.push_back({static_cast<int>(units_.size()), static_cast<int>(bi),
                                 std::min(std::max(b.level, 1), 6)});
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
            // Where this slice ends and the next one starts.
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

void DocumentView::set_document(readmd::Document&& doc, const std::wstring& base_dir) {
    doc_ = std::move(doc);
    has_doc_ = true;
    base_dir_ = base_dir;
    cache_.clear();
    columns_.clear();
    images_.clear();
    image_index_.clear();
    // A summary line gets a triangle and becomes a link that opens its section.
    for (Block& b : doc_.blocks) {
        if (!b.fold_head) continue;
        const bool open = doc_.fold_open[static_cast<std::size_t>(b.fold_head) - 1];
        b.content.text.insert(0, open ? "\xE2\x96\xBE " : "\xE2\x96\xB8 ");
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
        if (b.fold_head == id) b.content.text.replace(0, 3, doc_.fold_open[i] ? "\xE2\x96\xBE" : "\xE2\x96\xB8");
    cache_.clear();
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

void DocumentView::set_render_target(ID2D1RenderTarget* rt) {
    if (rt != rt_)
        for (auto& img : images_) img.bitmap.Reset();
    rt_ = rt;
    for (auto& b : brushes_) b.Reset();
    if (rt)
        for (int i = 0; i < kColorCount; ++i)
            rt->CreateSolidColorBrush(D2D1::ColorF(theme_color(static_cast<Color>(i), dark_)),
                                      brushes_[i].GetAddressOf());
    cache_.clear();  // link colors are brushes stored in the layouts
}

void DocumentView::set_dark(bool dark) {
    if (dark == dark_) return;
    dark_ = dark;
    set_render_target(rt_);
}

IDWriteTextFormat* DocumentView::format_for(const Block& b) const {
    if (b.kind == BlockKind::Heading) return heading_formats_[std::min(std::max(b.level, 1), 6) - 1].Get();
    if (b.kind == BlockKind::Code) return code_.Get();
    return body_.Get();
}

ComPtr<IDWriteTextLayout> DocumentView::make_layout(const readmd::Inline& in, IDWriteTextFormat* format,
                                                    float width, float font_size, TextItem& item) {
    std::vector<UINT32> map;
    item.text = widen(in.text, &map);
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(item.text.c_str(), static_cast<UINT32>(item.text.size()), format,
                                         std::max(1.0f, width), 1.0e6f, layout.GetAddressOf())))
        return layout;
    const auto n = static_cast<std::uint32_t>(in.text.size());
    for (const readmd::Span& s : in.spans) {
        UINT32 a = map[std::min(s.start, n)], b = map[std::min(s.end, n)];
        if (b <= a) continue;
        DWRITE_TEXT_RANGE r = {a, b - a};
        if (s.flags & readmd::kBold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, r);
        if (s.flags & readmd::kItalic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r);
        if (s.flags & readmd::kStrike) layout->SetStrikethrough(TRUE, r);
        if (s.flags & readmd::kCode) {
            layout->SetFontFamilyName(L"Consolas", r);
            layout->SetFontSize(font_size * 0.88f, r);
            item.codes.push_back({a, b - a, -1});
        }
        if (s.flags & readmd::kUnderline) layout->SetUnderline(TRUE, r);
        if (s.flags & readmd::kHighlight) item.marks.push_back({a, b - a, -1});
        const Color syntax = (s.flags & readmd::kSynKeyword)   ? kSynKeyword
                             : (s.flags & readmd::kSynString)  ? kSynString
                             : (s.flags & readmd::kSynComment) ? kSynComment
                             : (s.flags & readmd::kSynNumber)  ? kSynNumber
                                                               : kColorCount;
        if (syntax != kColorCount && brushes_[syntax]) layout->SetDrawingEffect(brushes_[syntax].Get(), r);
        const bool shifted = (s.flags & (readmd::kSuperscript | readmd::kSubscript)) != 0;
        if (s.flags & readmd::kFootnote) {
            if (brushes_[kLink]) layout->SetDrawingEffect(brushes_[kLink].Get(), r);
        }
        if (shifted && b - a <= 200) {
            const float reduced = font_size * 0.72f;
            ComPtr<IDWriteTextLayout> run;
            if (SUCCEEDED(dwrite_->CreateTextLayout(item.text.c_str() + a, b - a, format, 1.0e6f, 1.0e6f,
                                                    run.GetAddressOf()))) {
                const DWRITE_TEXT_RANGE all = {0, b - a};
                run->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                run->SetFontSize(reduced, all);
                if (s.flags & readmd::kBold) run->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
                if (s.flags & readmd::kItalic) run->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
                if ((s.flags & (readmd::kFootnote | readmd::kLink)) && brushes_[kLink])
                    run->SetDrawingEffect(brushes_[kLink].Get(), all);
                DWRITE_TEXT_METRICS tm = {};
                DWRITE_LINE_METRICS lm = {};
                UINT32 lines = 0;
                run->GetMetrics(&tm);
                if (SUCCEEDED(run->GetLineMetrics(&lm, 1, &lines))) {
                    // Raised by a third of the text size, or lowered by a sixth.
                    const float up = (s.flags & readmd::kSubscript) ? -0.16f * font_size : 0.34f * font_size;
                    ComPtr<IDWriteInlineObject> object;
                    object.Attach(new Shifted(run.Get(), tm.widthIncludingTrailingWhitespace, tm.height,
                                              lm.baseline + up));
                    layout->SetInlineObject(object.Get(), r);
                }
            }
        }
        if (s.flags & readmd::kImage) {
            // Alt text of an image that isn't shown.
            layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, r);
            if (brushes_[kMuted]) layout->SetDrawingEffect(brushes_[kMuted].Get(), r);
        }
        if ((s.flags & readmd::kLink) && s.link >= 0) {
            if (brushes_[kLink]) layout->SetDrawingEffect(brushes_[kLink].Get(), r);
            if (!item.links.empty() && item.links.back().link == s.link &&
                item.links.back().start + item.links.back().length == a)
                item.links.back().length += b - a;
            else
                item.links.push_back({a, b - a, s.link});
        }
    }
    item.layout = layout;
    return layout;
}

void DocumentView::add_code_backgrounds(const TextItem& item, Laid& out) {
    add_backgrounds(item.marks, item, kMark, out);
    add_backgrounds(item.codes, item, kInlineCodeBg, out);
}

void DocumentView::add_backgrounds(const std::vector<Range>& ranges, const TextItem& item, int color, Laid& out) {
    for (const Range& c : ranges) {
        UINT32 count = 0;
        item.layout->HitTestTextRange(c.start, c.length, 0, 0, nullptr, 0, &count);
        if (count == 0) continue;
        std::vector<DWRITE_HIT_TEST_METRICS> m(count);
        if (FAILED(item.layout->HitTestTextRange(c.start, c.length, 0, 0, m.data(), count, &count))) continue;
        for (UINT32 i = 0; i < count; ++i) {
            D2D1_RECT_F r = D2D1::RectF(item.x + m[i].left - 3, item.y + m[i].top + 1,
                                        item.x + m[i].left + m[i].width + 3, item.y + m[i].top + m[i].height - 1);
            out.fills.push_back({r, color, 3.0f});
        }
    }
}

float DocumentView::first_line_center(IDWriteTextLayout* layout) const {
    FLOAT px = 0, py = 0;
    DWRITE_HIT_TEST_METRICS m = {};
    if (SUCCEEDED(layout->HitTestTextPosition(0, FALSE, &px, &py, &m))) return m.top + m.height / 2;
    return 10.0f;
}

int DocumentView::load_image(const std::string& src_utf8) {
    if (!wic_ || src_utf8.empty()) return -1;
    std::string src = src_utf8;
    std::string scheme = url_scheme(src);
    if (scheme == "file") {
        src = src.substr(5);
        while (!src.empty() && src[0] == '/') src.erase(0, 1);  // file:///C:/x -> C:/x
    } else if (!scheme.empty()) {
        return -1;  // remote images are not loaded (local files only)
    }
    std::size_t cut = src.find_first_of("?#");
    if (cut != std::string::npos) src.resize(cut);
    std::wstring rel = widen(percent_decode(src));
    for (wchar_t& c : rel)
        if (c == L'/') c = L'\\';
    bool absolute = (rel.size() > 1 && rel[1] == L':') || (!rel.empty() && rel[0] == L'\\');
    std::wstring joined = absolute ? rel : base_dir_ + L"\\" + rel;
    wchar_t full[MAX_PATH * 4];
    DWORD len = GetFullPathNameW(joined.c_str(), static_cast<DWORD>(sizeof(full) / sizeof(full[0])), full, nullptr);
    std::wstring path = (len > 0 && len < sizeof(full) / sizeof(full[0])) ? std::wstring(full, len) : joined;

    std::wstring key = path;
    if (!key.empty()) CharLowerBuffW(&key[0], static_cast<DWORD>(key.size()));
    auto known = image_index_.find(key);
    if (known != image_index_.end())
        return images_[static_cast<std::size_t>(known->second)].failed ? -1 : known->second;

    Image img;
    img.path = path;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> conv;
    bool ok = SUCCEEDED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                        WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())) &&
              SUCCEEDED(decoder->GetFrame(0, frame.GetAddressOf())) &&
              SUCCEEDED(wic_->CreateFormatConverter(conv.GetAddressOf())) &&
              SUCCEEDED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                         nullptr, 0.0, WICBitmapPaletteTypeMedianCut)) &&
              SUCCEEDED(conv->GetSize(&img.width, &img.height)) && img.width > 0 && img.height > 0 &&
              static_cast<unsigned long long>(img.width) * img.height <= 64ull * 1024 * 1024;
    if (ok) img.source = conv;
    img.failed = !ok;
    images_.push_back(img);
    image_index_[key] = static_cast<int>(images_.size()) - 1;
    return ok ? static_cast<int>(images_.size()) - 1 : -1;
}

// True for a paragraph made only of images (and spaces) that all load; it is
// drawn as pictures and has no text.
bool DocumentView::image_paragraph(const readmd::Inline& in, std::vector<FoundImage>& list) {
    list.clear();
    if (in.spans.empty() || in.text.size() > 4000) return false;
    for (std::size_t i = 0; i < in.text.size(); ++i) {
        if (is_space(in.text[i])) continue;
        bool covered = false;
        for (const readmd::Span& s : in.spans)
            if ((s.flags & readmd::kImage) && s.start <= i && i < s.end) { covered = true; break; }
        if (!covered) return false;
    }
    std::uint32_t last_end = 0xFFFFFFFF;
    int last_image = -1;
    for (const readmd::Span& s : in.spans) {
        if (!(s.flags & readmd::kImage) || s.image < 0) continue;
        if (s.image == last_image && s.start == last_end) { last_end = s.end; continue; }  // same image, new run
        int idx = load_image(doc_.links[static_cast<std::size_t>(s.image)]);
        if (idx < 0) return false;
        list.push_back({idx, (s.flags & readmd::kLink) ? s.link : -1});
        last_image = s.image;
        last_end = s.end;
    }
    return !list.empty();
}

// Column widths come from the first rows and the longest cells, so that a
// table with a hundred thousand rows doesn't have to be measured whole.
const std::vector<float>& DocumentView::column_widths(int block, float avail) {
    auto found = columns_.find(block);
    if (found != columns_.end()) return found->second;

    constexpr std::size_t kSample = 200;
    const readmd::Table& t = doc_.blocks[static_cast<std::size_t>(block)].table;
    const std::size_t cols = t.column_count();
    std::vector<std::size_t> longest(cols, 0);
    for (std::size_t r = 0; r < t.rows.size(); ++r)
        for (std::size_t c = 0; c < cols && c < t.rows[r].cells.size(); ++c) {
            const auto& cells = t.rows[longest[c]].cells;
            if (c >= cells.size() || t.rows[r].cells[c].text.size() > cells[c].text.size()) longest[c] = r;
        }

    std::vector<float> natural(cols, 0.0f), minimum(cols, 0.0f);
    auto measure = [&](std::size_t r, std::size_t c) {
        if (c >= t.rows[r].cells.size()) return;
        TextItem item;
        if (!make_layout(t.rows[r].cells[c], body_.Get(), 100000.0f, kBodySize, item)) return;
        if (t.rows[r].header)
            item.layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, static_cast<UINT32>(item.text.size())});
        DWRITE_TEXT_METRICS m = {};
        item.layout->GetMetrics(&m);
        FLOAT mn = 0;
        item.layout->DetermineMinWidth(&mn);
        natural[c] = std::max(natural[c], m.widthIncludingTrailingWhitespace);
        minimum[c] = std::max(minimum[c], mn);
    };
    for (std::size_t c = 0; c < cols; ++c) {
        for (std::size_t r = 0; r < t.rows.size() && r < kSample; ++r) measure(r, c);
        if (longest[c] >= kSample) measure(longest[c], c);
    }

    // Column widths: natural if they fit. Otherwise cap the widest columns
    // at a common limit (never below their longest word), so short columns
    // keep their natural width and only long text wraps.
    float avail_text = avail - static_cast<float>(cols) * 2 * kCellPadX - 1;
    float sum_nat = 0;
    for (std::size_t c = 0; c < cols; ++c) {
        natural[c] = std::ceil(natural[c]) + 1;
        minimum[c] = std::ceil(minimum[c]) + 1;
        sum_nat += natural[c];
    }
    auto capped = [&](std::size_t c, float limit) { return std::max(minimum[c], std::min(natural[c], limit)); };
    float limit = 1e9f;
    if (sum_nat > avail_text) {
        float lo = 0, hi = 0;
        for (float n : natural) hi = std::max(hi, n);
        for (int iter = 0; iter < 30; ++iter) {
            float mid = (lo + hi) / 2, sum = 0;
            for (std::size_t c = 0; c < cols; ++c) sum += capped(c, mid);
            if (sum <= avail_text) lo = mid; else hi = mid;
        }
        limit = lo;  // if even the minimums don't fit, the table overflows
    }
    std::vector<float> width(cols);
    for (std::size_t c = 0; c < cols; ++c) width[c] = std::floor(capped(c, limit));
    return columns_.emplace(block, std::move(width)).first->second;
}

void DocumentView::layout_table(const Unit& u, float x, float& y, float avail, Laid& out) {
    const readmd::Table& t = doc_.blocks[u.block].table;
    const std::size_t cols = t.column_count();
    if (cols == 0 || t.rows.empty()) return;
    const std::vector<float>& width = column_widths(static_cast<int>(u.block), avail);
    std::vector<float> col_x(cols + 1);
    col_x[0] = x;
    for (std::size_t c = 0; c < cols; ++c) col_x[c + 1] = col_x[c] + width[c] + 2 * kCellPadX;

    // Zebra stripes count body rows from the top of the table.
    std::size_t headers = 0;
    while (headers < t.rows.size() && t.rows[headers].header) ++headers;

    const readmd::Inline empty;
    const float top = y;
    for (std::size_t r = u.begin; r < u.end; ++r) {
        const float row_top = y;
        float row_h = 0;
        const std::size_t first_item = out.items.size();
        for (std::size_t c = 0; c < cols; ++c) {
            const readmd::Inline& in = c < t.rows[r].cells.size() ? t.rows[r].cells[c] : empty;
            TextItem item;
            if (make_layout(in, body_.Get(), width[c], kBodySize, item)) {
                if (t.rows[r].header)
                    item.layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                               {0, static_cast<UINT32>(item.text.size())});
                switch (t.align[c]) {
                case readmd::Align::Center: item.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); break;
                case readmd::Align::Right: item.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING); break;
                default: break;
                }
                DWRITE_TEXT_METRICS m = {};
                item.layout->GetMetrics(&m);
                item.h = m.height;
            }
            item.x = col_x[c] + kCellPadX;
            item.y = y + kCellPadY;
            item.w = width[c];
            row_h = std::max(row_h, item.h);
            out.items.push_back(std::move(item));
        }
        row_h += 2 * kCellPadY;
        if (t.rows[r].header)
            out.fills.push_back({D2D1::RectF(x, y, col_x[cols], y + row_h), kTableHeadBg, 0});
        else if ((r - headers) % 2 == 1)
            out.fills.push_back({D2D1::RectF(x, y, col_x[cols], y + row_h), kZebra, 0});
        y += row_h;
        for (std::size_t i = first_item; i < out.items.size(); ++i)
            if (out.items[i].layout) add_code_backgrounds(out.items[i], out);
        out.lines.push_back(
            {D2D1::Point2F(x, row_top + 0.5f), D2D1::Point2F(col_x[cols], row_top + 0.5f), kRule, 1.0f});
    }

    // Grid.
    if (u.last)
        out.lines.push_back({D2D1::Point2F(x, y + 0.5f), D2D1::Point2F(col_x[cols], y + 0.5f), kRule, 1.0f});
    for (std::size_t c = 0; c <= cols; ++c)
        out.lines.push_back({D2D1::Point2F(col_x[c] + 0.5f, top), D2D1::Point2F(col_x[c] + 0.5f, y), kRule, 1.0f});
    if (u.last) y += 1;
}

// ---- Heights ----

float DocumentView::block_width(const Block& b) const {
    float x = left_;
    for (int c : b.containers) x += c > 0 ? kQuoteIndent : kListIndent;
    return std::max(80.0f, left_ + content_w_ - x);
}

// The space above a unit: the larger of the two blocks' margins.
float DocumentView::gap_of(int unit) const {
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    if (!u.first) return 0.0f;
    if (u.block == 0) return kTopMargin;
    return std::max(margin_bottom_of(doc_.blocks[u.block - 1]), margin_top_of(doc_.blocks[u.block]));
}

// A guess from the amount of text, replaced when the unit is laid out.
float DocumentView::estimate(int unit) const {
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    const Block& b = doc_.blocks[u.block];
    const float size = font_size_of(b), line = std::ceil(size * 1.33f);
    float h = gap_of(unit);
    switch (b.kind) {
    case BlockKind::Rule: h += 2; break;
    case BlockKind::Table: h += static_cast<float>(u.lines) * (line + 2 * kCellPadY); break;
    default: {
        const bool code = b.kind == BlockKind::Code;
        const float width = block_width(b) - (code ? 2 * kCodePadding : 0);
        const float per_line = std::max(1.0f, std::floor(width / (size * (code ? 0.55f : 0.47f))));
        const float wrapped = std::ceil(static_cast<float>(u.end - u.begin) / per_line);
        h += std::max(static_cast<float>(u.lines), wrapped) * line;
        if (code) h += (u.first ? kCodePadding : 0) + (u.last ? kCodePadding : 0);
        if (b.kind == BlockKind::Heading && b.level <= 2) h += 8;
        break;
    }
    }
    if (static_cast<std::size_t>(unit) + 1 == units_.size()) h += kBottomMargin;
    return h;
}

// Sum of the heights above the unit.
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

void DocumentView::set_height(int unit, float height) {
    const std::size_t i = static_cast<std::size_t>(unit);
    const double delta = static_cast<double>(height) - heights_[i];
    if (delta == 0) return;
    heights_[i] = height;
    for (std::size_t k = i + 1; k <= heights_.size(); k += k & (0 - k)) sums_[k] += delta;
}

void DocumentView::layout(float width) {
    laid_out_width_ = width;
    cache_.clear();
    columns_.clear();
    hint_.Reset();

    content_w_ = std::min(kMaxContentWidth, std::max(160.0f, width - 2 * kSideMargin));
    left_ = std::max(kSideMargin, std::floor((width - content_w_) / 2));

    if (!has_doc_) {
        const wchar_t hint[] = L"Open a Markdown file with File \u2192 Open (Ctrl+O).";
        dwrite_->CreateTextLayout(hint, static_cast<UINT32>(wcslen(hint)), body_.Get(), content_w_, 1000.0f,
                                  hint_.GetAddressOf());
        if (hint_) hint_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }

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

    // Indentation from the enclosing quotes and list items.
    float x = left_, marker_x = -1;
    int list_level = 0;
    bool in_quote = false;
    std::vector<float> quote_x(b.containers.size(), 0.0f);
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
    const float avail = block_width(b);

    float y = gap_of(unit);
    const float block_top = y;

    IDWriteTextFormat* format = format_for(b);
    const float font_size = font_size_of(b);
    const bool whole = u.first && u.last;
    TextItem item;
    item.muted = in_quote;
    bool has_text_item = false;
    std::vector<FoundImage> pictures;

    switch (b.kind) {
    case BlockKind::Heading:
    case BlockKind::Paragraph: {
        if (b.kind == BlockKind::Paragraph && whole && image_paragraph(b.content, pictures)) {
            float cx = x, line_h = 0;
            for (const FoundImage& p : pictures) {
                const Image& img = images_[static_cast<std::size_t>(p.image)];
                float w = static_cast<float>(img.width), h = static_cast<float>(img.height);
                if (w > avail) {
                    h *= avail / w;
                    w = avail;
                }
                if (cx > x && cx + w > x + avail) {
                    y += line_h + kImageGap;
                    cx = x;
                    line_h = 0;
                }
                out.images.push_back({D2D1::RectF(cx, y, cx + w, y + h), p.image, p.link});
                cx += w + kImageGap;
                line_h = std::max(line_h, h);
            }
            y += line_h;
            break;
        }
        if (!make_layout(whole ? b.content : slice(b.content, u.begin, u.end), format, avail, font_size, item)) break;
        DWRITE_TEXT_METRICS m = {};
        item.layout->GetMetrics(&m);
        item.x = x;
        item.y = y;
        item.w = avail;
        item.h = m.height;
        y += m.height;
        if (b.kind == BlockKind::Heading && b.level <= 2 && u.last) {
            y += 8;
            out.lines.push_back({D2D1::Point2F(x, y - 0.5f), D2D1::Point2F(x + avail, y - 0.5f), kRule, 1.0f});
        }
        has_text_item = true;
        break;
    }
    case BlockKind::Code: {
        const float pad = doc_.plain ? 0.0f : kCodePadding;  // a text file has no box
        if (!make_layout(whole ? b.content : slice(b.content, u.begin, u.end), format, avail - 2 * pad,
                         font_size, item))
            break;
        DWRITE_TEXT_METRICS m = {};
        item.layout->GetMetrics(&m);
        item.x = x + pad;
        item.y = y + (u.first ? pad : 0);
        item.w = avail - 2 * pad;
        item.h = m.height;
        item.muted = false;
        const float bottom = item.y + m.height + (u.last ? pad : 0);
        // The backgrounds of neighbouring slices overlap, hiding the corners.
        if (!doc_.plain)
            out.fills.push_back({D2D1::RectF(x, y - (u.first ? 0 : 8), x + avail, bottom + (u.last ? 0 : 8)),
                                 kCodeBg, 6.0f});
        y = bottom;
        has_text_item = true;
        break;
    }
    case BlockKind::Rule:
        out.fills.push_back({D2D1::RectF(x, y, x + avail, y + 2), kRule, 0});
        y += 2;
        break;
    case BlockKind::Table:
        layout_table(u, x, y, avail, out);
        break;
    }

    // List marker in the gutter of the innermost list item.
    if (u.first && b.marker.present && marker_x >= 0) {
        float line_top = has_text_item ? item.y : block_top;
        float center = has_text_item ? item.y + first_line_center(item.layout.Get()) : block_top + 11;
        if (b.marker.task >= 0) {
            float s = 14;
            float cx = marker_x + kListIndent - 8 - s;
            out.checks.push_back({D2D1::RectF(cx, center - s / 2, cx + s, center + s / 2), b.marker.task == 1});
        } else {
            std::wstring text = b.marker.ordered
                                    ? std::to_wstring(b.marker.number) + static_cast<wchar_t>(b.marker.delimiter)
                                    : std::wstring(bullet_for(list_level));
            Marker mk;
            if (SUCCEEDED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format,
                                                    kListIndent - 8, 1000.0f, mk.layout.GetAddressOf()))) {
                mk.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                mk.layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                mk.x = marker_x;
                mk.y = line_top;
                mk.muted = in_quote;
                out.markers.push_back(mk);
            }
        }
    }

    if (has_text_item) {
        add_code_backgrounds(item, out);
        out.items.push_back(std::move(item));
    }

    // Block quote bars: this unit's piece of each, joined to the one above.
    const Block* above = !u.first ? &b : (u.block > 0 ? &doc_.blocks[u.block - 1] : nullptr);
    for (std::size_t p = 0; p < b.containers.size(); ++p) {
        if (b.containers[p] <= 0) continue;
        bool joined = above && p < above->containers.size() && above->containers[p] == b.containers[p];
        out.fills.push_back({D2D1::RectF(quote_x[p], joined ? 0 : block_top, quote_x[p] + kQuoteBar, y), kRule, 0});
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

// Forgets layouts far from what is shown. Their measured heights stay.
void DocumentView::trim_cache(int first, int last) {
    if (cache_.size() <= kCachedUnits) return;
    for (auto it = cache_.begin(); it != cache_.end();) {
        if (it->first < first - 100 || it->first > last + 100) it = cache_.erase(it);
        else ++it;
    }
    for (auto& img : images_) img.bitmap.Reset();
}

double DocumentView::realize(double scroll, double view_height) {
    const int n = static_cast<int>(units_.size());
    if (!has_doc_ || n == 0 || heights_.empty()) return 0;

    bool at_end = scroll > 0 && scroll >= content_height() - view_height - 0.5;
    double result = scroll;
    if (!at_end) {
        // Hold on to a unit that was already on screen, if there is one, so
        // that the text doesn't move when the units above it get measured.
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
    const float h = heights_[static_cast<std::size_t>(u)];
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

void DocumentView::paint(ID2D1RenderTarget* rt, float origin_x, float zoom, double scroll, float view_width,
                         float view_height) {
    if (!brushes_[kText]) return;

    if (!has_doc_) {
        rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom) * D2D1::Matrix3x2F::Translation(origin_x, 0));
        if (hint_) {
            DWRITE_TEXT_METRICS m = {};
            hint_->GetMetrics(&m);
            float content_w = std::min(kMaxContentWidth, std::max(160.0f, view_width - 2 * kSideMargin));
            float left = std::max(kSideMargin, std::floor((view_width - content_w) / 2));
            rt->DrawTextLayout(D2D1::Point2F(left, (view_height - m.height) / 2), hint_.Get(), brushes_[kMuted].Get());
        }
        return;
    }
    if (heights_.empty()) return;

    struct Shown { const Laid* laid; int unit; float shift; };
    std::vector<Shown> shown;
    const int n = static_cast<int>(units_.size());
    for (int u = unit_at(scroll); u < n; ++u) {
        const double top = top_of(u) - scroll;
        if (top > view_height + 4) break;
        // Snapped to whole DIPs so text doesn't shimmer.
        shown.push_back({&ensure(u), u, static_cast<float>(std::round(top * zoom))});
    }
    auto at = [&](const Shown& s) {
        rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom) * D2D1::Matrix3x2F::Translation(origin_x, s.shift));
    };

    // Backgrounds for every unit first, so that one unit's never covers its
    // neighbour's text.
    for (const Shown& s : shown) {
        at(s);
        for (const Fill& f : s.laid->fills) {
            if (f.radius > 0)
                rt->FillRoundedRectangle(D2D1::RoundedRect(f.r, f.radius, f.radius), brushes_[f.color].Get());
            else
                rt->FillRectangle(f.r, brushes_[f.color].Get());
        }
    }

    if (has_selection()) {
        const TextPos s = std::min(anchor_, focus_), e = std::max(anchor_, focus_);
        for (const Shown& sh : shown) {
            if (sh.unit < s.unit || sh.unit > e.unit) continue;
            at(sh);
            for (std::size_t i = 0; i < sh.laid->items.size(); ++i) {
                const TextItem& it = sh.laid->items[i];
                const TextPos begin = {sh.unit, static_cast<int>(i), 0};
                const TextPos end = {sh.unit, static_cast<int>(i), static_cast<UINT32>(it.text.size())};
                if (!it.layout || end < s || e < begin) continue;
                UINT32 a = begin < s ? s.offset : 0;
                UINT32 b = e < end ? e.offset : end.offset;
                if (b <= a) continue;
                UINT32 count = 0;
                it.layout->HitTestTextRange(a, b - a, 0, 0, nullptr, 0, &count);
                if (count == 0) continue;
                std::vector<DWRITE_HIT_TEST_METRICS> m(count);
                if (FAILED(it.layout->HitTestTextRange(a, b - a, 0, 0, m.data(), count, &count))) continue;
                for (UINT32 k = 0; k < count; ++k)
                    rt->FillRectangle(D2D1::RectF(it.x + m[k].left, it.y + m[k].top, it.x + m[k].left + m[k].width,
                                                  it.y + m[k].top + m[k].height),
                                      brushes_[kSelection].Get());
            }
        }
    }

    for (const Shown& s : shown) {
        at(s);
        for (const ImageBox& box : s.laid->images) {
            Image& img = images_[static_cast<std::size_t>(box.image)];
            if (!img.bitmap && img.source)
                rt->CreateBitmapFromWicBitmap(img.source.Get(), nullptr, img.bitmap.GetAddressOf());
            if (img.bitmap) rt->DrawBitmap(img.bitmap.Get(), box.r, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
        for (const TextItem& it : s.laid->items)
            if (it.layout)
                rt->DrawTextLayout(D2D1::Point2F(it.x, it.y), it.layout.Get(),
                                   brushes_[it.muted ? kMuted : kText].Get(),
                                   // 4 is D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT.
                                   color_fonts_ ? static_cast<D2D1_DRAW_TEXT_OPTIONS>(4)
                                                : D2D1_DRAW_TEXT_OPTIONS_NONE);
        for (const Marker& mk : s.laid->markers)
            rt->DrawTextLayout(D2D1::Point2F(mk.x, mk.y), mk.layout.Get(), brushes_[mk.muted ? kMuted : kText].Get());
        for (const Line& l : s.laid->lines) rt->DrawLine(l.a, l.b, brushes_[l.color].Get(), l.width);
        for (const Checkbox& c : s.laid->checks) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(c.r, 3, 3);
            if (c.checked) {
                rt->FillRoundedRectangle(rr, brushes_[kCheckFill].Get());
                float w = c.r.right - c.r.left;
                D2D1_POINT_2F p1 = D2D1::Point2F(c.r.left + w * 0.22f, c.r.top + w * 0.52f);
                D2D1_POINT_2F p2 = D2D1::Point2F(c.r.left + w * 0.42f, c.r.top + w * 0.72f);
                D2D1_POINT_2F p3 = D2D1::Point2F(c.r.left + w * 0.78f, c.r.top + w * 0.30f);
                rt->DrawLine(p1, p2, brushes_[kWhite].Get(), 2.0f);
                rt->DrawLine(p2, p3, brushes_[kWhite].Get(), 2.0f);
            } else {
                D2D1_ROUNDED_RECT inner = D2D1::RoundedRect(
                    D2D1::RectF(c.r.left + 0.5f, c.r.top + 0.5f, c.r.right - 0.5f, c.r.bottom - 0.5f), 3, 3);
                rt->DrawRoundedRectangle(inner, brushes_[kCheckBorder].Get(), 1.0f);
            }
        }
    }
}

// ---- Hit testing ----

TextPos DocumentView::hit_test(float x, double y, bool char_under) const {
    TextPos best;
    const TextItem* best_item = nullptr;
    double best_dy = 1e300, best_top = 0;
    float best_dx = 1e30f;
    if (heights_.empty()) return best;
    const int n = static_cast<int>(units_.size()), mid = unit_at(y);
    for (int u = std::max(0, mid - 4); u < n && u <= mid + 4; ++u) {
        const Laid* l = laid(u);
        if (!l) continue;
        const double top = top_of(u);
        for (std::size_t i = 0; i < l->items.size(); ++i) {
            const TextItem& it = l->items[i];
            if (!it.layout) continue;
            const double local = y - top;
            double dy = local < it.y ? it.y - local : (local > it.y + it.h ? local - (it.y + it.h) : 0.0);
            float dx = x < it.x ? it.x - x : (x > it.x + it.w ? x - (it.x + it.w) : 0.0f);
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
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m = {};
    if (SUCCEEDED(best_item->layout->HitTestPoint(x - best_item->x, static_cast<float>(y - best_top) - best_item->y,
                                                  &trailing, &inside, &m)))
        best.offset = std::min(static_cast<UINT32>(best_item->text.size()),
                               m.textPosition + ((trailing && !char_under) ? m.length : 0));
    return best;
}

bool DocumentView::link_at(float x, double y, std::string* href) const {
    if (heights_.empty()) return false;
    const int u = unit_at(y);
    const Laid* l = laid(u);
    if (!l) return false;
    const float local = static_cast<float>(y - top_of(u));
    for (const ImageBox& box : l->images) {
        if (box.link >= 0 && x >= box.r.left && x <= box.r.right && local >= box.r.top && local <= box.r.bottom) {
            if (href) *href = doc_.links[static_cast<std::size_t>(box.link)];
            return true;
        }
    }
    for (const TextItem& it : l->items) {
        if (!it.layout || it.links.empty() || local < it.y || local > it.y + it.h || x < it.x || x > it.x + it.w)
            continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS m = {};
        if (FAILED(it.layout->HitTestPoint(x - it.x, local - it.y, &trailing, &inside, &m)) || !inside) return false;
        for (const Range& r : it.links) {
            if (m.textPosition >= r.start && m.textPosition < r.start + r.length) {
                if (href) *href = doc_.links[static_cast<std::size_t>(r.link)];
                return true;
            }
        }
        return false;
    }
    return false;
}

bool DocumentView::over_text(float x, double y) const {
    if (heights_.empty()) return false;
    const int u = unit_at(y);
    const Laid* l = laid(u);
    if (!l) return false;
    const float local = static_cast<float>(y - top_of(u));
    for (const TextItem& it : l->items) {
        if (!it.layout || local < it.y || local > it.y + it.h || x < it.x || x > it.x + it.w) continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS m = {};
        return SUCCEEDED(it.layout->HitTestPoint(x - it.x, local - it.y, &trailing, &inside, &m)) && inside;
    }
    return false;
}

// ---- Text, without laying anything out ----

// The same items, in the same order, as build() makes for the unit.
void DocumentView::item_texts(int unit, std::vector<ItemText>& out) {
    out.clear();
    const Unit& u = units_[static_cast<std::size_t>(unit)];
    const Block& b = doc_.blocks[u.block];
    switch (b.kind) {
    case BlockKind::Rule:
        break;
    case BlockKind::Table: {
        const std::size_t cols = b.table.column_count();
        for (std::size_t r = u.begin; r < u.end; ++r)
            for (std::size_t c = 0; c < cols; ++c)
                out.push_back({c < b.table.rows[r].cells.size() ? widen(b.table.rows[r].cells[c].text)
                                                                 : std::wstring(),
                               static_cast<int>(r)});
        break;
    }
    default: {
        std::vector<FoundImage> pictures;
        if (b.kind == BlockKind::Paragraph && u.first && u.last && image_paragraph(b.content, pictures)) break;
        out.push_back({widen(b.content.text.substr(u.begin, u.end - u.begin)), -1});
        break;
    }
    }
}

void DocumentView::select_all() {
    if (units_.empty()) return;
    anchor_ = {0, 0, 0};
    focus_ = {static_cast<int>(units_.size()) - 1, INT_MAX, 0};
}

std::wstring DocumentView::selected_text() {
    std::wstring out;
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
            const std::wstring& t = texts[i].text;
            const TextPos begin = {u, static_cast<int>(i), 0};
            const TextPos end = {u, static_cast<int>(i), static_cast<UINT32>(t.size())};
            if (end < s || e < begin) continue;
            if (have) {
                if (prev_block != unit.block) {
                    const Block& pb = doc_.blocks[prev_block];
                    const Block& cb = doc_.blocks[unit.block];
                    out += (pb.tight && cb.tight) ? L"\r\n" : L"\r\n\r\n";
                } else if (texts[i].row >= 0) {
                    out += texts[i].row == prev_row ? L"\t" : L"\r\n";
                } else if (unit.newline_before) {
                    out += L"\r\n";
                }
            }
            have = true;
            prev_block = unit.block;
            prev_row = texts[i].row;
            UINT32 a = begin < s ? s.offset : 0;
            UINT32 b = e < end ? e.offset : end.offset;
            for (UINT32 k = a; k < b && k < t.size(); ++k) {
                if (t[k] == L'\n')
                    out += L"\r\n";
                else
                    out += t[k];
            }
        }
    }
    return out;
}

namespace {

std::wstring lowered(const std::wstring& s) {
    std::wstring out = s;
    if (!out.empty()) CharLowerBuffW(&out[0], static_cast<DWORD>(out.size()));
    return out;
}

bool is_word_char(wchar_t c) { return IsCharAlphaNumericW(c) || c == L'_'; }

bool whole_word_at(const std::wstring& text, std::size_t pos, std::size_t len) {
    if (pos > 0 && is_word_char(text[pos - 1])) return false;
    if (pos + len < text.size() && is_word_char(text[pos + len])) return false;
    return true;
}

}  // namespace

void DocumentView::select_word(TextPos p) {
    if (!p.valid()) return;
    const Laid* l = laid(p.unit);
    if (!l || p.item >= static_cast<int>(l->items.size())) return;
    const std::wstring& t = l->items[static_cast<std::size_t>(p.item)].text;
    if (t.empty()) return;
    std::size_t i = std::min<std::size_t>(p.offset, t.size() - 1);
    // Select a run of the same kind: word characters, spaces, or a single
    // punctuation mark.
    auto kind = [](wchar_t c) { return is_word_char(c) ? 0 : (c == L' ' || c == L'\t' || c == 0xA0) ? 1 : 2; };
    int k = kind(t[i]);
    std::size_t a = i, b = i + 1;
    if (k != 2) {
        while (a > 0 && kind(t[a - 1]) == k) --a;
        while (b < t.size() && kind(t[b]) == k) ++b;
    }
    anchor_ = {p.unit, p.item, static_cast<UINT32>(a)};
    focus_ = {p.unit, p.item, static_cast<UINT32>(b)};
}

void DocumentView::select_paragraph(TextPos p) {
    if (!p.valid()) return;
    const Laid* l = laid(p.unit);
    if (!l || p.item >= static_cast<int>(l->items.size())) return;
    anchor_ = {p.unit, p.item, 0};
    focus_ = {p.unit, p.item, static_cast<UINT32>(l->items[static_cast<std::size_t>(p.item)].text.size())};
}

bool DocumentView::find(const std::wstring& needle_in, bool forward, bool match_case, bool whole_word,
                        int start_unit) {
    const int n = static_cast<int>(units_.size());
    if (needle_in.empty() || n == 0) return false;
    const std::wstring needle = match_case ? needle_in : lowered(needle_in);
    const std::size_t len = needle.size();

    TextPos start;
    if (has_selection())
        start = forward ? std::max(anchor_, focus_) : std::min(anchor_, focus_);
    else
        start = {std::min(std::max(start_unit, 0), n - 1), forward ? 0 : INT_MAX, forward ? 0u : 0xFFFFFFFFu};

    std::vector<ItemText> texts;
    for (int step = 0; step <= n; ++step) {
        const int u = forward ? (start.unit + step) % n : ((start.unit - step) % n + n) % n;
        item_texts(u, texts);
        const int count = static_cast<int>(texts.size());
        for (int k = 0; k < count; ++k) {
            const int i = forward ? k : count - 1 - k;
            if (step == 0 && (forward ? i < start.item : i > start.item)) continue;
            const bool partial = step == 0 && i == start.item;
            const std::wstring& raw = texts[static_cast<std::size_t>(i)].text;
            if (raw.size() < len) continue;
            const std::wstring text = match_case ? raw : lowered(raw);
            std::size_t found = std::wstring::npos;
            if (forward) {
                std::size_t from = partial ? start.offset : 0;
                for (std::size_t p = text.find(needle, from); p != std::wstring::npos; p = text.find(needle, p + 1))
                    if (!whole_word || whole_word_at(text, p, len)) { found = p; break; }
            } else {
                std::size_t limit = text.size() - len;  // last possible start
                if (partial) {
                    if (start.offset == 0) continue;
                    limit = std::min<std::size_t>(limit, start.offset - 1);
                }
                for (std::size_t p = text.rfind(needle, limit); p != std::wstring::npos;
                     p = (p == 0 ? std::wstring::npos : text.rfind(needle, p - 1)))
                    if (!whole_word || whole_word_at(text, p, len)) { found = p; break; }
            }
            if (found != std::wstring::npos) {
                anchor_ = {u, i, static_cast<UINT32>(found)};
                focus_ = {u, i, static_cast<UINT32>(found + len)};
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
    if (!it.layout) return false;
    FLOAT px = 0, py = 0;
    DWRITE_HIT_TEST_METRICS m = {};
    if (FAILED(it.layout->HitTestTextPosition(p.offset, FALSE, &px, &py, &m))) return false;
    *top = top_of(p.unit) + it.y + m.top;
    *bottom = *top + m.height;
    return true;
}

// ---- Headings ----

std::wstring DocumentView::heading_text(int index) const {
    const int block = headings_[static_cast<std::size_t>(index)].block;
    std::wstring text = widen(doc_.blocks[static_cast<std::size_t>(block)].content.text.substr(0, 1000));
    for (wchar_t& c : text)
        if (c == L'\n' || c == L'\t') c = L' ';
    return text;
}

double DocumentView::heading_top(int index) const {
    const int u = headings_[static_cast<std::size_t>(index)].unit;
    return top_of(u) + (heights_.empty() ? 0.0f : gap_of(u));
}

double DocumentView::measure_heading(int index) {
    if (!heights_.empty()) ensure(headings_[static_cast<std::size_t>(index)].unit);
    return heading_top(index);
}

double DocumentView::heading_y(const std::string& slug) {
    std::string want = slug;
    for (char& c : want) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    for (std::size_t i = 0; i < headings_.size(); ++i) {
        const Block& b = doc_.blocks[static_cast<std::size_t>(headings_[i].block)];
        if (readmd::heading_slug(b.content.text) == want) return measure_heading(static_cast<int>(i));
    }
    return -1.0;
}

// ---- Table of contents ----

namespace {
constexpr float kTocPadX = 12.0f;
constexpr float kTocListTop = 44.0f;  // below the "Contents" title
constexpr float kTocRow = 26.0f;
constexpr float kTocIndent = 14.0f;
constexpr float kTocFontSize = 13.0f;
constexpr int kTocMaxLevel = 4;
}  // namespace

bool TocView::init(IDWriteFactory* dwrite) {
    dwrite_ = dwrite;
    if (FAILED(dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                        DWRITE_FONT_STRETCH_NORMAL, kTocFontSize, L"", format_.GetAddressOf())) ||
        FAILED(dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                        DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"", title_format_.GetAddressOf())))
        return false;
    format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (SUCCEEDED(dwrite->CreateEllipsisTrimmingSign(format_.Get(), ellipsis_.GetAddressOf()))) {
        DWRITE_TRIMMING trim = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        format_->SetTrimming(&trim, ellipsis_.Get());
    }
    title_format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    const wchar_t title[] = L"CONTENTS";
    dwrite->CreateTextLayout(title, static_cast<UINT32>(wcslen(title)), title_format_.Get(), 200.0f, 30.0f,
                             title_.GetAddressOf());
    const wchar_t none[] = L"No headings";
    dwrite->CreateTextLayout(none, static_cast<UINT32>(wcslen(none)), format_.Get(), 200.0f, kTocRow,
                             empty_.GetAddressOf());
    return true;
}

void TocView::update(const DocumentView& view, float width) {
    if (generation_ == view.generation() && width_ == width) return;
    if (generation_ != view.generation()) {
        scroll_ = 0;
        hover_ = current_ = -1;
    }
    generation_ = view.generation();
    width_ = width;
    entries_.clear();
    layouts_.clear();
    const auto& hs = view.headings();
    min_level_ = 6;
    for (std::size_t i = 0; i < hs.size(); ++i) {
        if (hs[i].level > kTocMaxLevel) continue;
        min_level_ = std::min(min_level_, hs[i].level);
        entries_.push_back(static_cast<int>(i));
    }
    if (hover_ >= static_cast<int>(entries_.size())) hover_ = -1;
    if (current_ >= static_cast<int>(entries_.size())) current_ = -1;
}

float TocView::content_height() const {
    return kTocListTop + static_cast<float>(entries_.size()) * kTocRow + 12.0f;
}

void TocView::scroll_to(float y, float view_height) {
    scroll_ = std::min(std::max(0.0f, y), std::max(0.0f, content_height() - view_height));
}

int TocView::entry_at(float y) const {
    if (y < kTocListTop) return -1;
    int i = static_cast<int>(std::floor((y - kTocListTop + scroll_) / kTocRow));
    return (i >= 0 && i < static_cast<int>(entries_.size())) ? i : -1;
}

bool TocView::set_hover(int entry) {
    if (entry == hover_) return false;
    hover_ = entry;
    return true;
}

bool TocView::set_current(const DocumentView& view, double doc_scroll, bool at_bottom) {
    // The last entry whose heading is above the top of the view.
    auto after = std::upper_bound(entries_.begin(), entries_.end(), doc_scroll + 16.0,
                                  [&](double y, int heading) { return y < view.heading_top(heading); });
    int cur = static_cast<int>(after - entries_.begin()) - 1;
    // A last heading near the end cannot be scrolled to the top; at the
    // bottom of the document it is the one being read.
    if (at_bottom && !entries_.empty()) cur = static_cast<int>(entries_.size()) - 1;
    if (cur == current_) return false;
    current_ = cur;
    return true;
}

void TocView::reveal_current(float view_height) {
    if (current_ < 0) return;
    float top = kTocListTop + static_cast<float>(current_) * kTocRow;
    if (top - scroll_ < kTocListTop) scroll_to(top - kTocListTop, view_height);
    else if (top + kTocRow - scroll_ > view_height) scroll_to(top + kTocRow - view_height, view_height);
}

void TocView::paint(ID2D1RenderTarget* rt, const DocumentView& view, float width, float height) {
    if (!view.brush(kText)) return;
    rt->FillRectangle(D2D1::RectF(0, 0, width, height), view.brush(kSidebar));
    rt->DrawLine(D2D1::Point2F(width - 0.5f, 0), D2D1::Point2F(width - 0.5f, height), view.brush(kRule), 1.0f);
    if (title_) rt->DrawTextLayout(D2D1::Point2F(kTocPadX + 4, 16), title_.Get(), view.brush(kMuted));
    if (entries_.empty()) {
        if (empty_ && view.has_document())
            rt->DrawTextLayout(D2D1::Point2F(kTocPadX + 4, kTocListTop), empty_.Get(), view.brush(kMuted));
        return;
    }
    rt->PushAxisAlignedClip(D2D1::RectF(0, kTocListTop - 4, width - 1, height), D2D1_ANTIALIAS_MODE_ALIASED);
    const auto& hs = view.headings();
    for (std::size_t i = static_cast<std::size_t>(std::max(0.0f, scroll_ / kTocRow)); i < entries_.size(); ++i) {
        float y = kTocListTop + static_cast<float>(i) * kTocRow - scroll_;
        if (y + kTocRow < kTocListTop - 4) continue;
        if (y > height) break;
        const int heading = entries_[i];
        const int level = hs[static_cast<std::size_t>(heading)].level;
        const float indent = kTocPadX + static_cast<float>(level - min_level_) * kTocIndent;
        ComPtr<IDWriteTextLayout>& layout = layouts_[heading];
        if (!layout) {
            std::wstring t = view.heading_text(heading);
            if (t.empty()) t = L"(untitled)";
            if (SUCCEEDED(dwrite_->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), format_.Get(),
                                                    std::max(20.0f, width - indent - kTocPadX), kTocRow,
                                                    layout.GetAddressOf())) &&
                level == min_level_)
                layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, static_cast<UINT32>(t.size())});
        }
        int idx = static_cast<int>(i);
        if (idx == hover_ || idx == current_) {
            D2D1_RECT_F r = D2D1::RectF(6, y + 1, width - 7, y + kTocRow - 1);
            rt->FillRoundedRectangle(D2D1::RoundedRect(r, 4, 4), view.brush(idx == current_ ? kInlineCodeBg : kZebra));
            if (idx == current_)
                rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(6, y + 5, 9, y + kTocRow - 5), 1.5f, 1.5f),
                                         view.brush(kLink));
        }
        Color c = idx == current_ ? kLink : (level > 2 ? kMuted : kText);
        if (layout) rt->DrawTextLayout(D2D1::Point2F(indent + 4, y), layout.Get(), view.brush(c));
    }
    rt->PopAxisAlignedClip();

    // A thin scroll indicator when the list is longer than the pane.
    float total = content_height();
    if (total > height) {
        float track = height - kTocListTop;
        float thumb = std::max(24.0f, track * height / total);
        float pos = kTocListTop + (track - thumb) * (scroll_ / (total - height));
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(width - 6, pos, width - 3, pos + thumb), 1.5f, 1.5f),
                                 view.brush(kRule));
    }
}

}  // namespace readmd_win
