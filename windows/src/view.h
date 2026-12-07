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

// Colors of the current theme (light or dark), shared by the document and
// the table of contents.
enum Color { kText, kMuted, kLink, kCodeBg, kInlineCodeBg, kRule, kTableHeadBg, kZebra,
             kSelection, kCheckBorder, kCheckFill, kWhite, kBackground, kSidebar, kColorCount };
UINT32 theme_color(Color c, bool dark);

// A heading as the table of contents needs it.
struct HeadingInfo {
    float y = 0;          // top, in document coordinates (after layout)
    std::string slug;     // anchor for "#..." links
    int level = 1;
    std::wstring text;    // one line
};

class DocumentView {
public:
    bool init(ID2D1Factory* d2d, IDWriteFactory* dwrite);

    // Light or dark colors. Recreates the brushes (and so the layouts).
    void set_dark(bool dark);
    bool dark() const { return dark_; }
    ID2D1SolidColorBrush* brush(Color c) const { return brushes_[c].Get(); }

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

    // Draws the document with its left edge at origin_x DIPs, scaled by
    // zoom. scroll, view_width and view_height are in document units. The
    // caller clears the background and sets any clip.
    void paint(ID2D1RenderTarget* rt, float origin_x, float zoom, float scroll, float view_width,
               float view_height);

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

    // Every heading in reading order, with y from the last layout.
    const std::vector<HeadingInfo>& headings() const { return headings_y_; }
    // Changes whenever a new document is set.
    unsigned generation() const { return generation_; }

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
    std::vector<HeadingInfo> headings_y_;
    unsigned generation_ = 0;
    bool dark_ = false;
    ID2D1RenderTarget* rt_ = nullptr;  // not owned; the App keeps it alive
    ComPtr<IDWriteTextLayout> hint_;

    TextPos anchor_, focus_;
};

// The table of contents sidebar: one line per heading (levels 1-4).
// Coordinates are DIPs relative to the pane's top-left corner; the pane
// is drawn at UI size (not zoomed).
class TocView {
public:
    bool init(IDWriteFactory* dwrite);
    // Rebuilds the entries when the document or the pane width changed.
    void update(const DocumentView& view, float width);
    void paint(ID2D1RenderTarget* rt, const DocumentView& view, float width, float height);

    float content_height() const;
    float scroll() const { return scroll_; }
    void scroll_to(float y, float view_height);
    int entry_at(float y) const;  // index into the entries, or -1
    // Heading index (into DocumentView::headings) of an entry.
    int heading_of(int entry) const { return entries_[static_cast<std::size_t>(entry)].heading; }
    int entry_count() const { return static_cast<int>(entries_.size()); }
    // Returns true if the hover changed (needs a repaint).
    bool set_hover(int entry);
    // Marks the section shown at the top of the document view. Returns true
    // if it changed.
    bool set_current(const DocumentView& view, float doc_scroll);
    // Scrolls the pane so the current entry is visible.
    void reveal_current(float view_height);

private:
    struct Entry { int heading; ComPtr<IDWriteTextLayout> layout; float indent; };
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteTextFormat> format_, title_format_;
    ComPtr<IDWriteInlineObject> ellipsis_;
    ComPtr<IDWriteTextLayout> title_, empty_;
    std::vector<Entry> entries_;
    unsigned generation_ = 0xFFFFFFFF;
    float width_ = -1;
    float scroll_ = 0;
    int hover_ = -1, current_ = -1;
};

// UTF-8 -> UTF-16 with a byte offset -> UTF-16 offset map (size + 1 entries).
// Invalid UTF-8 bytes become U+FFFD.
std::wstring widen(const std::string& s, std::vector<UINT32>* map = nullptr);

// "%20" -> " " (bytes; the result is still UTF-8).
std::string percent_decode(const std::string& s);

// Lower-case URL scheme ("https"), or "" for a relative or drive path.
std::string url_scheme(const std::string& s);

}  // namespace readmd_win
