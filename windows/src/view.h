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

#include <functional>

#include <map>
#include <string>
#include <vector>

#include "readmd/document.h"

namespace readmd_win {

using Microsoft::WRL::ComPtr;

// A caret position: layout unit, text item within it, UTF-16 offset inside it.
// Units and their items depend only on the document, so a position stays
// valid while its part of the document is not laid out.
struct TextPos {
    int unit = -1;
    int item = 0;
    UINT32 offset = 0;
    bool valid() const { return unit >= 0; }
};
inline bool operator<(const TextPos& a, const TextPos& b) {
    if (a.unit != b.unit) return a.unit < b.unit;
    return a.item != b.item ? a.item < b.item : a.offset < b.offset;
}
inline bool operator==(const TextPos& a, const TextPos& b) {
    return a.unit == b.unit && a.item == b.item && a.offset == b.offset;
}

// A point in the document. y is a double: tall documents are past the
// precision of a float.
struct DocPoint {
    float x = 0;
    double y = 0;
};

// Colors of the current theme (light or dark), shared by the document and
// the table of contents.
enum Color { kText, kMuted, kLink, kCodeBg, kInlineCodeBg, kRule, kTableHeadBg, kZebra,
             kSelection, kCheckBorder, kCheckFill, kWhite, kBackground, kSidebar, kMark, kSynKeyword,
             kSynString, kSynComment, kSynNumber, kColorCount };
UINT32 theme_color(Color c, bool dark);

// A heading as the table of contents needs it.
struct HeadingInfo {
    int unit = 0;   // the layout unit that starts it
    int block = 0;  // index into Document::blocks
    int level = 1;
};

// Lays out only the parts of the document that are looked at, so big files
// open quickly. The document is cut into "units" (a block, or a slice of a
// big one). Every unit has an estimated height until it is first laid out.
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
    // Opens or closes a <details> section (id as in Block::fold_head).
    void toggle_fold(int id);

    // Printing (print.cpp). A copy with every section open; page boundaries
    // for a page of the given size in DIPs; and one page drawn with GDI.
    void copy_for_print(DocumentView& out) const;
    // `more` is told the pages so far after each one; false stops early.
    std::vector<double> paginate(float width, double page_height, const std::function<bool(int)>& more);
    void print_page(HDC dc, const RECT& area, float sx, float sy, double top, double bottom);

    // Device resources. Call with null when the render target is discarded.
    void set_render_target(ID2D1RenderTarget* rt);

    // Sets the width and estimates every height.
    void layout(float width);
    bool needs_layout(float width) const { return width != laid_out_width_; }
    bool is_laid_out() const { return !heights_.empty(); }
    void invalidate_layout() { laid_out_width_ = -1.0f; }
    double content_height() const { return top_of(static_cast<int>(units_.size())); }

    // Lays out what is visible at scroll. Real heights replace estimates, so
    // returns the scroll offset that keeps the same text in place.
    double realize(double scroll, double view_height);

    // A scroll offset as "unit + fraction of it", which survives relayout.
    double position_at(double scroll) const;
    double scroll_for_position(double position);

    // Draws the document with its left edge at origin_x DIPs, scaled by
    // zoom. scroll, view_width and view_height are in document units. The
    // caller clears the background and sets any clip.
    void paint(ID2D1RenderTarget* rt, float origin_x, float zoom, double scroll, float view_width,
               float view_height);

    // Hit testing, in document coordinates, on the laid-out (visible) part.
    // Nearest caret position. With char_under, the offset is the character
    // under the point instead of the nearest gap between characters.
    TextPos hit_test(float x, double y, bool char_under = false) const;
    bool link_at(float x, double y, std::string* href) const;
    bool over_text(float x, double y) const;

    // Selection.
    void set_selection(TextPos anchor, TextPos focus) { anchor_ = anchor; focus_ = focus; }
    void clear_selection() { anchor_ = focus_ = TextPos(); }
    bool has_selection() const { return anchor_.valid() && focus_.valid() && !(anchor_ == focus_); }
    void select_all();
    void select_word(TextPos p);       // the word (or space run) containing p.offset
    void select_paragraph(TextPos p);  // the whole text item (paragraph, cell, ...)
    std::wstring selected_text();
    TextPos anchor() const { return anchor_; }

    // Finds the next (or previous) match after (or before) the selection, or
    // from start_unit when nothing is selected, wrapping around. Selects the
    // match and returns true, or returns false if there is none.
    bool find(const std::wstring& needle, bool forward, bool match_case, bool whole_word, int start_unit);

    // Vertical extent of a caret position, for scrolling it into view.
    bool position_extent(TextPos p, double* top, double* bottom);

