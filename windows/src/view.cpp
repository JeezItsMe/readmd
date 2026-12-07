// ReadMD for Windows: lays out and draws a readmd::Document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "view.h"

#include <algorithm>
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
};
static_assert(sizeof(kLightColors) / sizeof(kLightColors[0]) == kColorCount, "light colors");
static_assert(sizeof(kDarkColors) / sizeof(kDarkColors[0]) == kColorCount, "dark colors");

bool is_space(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }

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
    body_ = make_format(L"Segoe UI", kBodySize, DWRITE_FONT_WEIGHT_NORMAL);
    code_ = make_format(L"Consolas", kCodeSize, DWRITE_FONT_WEIGHT_NORMAL);
    for (int i = 0; i < 6; ++i)
        headings_[i] = make_format(L"Segoe UI", kHeadingSizes[i],
                                   i < 2 ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_BOLD);
    // WIC 1 is the version available on Windows 7.
    CoCreateInstance(CLSID_WICImagingFactory1, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic_.GetAddressOf()));
    if (!body_ || !code_) return false;
    for (auto& h : headings_)
        if (!h) return false;
    return true;
}

void DocumentView::set_document(readmd::Document&& doc, const std::wstring& base_dir) {
    doc_ = std::move(doc);
    has_doc_ = true;
    base_dir_ = base_dir;
    images_.clear();
    headings_y_.clear();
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
    invalidate_layout();  // link colors are brushes stored in the layouts
}

void DocumentView::set_dark(bool dark) {
    if (dark == dark_) return;
    dark_ = dark;
    set_render_target(rt_);
}

