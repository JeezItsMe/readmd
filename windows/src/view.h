// ReadMD for Windows: lays out and draws a readmd::Document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Uses only Direct2D 1.0, DirectWrite 1.0 and WIC 1 (Windows 7 SP1).
// All coordinates are document DIPs: x from the window's left edge,
// y from the top of the document (before scrolling).
#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <string>
#include <vector>

#include "readmd/document.h"

namespace readmd_win {

using Microsoft::WRL::ComPtr;

// A caret position: text item index + UTF-16 offset inside it.
struct TextPos {
    int item = -1;
    UINT32 offset = 0;
    bool valid() const { return item >= 0; }
};
inline bool operator<(const TextPos& a, const TextPos& b) {
    return a.item != b.item ? a.item < b.item : a.offset < b.offset;
}
inline bool operator==(const TextPos& a, const TextPos& b) {
    return a.item == b.item && a.offset == b.offset;
}

class DocumentView {
public:
    bool init(ID2D1Factory* d2d, IDWriteFactory* dwrite);

    // Takes the document; base_dir resolves relative image paths.
    void set_document(readmd::Document&& doc, const std::wstring& base_dir);
    bool has_document() const { return has_doc_; }
    const readmd::Document& document() const { return doc_; }

    // Device resources. Call with null when the render target is discarded.
    void set_render_target(ID2D1RenderTarget* rt);

    void layout(float width);
    bool needs_layout(float width) const { return width != laid_out_width_; }
    void invalidate_layout() { laid_out_width_ = -1.0f; }
    float content_height() const { return content_height_; }

    void paint(ID2D1RenderTarget* rt, float scroll, float view_height);

    // Hit testing, in document coordinates.
    // Nearest caret position. With char_under, the offset is the character
    // under the point instead of the nearest gap between characters.
    TextPos hit_test(float x, float y, bool char_under = false) const;
    bool link_at(float x, float y, std::string* href) const;
    bool over_text(float x, float y) const;

    // Selection.
    void set_selection(TextPos anchor, TextPos focus) { anchor_ = anchor; focus_ = focus; }
    void clear_selection() { anchor_ = focus_ = TextPos(); }
    bool has_selection() const { return anchor_.valid() && focus_.valid() && !(anchor_ == focus_); }
    void select_all();
    void select_word(TextPos p);       // the word (or space run) containing p.offset
    void select_paragraph(TextPos p);  // the whole text item (paragraph, cell, ...)
    std::wstring selected_text() const;
    TextPos anchor() const { return anchor_; }

    // Finds the next (or previous) match after (or before) the selection, or
    // from start_item when nothing is selected, wrapping around. Selects the
    // match and returns true, or returns false if there is none.
    bool find(const std::wstring& needle, bool forward, bool match_case, bool whole_word, int start_item);

    // Vertical extent of a caret position, for scrolling it into view.
    bool position_extent(TextPos p, float* top, float* bottom) const;

    // First text item at or below y (for starting a search at the view).
    int item_at_or_below(float y) const;

    // Top of the heading whose anchor slug matches, or -1.
    float heading_y(const std::string& slug) const;

private:
    struct Range { UINT32 start, length; int link; };

    struct TextItem {
        ComPtr<IDWriteTextLayout> layout;
        std::wstring text;
        float x = 0, y = 0, w = 0, h = 0;
        int block = -1, row = -1, col = -1;
        bool muted = false;           // block quote text
        std::vector<Range> links;
        std::vector<Range> codes;     // inline code, for the grey background
    };
    struct Fill { D2D1_RECT_F r; int color; float radius; };
    struct Line { D2D1_POINT_2F a, b; int color; float width; };
    struct Marker { ComPtr<IDWriteTextLayout> layout; float x, y; bool muted; };
    struct Checkbox { D2D1_RECT_F r; bool checked; };
    struct ImageBox { D2D1_RECT_F r; int image; int link; };
    struct Image {
        std::wstring path;
        bool failed = false;
        UINT width = 0, height = 0;
        ComPtr<IWICFormatConverter> source;
        ComPtr<ID2D1Bitmap> bitmap;   // per render target
    };
    struct Heading { float y; std::string slug; };

    enum Color { kText, kMuted, kLink, kCodeBg, kInlineCodeBg, kRule, kTableHeadBg, kZebra,
                 kSelection, kCheckBorder, kCheckFill, kWhite, kColorCount };

    ComPtr<IDWriteTextFormat> make_format(const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight);
    IDWriteTextFormat* format_for(const readmd::Block& b) const;
    ComPtr<IDWriteTextLayout> make_layout(const readmd::Inline& in, IDWriteTextFormat* format, float width,
                                          float font_size, TextItem& item);
    void add_code_backgrounds(const TextItem& item);
    int load_image(const std::string& src);
    bool layout_images(const readmd::Inline& in, float x, float& y, float avail);
    void layout_table(const readmd::Block& b, int block_index, float x, float& y, float avail);
    float first_line_center(IDWriteTextLayout* layout) const;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IDWriteTextFormat> body_, code_, headings_[6];
    ComPtr<ID2D1SolidColorBrush> brushes_[kColorCount];

    readmd::Document doc_;
    bool has_doc_ = false;
    std::wstring base_dir_;

    float laid_out_width_ = -1.0f;
    float content_height_ = 0.0f;
    std::vector<TextItem> items_;
    std::vector<Fill> fills_;
    std::vector<Line> lines_;
    std::vector<Marker> markers_;
    std::vector<Checkbox> checks_;
    std::vector<ImageBox> image_boxes_;
    std::vector<Image> images_;
    std::vector<Heading> headings_y_;
    ComPtr<IDWriteTextLayout> hint_;

    TextPos anchor_, focus_;
};

// UTF-8 -> UTF-16 with a byte offset -> UTF-16 offset map (size + 1 entries).
// Invalid UTF-8 bytes become U+FFFD.
std::wstring widen(const std::string& s, std::vector<UINT32>* map = nullptr);

// "%20" -> " " (bytes; the result is still UTF-8).
std::string percent_decode(const std::string& s);

// Lower-case URL scheme ("https"), or "" for a relative or drive path.
std::string url_scheme(const std::string& s);

}  // namespace readmd_win