    int unit_at(double y) const;  // the unit containing y

    // Every heading in reading order.
    const std::vector<HeadingInfo>& headings() const { return headings_; }
    std::wstring heading_text(int index) const;  // one line
    double heading_top(int index) const;         // may be an estimate
    double measure_heading(int index);           // lays it out first
    // Top of the heading whose anchor slug matches, or -1.
    double heading_y(const std::string& slug);
    // Changes whenever a new document is set.
    unsigned generation() const { return generation_; }

private:
    struct Range { UINT32 start, length; int link; };

    struct TextItem {
        ComPtr<IDWriteTextLayout> layout;
        std::wstring text;
        float x = 0, y = 0, w = 0, h = 0;
        bool muted = false;           // block quote text
        std::vector<Range> links;
        std::vector<Range> codes;     // inline code, for the grey background
        std::vector<Range> marks;     // ==highlighted== text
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

    // A block, or a slice of a big one: bytes of its text, or table rows.
    struct Unit {
        std::uint32_t block = 0;
        std::uint32_t begin = 0, end = 0;
        std::uint32_t lines = 1;   // for the height estimate
        bool first = true, last = true;  // of its block
        bool newline_before = false;     // the slices were cut at a line break
    };
    // A laid-out unit. y is relative to the unit's top.
    struct Laid {
        std::vector<TextItem> items;
        std::vector<Fill> fills;
        std::vector<Line> lines;
        std::vector<Marker> markers;
        std::vector<Checkbox> checks;
        std::vector<ImageBox> images;
        float height = 0;
    };
    struct ItemText { std::wstring text; int row; };
    struct FoundImage { int image; int link; };

    void build_units();
    void reset_units();
    bool hidden(const readmd::Block& b) const;
    void add_backgrounds(const std::vector<Range>& ranges, const TextItem& item, int color, Laid& out);
    float gap_of(int unit) const;
    float estimate(int unit) const;
    double top_of(int unit) const;
    void set_height(int unit, float height);
    const Laid& ensure(int unit);
    const Laid* laid(int unit) const;
    void build(int unit, Laid& out);
    void trim_cache(int first, int last);
    void item_texts(int unit, std::vector<ItemText>& out);
    float block_width(const readmd::Block& b) const;

    ComPtr<IDWriteTextFormat> make_format(const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight);
    IDWriteTextFormat* format_for(const readmd::Block& b) const;
    ComPtr<IDWriteTextLayout> make_layout(const readmd::Inline& in, IDWriteTextFormat* format, float width,
                                          float font_size, TextItem& item);
    void add_code_backgrounds(const TextItem& item, Laid& out);
    int load_image(const std::string& src);
    bool image_paragraph(const readmd::Inline& in, std::vector<FoundImage>& list);
    const std::vector<float>& column_widths(int block, float avail);
    void layout_table(const Unit& u, float x, float& y, float avail, Laid& out);
    float first_line_center(IDWriteTextLayout* layout) const;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IDWriteTextFormat> body_, code_, heading_formats_[6];
    ComPtr<ID2D1SolidColorBrush> brushes_[kColorCount];

    readmd::Document doc_;
    bool has_doc_ = false;
    std::wstring base_dir_;

    float laid_out_width_ = -1.0f;
    float content_w_ = 0.0f, left_ = 0.0f;
    std::vector<Unit> units_;
    std::vector<float> heights_;
    std::vector<double> sums_;  // Fenwick tree over heights_
    std::map<int, Laid> cache_;
    std::map<int, std::vector<float>> columns_;  // by table block
    std::vector<Image> images_;
    std::map<std::wstring, int> image_index_;
    std::vector<HeadingInfo> headings_;
    bool color_fonts_ = false;  // colour emoji: Windows 8.1 and later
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
    int heading_of(int entry) const { return entries_[static_cast<std::size_t>(entry)]; }
    int entry_count() const { return static_cast<int>(entries_.size()); }
    // Returns true if the hover changed (needs a repaint).
    bool set_hover(int entry);
    // Marks the section shown at the top of the document view. At the very
    // bottom of the document the last section is marked, since the last
    // heading may never be able to reach the top. Returns true if it changed.
    bool set_current(const DocumentView& view, double doc_scroll, bool at_bottom);
    // Scrolls the pane so the current entry is visible.
    void reveal_current(float view_height);

private:
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteTextFormat> format_, title_format_;
    ComPtr<IDWriteInlineObject> ellipsis_;
    ComPtr<IDWriteTextLayout> title_, empty_;
    std::vector<int> entries_;  // heading indices
    std::map<int, ComPtr<IDWriteTextLayout>> layouts_;  // of the entries seen
    int min_level_ = 1;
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