IDWriteTextFormat* DocumentView::format_for(const Block& b) const {
    if (b.kind == BlockKind::Heading) return headings_[std::min(std::max(b.level, 1), 6) - 1].Get();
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
        if (s.flags & readmd::kSuperscript) {
            layout->SetFontSize(font_size * 0.72f, r);
            if (brushes_[kLink]) layout->SetDrawingEffect(brushes_[kLink].Get(), r);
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

void DocumentView::add_code_backgrounds(const TextItem& item) {
    for (const Range& c : item.codes) {
        UINT32 count = 0;
        item.layout->HitTestTextRange(c.start, c.length, 0, 0, nullptr, 0, &count);
        if (count == 0) continue;
        std::vector<DWRITE_HIT_TEST_METRICS> m(count);
        if (FAILED(item.layout->HitTestTextRange(c.start, c.length, 0, 0, m.data(), count, &count))) continue;
        for (UINT32 i = 0; i < count; ++i) {
            D2D1_RECT_F r = D2D1::RectF(item.x + m[i].left - 3, item.y + m[i].top + 1,
                                        item.x + m[i].left + m[i].width + 3, item.y + m[i].top + m[i].height - 1);
            fills_.push_back({r, kInlineCodeBg, 3.0f});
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

    for (std::size_t i = 0; i < images_.size(); ++i)
        if (_wcsicmp(images_[i].path.c_str(), path.c_str()) == 0) return images_[i].failed ? -1 : static_cast<int>(i);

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
    return ok ? static_cast<int>(images_.size()) - 1 : -1;
}

// A paragraph made only of images (and spaces) is drawn as images, flowing
// left to right. Returns false to fall back to text (alt text).
bool DocumentView::layout_images(const readmd::Inline& in, float x, float& y, float avail) {
    if (in.spans.empty() || in.text.size() > 4000) return false;
    for (std::size_t i = 0; i < in.text.size(); ++i) {
        if (is_space(in.text[i])) continue;
        bool covered = false;
        for (const readmd::Span& s : in.spans)
            if ((s.flags & readmd::kImage) && s.start <= i && i < s.end) { covered = true; break; }
        if (!covered) return false;
    }
    struct Pending { int image; int link; };
    std::vector<Pending> list;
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
    if (list.empty()) return false;

    float cx = x, line_h = 0;
    for (const Pending& p : list) {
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
        image_boxes_.push_back({D2D1::RectF(cx, y, cx + w, y + h), p.image, p.link});
        cx += w + kImageGap;
        line_h = std::max(line_h, h);
    }
    y += line_h;
    return true;
}

void DocumentView::layout_table(const Block& b, int block_index, float x, float& y, float avail) {
    const readmd::Table& t = b.table;
    const std::size_t cols = t.column_count();
    if (cols == 0 || t.rows.empty()) return;

    // Lay out every cell unwrapped first to measure natural and minimum widths.
    std::vector<std::vector<TextItem>> cells(t.rows.size());
    std::vector<float> natural(cols, 0.0f), minimum(cols, 0.0f);
    readmd::Inline empty;
    for (std::size_t r = 0; r < t.rows.size(); ++r) {
        cells[r].resize(cols);
        for (std::size_t c = 0; c < cols; ++c) {
            const readmd::Inline& in = c < t.rows[r].cells.size() ? t.rows[r].cells[c] : empty;
            TextItem& item = cells[r][c];
            item.block = block_index;
            item.row = static_cast<int>(r);
            item.col = static_cast<int>(c);
            if (!make_layout(in, body_.Get(), 100000.0f, kBodySize, item)) continue;
            if (t.rows[r].header)
                item.layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                           {0, static_cast<UINT32>(item.text.size())});
            DWRITE_TEXT_METRICS m = {};
            item.layout->GetMetrics(&m);
            FLOAT mn = 0;
            item.layout->DetermineMinWidth(&mn);
            natural[c] = std::max(natural[c], m.widthIncludingTrailingWhitespace);
            minimum[c] = std::max(minimum[c], mn);
        }
    }

    // Column widths: natural if they fit. Otherwise cap the widest columns
    // at a common limit (never below their longest word), so short columns
    // keep their natural width and only long text wraps.
    float avail_text = avail - static_cast<float>(cols) * 2 * kCellPadX - 1;
    float sum_nat = 0, sum_min = 0;
    for (std::size_t c = 0; c < cols; ++c) {
        natural[c] = std::ceil(natural[c]) + 1;
        minimum[c] = std::ceil(minimum[c]) + 1;
        sum_nat += natural[c];
        sum_min += minimum[c];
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
    (void)sum_min;
    std::vector<float> width(cols);
    for (std::size_t c = 0; c < cols; ++c) width[c] = std::floor(capped(c, limit));
    std::vector<float> col_x(cols + 1);
    col_x[0] = x;
    for (std::size_t c = 0; c < cols; ++c) col_x[c + 1] = col_x[c] + width[c] + 2 * kCellPadX;

    float top = y;
    std::vector<float> row_y(t.rows.size() + 1);
    int body_row = 0;
    for (std::size_t r = 0; r < t.rows.size(); ++r) {
        row_y[r] = y;
        float row_h = 0;
        for (std::size_t c = 0; c < cols; ++c) {
            TextItem& item = cells[r][c];
            if (!item.layout) continue;
            item.layout->SetMaxWidth(width[c]);
            switch (t.align[c]) {
            case readmd::Align::Center: item.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); break;
            case readmd::Align::Right: item.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING); break;
            default: break;
            }
            DWRITE_TEXT_METRICS m = {};
            item.layout->GetMetrics(&m);
            item.x = col_x[c] + kCellPadX;
            item.y = y + kCellPadY;
            item.w = width[c];
            item.h = m.height;
            row_h = std::max(row_h, m.height);
        }
        row_h += 2 * kCellPadY;
        if (t.rows[r].header)
            fills_.push_back({D2D1::RectF(x, y, col_x[cols], y + row_h), kTableHeadBg, 0});
        else if (body_row++ % 2 == 1)
            fills_.push_back({D2D1::RectF(x, y, col_x[cols], y + row_h), kZebra, 0});
        y += row_h;
    }
    row_y[t.rows.size()] = y;

    for (std::size_t r = 0; r < t.rows.size(); ++r)
        for (std::size_t c = 0; c < cols; ++c) {
            TextItem& item = cells[r][c];
            if (!item.layout) continue;
            add_code_backgrounds(item);
            items_.push_back(std::move(item));
        }

    // Grid.
    for (std::size_t r = 0; r <= t.rows.size(); ++r)
        lines_.push_back({D2D1::Point2F(x, row_y[r] + 0.5f), D2D1::Point2F(col_x[cols], row_y[r] + 0.5f), kRule, 1.0f});
    for (std::size_t c = 0; c <= cols; ++c)
        lines_.push_back({D2D1::Point2F(col_x[c] + 0.5f, top), D2D1::Point2F(col_x[c] + 0.5f, y), kRule, 1.0f});
    y += 1;
}

void DocumentView::layout(float width) {
    laid_out_width_ = width;
    items_.clear();
    fills_.clear();
    lines_.clear();
    markers_.clear();
    checks_.clear();
    image_boxes_.clear();
    headings_y_.clear();
    hint_.Reset();

    float content_w = std::min(kMaxContentWidth, std::max(160.0f, width - 2 * kSideMargin));
    float left = std::max(kSideMargin, std::floor((width - content_w) / 2));

    if (!has_doc_) {
        const wchar_t hint[] = L"Open a Markdown file with File \u2192 Open (Ctrl+O).";
        dwrite_->CreateTextLayout(hint, static_cast<UINT32>(wcslen(hint)), body_.Get(), content_w, 1000.0f,
                                  hint_.GetAddressOf());
        if (hint_) hint_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        content_height_ = 0;
        return;
    }

    struct Bar { std::size_t pos; int id; float x, top, bottom; };
    std::vector<Bar> open_bars;
    auto close_bar = [&](const Bar& bar) {
        fills_.push_back({D2D1::RectF(bar.x, bar.top, bar.x + kQuoteBar, bar.bottom), kRule, 0});
    };

    float y = kTopMargin;
    float prev_bottom = 0;
    bool first = true;
    for (std::size_t bi = 0; bi < doc_.blocks.size(); ++bi) {
        const Block& b = doc_.blocks[bi];

        // Indentation from the enclosing quotes and list items.
        float x = left, marker_x = -1;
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
        float avail = std::max(80.0f, left + content_w - x);

        float margin_top = 0, margin_bottom = 12;
        switch (b.kind) {
        case BlockKind::Heading:
            margin_top = b.level <= 2 ? 24.0f : 20.0f;
            margin_bottom = b.level <= 2 ? 16.0f : 8.0f;
            break;
        case BlockKind::Paragraph: margin_bottom = b.tight ? 4.0f : 12.0f; break;
        case BlockKind::Code: margin_bottom = 16; break;
        case BlockKind::Rule: margin_top = 12; margin_bottom = 20; break;
        case BlockKind::Table: margin_bottom = 16; break;
        }
        if (!first) y += std::max(prev_bottom, margin_top);
        float block_top = y;

        IDWriteTextFormat* format = format_for(b);
        float font_size = b.kind == BlockKind::Heading ? kHeadingSizes[std::min(std::max(b.level, 1), 6) - 1]
                          : b.kind == BlockKind::Code  ? kCodeSize
                                                       : kBodySize;
        TextItem item;
        item.block = static_cast<int>(bi);
        item.muted = in_quote;
        bool has_text_item = false;

        switch (b.kind) {
        case BlockKind::Heading:
        case BlockKind::Paragraph: {
            if (b.kind == BlockKind::Paragraph && layout_images(b.content, x, y, avail)) break;
            if (!make_layout(b.content, format, avail, font_size, item)) break;
            DWRITE_TEXT_METRICS m = {};
            item.layout->GetMetrics(&m);
            item.x = x;
            item.y = y;
            item.w = avail;
            item.h = m.height;
            y += m.height;
            if (b.kind == BlockKind::Heading) {
                if (b.level <= 2) {
                    y += 8;
                    lines_.push_back({D2D1::Point2F(x, y - 0.5f), D2D1::Point2F(x + avail, y - 0.5f), kRule, 1.0f});
                }
                HeadingInfo h;
                h.y = block_top;
                h.slug = readmd::heading_slug(b.content.text);
                h.level = std::min(std::max(b.level, 1), 6);
                h.text = item.text;
                for (wchar_t& c : h.text)
                    if (c == L'\n' || c == L'\t') c = L' ';
                headings_y_.push_back(std::move(h));
            }
            has_text_item = true;
            break;
        }
        case BlockKind::Code: {
            if (!make_layout(b.content, format, avail - 2 * kCodePadding, font_size, item)) break;
            DWRITE_TEXT_METRICS m = {};
            item.layout->GetMetrics(&m);
            fills_.push_back({D2D1::RectF(x, y, x + avail, y + m.height + 2 * kCodePadding), kCodeBg, 6.0f});
            item.x = x + kCodePadding;
            item.y = y + kCodePadding;
            item.w = avail - 2 * kCodePadding;
            item.h = m.height;
            item.muted = false;
            y += m.height + 2 * kCodePadding;
            has_text_item = true;
            break;
        }
        case BlockKind::Rule:
            fills_.push_back({D2D1::RectF(x, y, x + avail, y + 2), kRule, 0});
            y += 2;
            break;
        case BlockKind::Table:
            layout_table(b, static_cast<int>(bi), x, y, avail);
            break;
        }

        // List marker in the gutter of the innermost list item.
        if (b.marker.present && marker_x >= 0) {
            float line_top = has_text_item ? item.y : block_top;
            float center = has_text_item ? item.y + first_line_center(item.layout.Get()) : block_top + 11;
            if (b.marker.task >= 0) {
                float s = 14;
                float cx = marker_x + kListIndent - 8 - s;
                checks_.push_back({D2D1::RectF(cx, center - s / 2, cx + s, center + s / 2), b.marker.task == 1});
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
                    markers_.push_back(mk);
                }
            }
        }

        if (has_text_item) {
            add_code_backgrounds(item);
            items_.push_back(std::move(item));
        }
        float block_bottom = y;

        // Block quote bars: one continuous bar per quote.
        for (std::size_t k = 0; k < open_bars.size();) {
            const Bar& bar = open_bars[k];
            bool continues = bar.pos < b.containers.size() && b.containers[bar.pos] == bar.id;
            if (!continues) {
                close_bar(bar);
                open_bars.erase(open_bars.begin() + static_cast<std::ptrdiff_t>(k));
            } else {
                ++k;
            }
        }
        for (std::size_t p = 0; p < b.containers.size(); ++p) {
            if (b.containers[p] <= 0) continue;
            bool found = false;
            for (Bar& bar : open_bars)
                if (bar.pos == p && bar.id == b.containers[p]) {
                    bar.bottom = block_bottom;
                    found = true;
                }
            if (!found) open_bars.push_back({p, b.containers[p], quote_x[p], block_top, block_bottom});
        }

        prev_bottom = margin_bottom;
        first = false;
    }
    for (const Bar& bar : open_bars) close_bar(bar);
    content_height_ = y + kBottomMargin;
}

void DocumentView::paint(ID2D1RenderTarget* rt, float origin_x, float zoom, float scroll, float view_width,
                         float view_height) {
    if (!brushes_[kText]) return;
    // Snap the scroll offset to whole DIPs so text doesn't shimmer.
    float dy = -std::round(scroll * zoom);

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

    rt->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom) * D2D1::Matrix3x2F::Translation(origin_x, dy));
    const float top = scroll - 4, bottom = scroll + view_height + 4;
    auto visible = [&](float y0, float y1) { return y1 >= top && y0 <= bottom; };

    for (const Fill& f : fills_) {
        if (!visible(f.r.top, f.r.bottom)) continue;
        if (f.radius > 0)
            rt->FillRoundedRectangle(D2D1::RoundedRect(f.r, f.radius, f.radius), brushes_[f.color].Get());
        else
            rt->FillRectangle(f.r, brushes_[f.color].Get());
    }

    if (has_selection()) {
        TextPos s = std::min(anchor_, focus_), e = std::max(anchor_, focus_);
        for (int i = s.item; i <= e.item && i < static_cast<int>(items_.size()); ++i) {
            const TextItem& it = items_[static_cast<std::size_t>(i)];
            if (!visible(it.y, it.y + it.h)) continue;
            UINT32 a = i == s.item ? s.offset : 0;
            UINT32 b = i == e.item ? e.offset : static_cast<UINT32>(it.text.size());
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

    for (const ImageBox& box : image_boxes_) {
        if (!visible(box.r.top, box.r.bottom)) continue;
        Image& img = images_[static_cast<std::size_t>(box.image)];
        if (!img.bitmap && img.source)
            rt->CreateBitmapFromWicBitmap(img.source.Get(), nullptr, img.bitmap.GetAddressOf());
        if (img.bitmap) rt->DrawBitmap(img.bitmap.Get(), box.r, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    for (const TextItem& it : items_) {
        if (!visible(it.y, it.y + it.h)) continue;
        rt->DrawTextLayout(D2D1::Point2F(it.x, it.y), it.layout.Get(),
                           brushes_[it.muted ? kMuted : kText].Get());
    }
    for (const Marker& mk : markers_) {
        if (!visible(mk.y, mk.y + 40)) continue;
        rt->DrawTextLayout(D2D1::Point2F(mk.x, mk.y), mk.layout.Get(), brushes_[mk.muted ? kMuted : kText].Get());
    }
    for (const Line& l : lines_) {
        if (!visible(std::min(l.a.y, l.b.y), std::max(l.a.y, l.b.y))) continue;
        rt->DrawLine(l.a, l.b, brushes_[l.color].Get(), l.width);
    }
    for (const Checkbox& c : checks_) {
        if (!visible(c.r.top, c.r.bottom)) continue;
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

TextPos DocumentView::hit_test(float x, float y, bool char_under) const {
    TextPos best;
    float best_dy = 1e30f, best_dx = 1e30f;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const TextItem& it = items_[i];
        float dy = y < it.y ? it.y - y : (y > it.y + it.h ? y - (it.y + it.h) : 0.0f);
        float dx = x < it.x ? it.x - x : (x > it.x + it.w ? x - (it.x + it.w) : 0.0f);
        if (dy < best_dy || (dy == best_dy && dx < best_dx)) {
            best_dy = dy;
            best_dx = dx;
            best.item = static_cast<int>(i);
        }
        if (it.y > y + 2000) break;  // items are in reading order, roughly top to bottom
    }
    if (!best.valid()) return best;
    const TextItem& it = items_[static_cast<std::size_t>(best.item)];
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m = {};
    if (SUCCEEDED(it.layout->HitTestPoint(x - it.x, y - it.y, &trailing, &inside, &m)))
        best.offset = std::min(static_cast<UINT32>(it.text.size()),
                               m.textPosition + ((trailing && !char_under) ? m.length : 0));
    return best;
}

bool DocumentView::link_at(float x, float y, std::string* href) const {
    for (const ImageBox& box : image_boxes_) {
        if (box.link >= 0 && x >= box.r.left && x <= box.r.right && y >= box.r.top && y <= box.r.bottom) {
            if (href) *href = doc_.links[static_cast<std::size_t>(box.link)];
            return true;
        }
    }
    for (const TextItem& it : items_) {
        if (it.links.empty() || y < it.y || y > it.y + it.h || x < it.x || x > it.x + it.w) continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS m = {};
        if (FAILED(it.layout->HitTestPoint(x - it.x, y - it.y, &trailing, &inside, &m)) || !inside) return false;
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

bool DocumentView::over_text(float x, float y) const {
    for (const TextItem& it : items_) {
        if (y < it.y || y > it.y + it.h || x < it.x || x > it.x + it.w) continue;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS m = {};
        return SUCCEEDED(it.layout->HitTestPoint(x - it.x, y - it.y, &trailing, &inside, &m)) && inside;
    }
    return false;
}

void DocumentView::select_all() {
    if (items_.empty()) return;
    anchor_ = {0, 0};
    focus_ = {static_cast<int>(items_.size()) - 1, static_cast<UINT32>(items_.back().text.size())};
}

std::wstring DocumentView::selected_text() const {
    std::wstring out;
    if (!has_selection()) return out;
    TextPos s = std::min(anchor_, focus_), e = std::max(anchor_, focus_);
    for (int i = s.item; i <= e.item && i < static_cast<int>(items_.size()); ++i) {
        const TextItem& it = items_[static_cast<std::size_t>(i)];
        if (i > s.item) {
            const TextItem& prev = items_[static_cast<std::size_t>(i - 1)];
            if (prev.block == it.block && prev.row == it.row)
                out += L'\t';
            else if (prev.block == it.block)
                out += L"\r\n";
            else {
                const Block& pb = doc_.blocks[static_cast<std::size_t>(prev.block)];
                const Block& cb = doc_.blocks[static_cast<std::size_t>(it.block)];
                out += (pb.tight && cb.tight) ? L"\r\n" : L"\r\n\r\n";
            }
        }
        UINT32 a = i == s.item ? s.offset : 0;
        UINT32 b = i == e.item ? e.offset : static_cast<UINT32>(it.text.size());
        for (UINT32 k = a; k < b && k < it.text.size(); ++k) {
            if (it.text[k] == L'\n')
                out += L"\r\n";
            else
                out += it.text[k];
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
    if (!p.valid() || p.item >= static_cast<int>(items_.size())) return;
    const std::wstring& t = items_[static_cast<std::size_t>(p.item)].text;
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
    anchor_ = {p.item, static_cast<UINT32>(a)};
    focus_ = {p.item, static_cast<UINT32>(b)};
}

void DocumentView::select_paragraph(TextPos p) {
    if (!p.valid() || p.item >= static_cast<int>(items_.size())) return;
    anchor_ = {p.item, 0};
    focus_ = {p.item, static_cast<UINT32>(items_[static_cast<std::size_t>(p.item)].text.size())};
}

bool DocumentView::find(const std::wstring& needle_in, bool forward, bool match_case, bool whole_word,
                        int start_item) {
    const int n = static_cast<int>(items_.size());
    if (needle_in.empty() || n == 0) return false;
    const std::wstring needle = match_case ? needle_in : lowered(needle_in);
    const std::size_t len = needle.size();

    TextPos start;
    if (has_selection()) {
        start = forward ? std::max(anchor_, focus_) : std::min(anchor_, focus_);
    } else {
        start.item = std::min(std::max(start_item, 0), n - 1);
        start.offset = forward ? 0 : static_cast<UINT32>(items_[static_cast<std::size_t>(start.item)].text.size());
    }

    for (int step = 0; step <= n; ++step) {
        int i = forward ? (start.item + step) % n : ((start.item - step) % n + n) % n;
        const std::wstring& raw = items_[static_cast<std::size_t>(i)].text;
        const std::wstring text = match_case ? raw : lowered(raw);
        if (text.size() < len) continue;
        std::size_t found = std::wstring::npos;
        if (forward) {
            std::size_t from = (step == 0) ? start.offset : 0;
            for (std::size_t p = text.find(needle, from); p != std::wstring::npos; p = text.find(needle, p + 1))
                if (!whole_word || whole_word_at(text, p, len)) { found = p; break; }
        } else {
            std::size_t limit = text.size() - len;  // last possible start
            if (step == 0) {
                if (start.offset == 0) continue;
                limit = std::min<std::size_t>(limit, start.offset - 1);
            }
            for (std::size_t p = text.rfind(needle, limit); p != std::wstring::npos;
                 p = (p == 0 ? std::wstring::npos : text.rfind(needle, p - 1)))
                if (!whole_word || whole_word_at(text, p, len)) { found = p; break; }
        }
        if (found != std::wstring::npos) {
            anchor_ = {i, static_cast<UINT32>(found)};
            focus_ = {i, static_cast<UINT32>(found + len)};
            return true;
        }
    }
    return false;
}

bool DocumentView::position_extent(TextPos p, float* top, float* bottom) const {
    if (!p.valid() || p.item >= static_cast<int>(items_.size())) return false;
    const TextItem& it = items_[static_cast<std::size_t>(p.item)];
    FLOAT px = 0, py = 0;
    DWRITE_HIT_TEST_METRICS m = {};
    if (FAILED(it.layout->HitTestTextPosition(p.offset, FALSE, &px, &py, &m))) return false;
    *top = it.y + m.top;
    *bottom = it.y + m.top + m.height;
    return true;
}

int DocumentView::item_at_or_below(float y) const {
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (items_[i].y + items_[i].h >= y) return static_cast<int>(i);
    return 0;
}

float DocumentView::heading_y(const std::string& slug) const {
    std::string want = slug;
    for (char& c : want) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    for (const HeadingInfo& h : headings_y_)
        if (h.slug == want) return h.y;
    return -1.0f;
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
    const auto& hs = view.headings();
    std::size_t count = 0;
    for (const HeadingInfo& h : hs)
        if (h.level <= kTocMaxLevel) ++count;
    if (generation_ == view.generation() && width_ == width && count == entries_.size()) return;
    if (generation_ != view.generation()) {
        scroll_ = 0;
        hover_ = current_ = -1;
    }
    generation_ = view.generation();
    width_ = width;
    entries_.clear();
    int min_level = 6;
    for (const HeadingInfo& h : hs)
        if (h.level <= kTocMaxLevel) min_level = std::min(min_level, h.level);
    for (std::size_t i = 0; i < hs.size(); ++i) {
        const HeadingInfo& h = hs[i];
        if (h.level > kTocMaxLevel) continue;
        Entry e;
        e.heading = static_cast<int>(i);
        e.indent = kTocPadX + static_cast<float>(h.level - min_level) * kTocIndent;
        float w = std::max(20.0f, width - e.indent - kTocPadX);
        const std::wstring& t = h.text.empty() ? std::wstring(L"(untitled)") : h.text;
        if (FAILED(dwrite_->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), format_.Get(), w, kTocRow,
                                             e.layout.GetAddressOf())))
            continue;
        if (h.level == min_level)
            e.layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, static_cast<UINT32>(t.size())});
        entries_.push_back(std::move(e));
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

bool TocView::set_current(const DocumentView& view, float doc_scroll) {
    const auto& hs = view.headings();
    int cur = -1;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        std::size_t h = static_cast<std::size_t>(entries_[i].heading);
        if (h < hs.size() && hs[h].y <= doc_scroll + 16.0f) cur = static_cast<int>(i);
        else break;
    }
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
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        float y = kTocListTop + static_cast<float>(i) * kTocRow - scroll_;
        if (y + kTocRow < kTocListTop - 4) continue;
        if (y > height) break;
        const Entry& e = entries_[i];
        int idx = static_cast<int>(i);
        if (idx == hover_ || idx == current_) {
            D2D1_RECT_F r = D2D1::RectF(6, y + 1, width - 7, y + kTocRow - 1);
            rt->FillRoundedRectangle(D2D1::RoundedRect(r, 4, 4), view.brush(idx == current_ ? kInlineCodeBg : kZebra));
            if (idx == current_)
                rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(6, y + 5, 9, y + kTocRow - 5), 1.5f, 1.5f),
                                         view.brush(kLink));
        }
        std::size_t h = static_cast<std::size_t>(e.heading);
        bool minor = h < hs.size() && hs[h].level > 2;
        Color c = idx == current_ ? kLink : (minor ? kMuted : kText);
        rt->DrawTextLayout(D2D1::Point2F(e.indent + 4, y), e.layout.Get(), view.brush(c));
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
