// ReadMD for Linux: lays out and draws a readmd::Document with Pango and cairo.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The same layout rules as the Windows app (windows/src/view.cpp): only what is
// looked at is laid out, so big files open quickly. Coordinates are document
// units (one is one logical pixel at 100% zoom): x from the view's left edge,
// y from the top of the document. Text offsets are UTF-8 bytes.
#pragma once

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <pango/pangocairo.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "readmd/document.h"

namespace readmd_linux {

// A caret position: layout unit, text item within it, byte offset inside it.
struct TextPos {
    int unit = -1;
    int item = 0;
    int offset = 0;
    bool valid() const { return unit >= 0; }
};
inline bool operator<(const TextPos& a, const TextPos& b) {
    if (a.unit != b.unit) return a.unit < b.unit;
    return a.item != b.item ? a.item < b.item : a.offset < b.offset;
}
inline bool operator==(const TextPos& a, const TextPos& b) {
    return a.unit == b.unit && a.item == b.item && a.offset == b.offset;
}

struct HeadingInfo {
    int unit = 0;
    int block = 0;
    int level = 1;
};

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
};

// "%20" -> " ".
std::string percent_decode(const std::string& s);
// Lower-case URL scheme ("https"), or "" for a relative path.
std::string url_scheme(const std::string& s);
void set_color(cairo_t* cr, int color, bool dark);  // a readmd::theme::Color

class DocumentView {
public:
    DocumentView();
    DocumentView(const DocumentView&) = delete;
    DocumentView& operator=(const DocumentView&) = delete;

    void set_dark(bool dark);
    bool dark() const { return dark_; }

    // Takes the document; base_dir resolves relative image paths.
    void set_document(readmd::Document&& doc, const std::string& base_dir);
    bool has_document() const { return has_doc_; }
    const readmd::Document& document() const { return doc_; }
    void toggle_fold(int id);

    void layout(double width);
    bool needs_layout(double width) const { return width != laid_out_width_; }
    void invalidate_layout() { laid_out_width_ = -1; }
    double content_height() const { return top_of(static_cast<int>(units_.size())); }
    // Lays out what is visible at scroll; returns the scroll offset that keeps
    // the same text in place.
    double realize(double scroll, double view_height);
    double position_at(double scroll) const;
    double scroll_for_position(double position);

    // Draws what is visible. The caller sets the zoom and origin and clears.
    void paint(cairo_t* cr, double scroll, double view_width, double view_height);

    TextPos hit_test(double x, double y, bool char_under = false) const;
    bool link_at(double x, double y, std::string* href) const;
    bool over_text(double x, double y) const;

    void set_selection(TextPos anchor, TextPos focus) { anchor_ = anchor; focus_ = focus; }
    void clear_selection() { anchor_ = focus_ = TextPos(); }
    bool has_selection() const { return anchor_.valid() && focus_.valid() && !(anchor_ == focus_); }
    void select_all();
    void select_word(TextPos p);
    void select_paragraph(TextPos p);
    std::string selected_text();
    TextPos anchor() const { return anchor_; }
    bool find(const std::string& needle, bool forward, bool match_case, bool whole_word, int start_unit);
    bool position_extent(TextPos p, double* top, double* bottom);
    int unit_at(double y) const;

    const std::vector<HeadingInfo>& headings() const { return headings_; }
    std::string heading_text(int index) const;
    double heading_top(int index) const;
    double measure_heading(int index);
    double heading_y(const std::string& slug);
    unsigned generation() const { return generation_; }

    // Printing. A copy with every section open and light colours; pages are
    // found a few units at a time, so the window stays usable.
    void copy_for_print(DocumentView& out) const;
    void paginate_begin(double width, double page_height);
    bool paginate_step(int units);  // true when done
    double paginate_progress() const;
    const std::vector<double>& page_breaks() const { return breaks_; }
    void print_page(cairo_t* cr, double top, double bottom);

private:
    using Layout = std::shared_ptr<PangoLayout>;
    struct Range { int start, end, link; };
    struct TextItem {
        Layout layout;
        std::string text;
        double x = 0, y = 0, w = 0, h = 0;
        bool muted = false;
        std::vector<Range> links, codes, marks;
    };
    struct Fill { Rect r; int color; double radius; };
    struct Line { double x1, y1, x2, y2; int color; double width; };
    struct Marker { Layout layout; double x, y; bool muted; };
    struct Checkbox { Rect r; bool checked; };
    struct ImageBox { Rect r; int image; int link; };
    struct Unit {
        std::uint32_t block = 0, begin = 0, end = 0, lines = 1;
        bool first = true, last = true, newline_before = false;
    };
    struct Laid {
        std::vector<TextItem> items;
        std::vector<Fill> fills;
        std::vector<Line> lines;
        std::vector<Marker> markers;
        std::vector<Checkbox> checks;
        std::vector<ImageBox> images;
        double height = 0;
    };
    struct ItemText { std::string text; int row; };
    struct FoundImage { int image; int link; };

    void build_units();
    void reset_units();
    bool hidden(const readmd::Block& b) const;
    double gap_of(int unit) const;
    double estimate(int unit) const;
    double top_of(int unit) const;
    void set_height(int unit, double height);
    const Laid& ensure(int unit);
    const Laid* laid(int unit) const;
    void build(int unit, Laid& out);
    void trim_cache(int first, int last);
    void item_texts(int unit, std::vector<ItemText>& out);
    double block_width(const readmd::Block& b) const;
    Layout new_layout(const char* family, double size, int weight, double width) const;
    bool make_layout(const readmd::Inline& in, const readmd::Block& b, double width, bool header, TextItem& item) const;
    int load_image(const std::string& src);
    bool image_paragraph(const readmd::Inline& in, std::vector<FoundImage>& list);
    const std::vector<double>& column_widths(int block, double avail);
    void layout_table(const Unit& u, double x, double& y, double avail, Laid& out);
    void add_backgrounds(const std::vector<Range>& ranges, const TextItem& item, int color, Laid& out) const;
    void draw_unit_fills(cairo_t* cr, const Laid& l) const;
    void draw_unit(cairo_t* cr, const Laid& l);

    std::shared_ptr<PangoContext> pango_;
    readmd::Document doc_;
    bool has_doc_ = false;
    std::string base_dir_;

    double laid_out_width_ = -1, content_w_ = 0, left_ = 0;
    std::vector<Unit> units_;
    std::vector<double> heights_;
    std::vector<double> sums_;  // Fenwick tree over heights_
    std::map<int, Laid> cache_;
    std::map<int, std::vector<double>> columns_;
    std::vector<std::shared_ptr<GdkPixbuf>> images_;  // empty: failed
    std::map<std::string, int> image_index_;
    std::vector<HeadingInfo> headings_;
    unsigned generation_ = 0;
    bool dark_ = false;
    TextPos anchor_, focus_;

    std::vector<double> breaks_;
    double page_height_ = 0;
    bool paginated_ = false;
};

}  // namespace readmd_linux
