// One reader window.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <gtk/gtk.h>

#include <string>
#include <vector>

#include "view.h"

namespace readmd_linux {

class Window {
public:
    // A new window, empty or showing path (scrolled to #fragment). The window
    // deletes itself when closed.
    static Window* create(GtkApplication* app, const std::string& path = {}, const std::string& fragment = {});
    static Window* of(GtkWindow* window);
    static void install_actions(GtkApplication* app);
    static void refresh_all(GtkApplication* app);  // theme and recent files

    GtkWindow* gtk() const { return window_; }
    bool has_document() const { return view_.has_document(); }
    bool open(const std::string& path);  // as the reader asked for it
    DocumentView& view() { return view_; }
    const std::string& path() const { return path_; }
    void message(const std::string& text);

private:
    enum class OpenMode { User, Link, History, Reload };
    struct Visit { std::string path; double position; };

    Window() = default;
    ~Window();
    void build(GtkApplication* app);
    bool load(const std::string& path, OpenMode mode);
    void apply_theme();
    void rebuild_recent_menu();
    void set_zoom(int percent);
    void step_zoom(int direction);

    double view_width() const;
    double view_height() const;
    double position() { return view_.position_at(scroll_); }
    void relayout_if_needed();
    void update_scrollbar();
    void move_to(double y);
    void scroll_to(double y);
    void glide_by(double d);
    void stop_glide();
    void restore_position(double position);
    void redraw();

    void draw(cairo_t* cr, int width, int height);
    void to_document(double x, double y, double* dx, double* dy) const;

    void press(GtkGestureClick* gesture, int presses, double x, double y);
    void release(GtkGestureClick* gesture, int presses, double x, double y);
    void drag_to(double x, double y);
    void motion(double x, double y);
    bool wheel(GtkEventControllerScroll* controller, double dx, double dy);
    bool key(guint keyval, GdkModifierType state);
    void context_menu(double x, double y);

    void activate_link(const std::string& href, bool new_window);
    void scroll_to_anchor(const std::string& fragment);
    void push_history();
    void go_history(bool back);
    void jump_heading(bool next);
    void copy_selection();
    void copy_text(const std::string& text);

    void show_find();
    void hide_find();
    void find_again(bool forward, bool from_current = false);
    void sync_toc();
    void update_toc_visibility();
    void toggle_toc(bool on);
    void show_open_dialog();
    void show_shortcuts();
    void show_about();
    void make_default_app();
    void file_changed();

    static void action(GSimpleAction* action, GVariant* parameter, gpointer self);

    GtkApplication* app_ = nullptr;
    GtkWindow* window_ = nullptr;
    GtkWidget* area_ = nullptr;
    GtkAdjustment* adjustment_ = nullptr;
    GtkWidget* toc_revealer_ = nullptr;
    GtkWidget* toc_list_ = nullptr;
    GtkStringList* toc_model_ = nullptr;
    GtkSingleSelection* toc_selection_ = nullptr;
    GtkWidget* toc_button_ = nullptr;
    GtkWidget* find_bar_ = nullptr;
    GtkWidget* find_entry_ = nullptr;
    GtkWidget* find_case_ = nullptr;
    GtkWidget* find_word_ = nullptr;
    GtkWidget* find_status_ = nullptr;
    GtkWidget* popover_ = nullptr;
    GMenu* recent_menu_ = nullptr;

    DocumentView view_;
    std::string path_;
    double scroll_ = 0;
    double zoom_ = 1.0;
    bool updating_scrollbar_ = false;
    bool toc_on_ = false;
    unsigned toc_generation_ = 0;

    double glide_left_ = 0;
    guint glide_id_ = 0;
    gint64 glide_time_ = 0;
    guint badge_timer_ = 0;
    guint reload_timer_ = 0;
    GFileMonitor* monitor_ = nullptr;
    gint64 stamp_time_ = 0, stamp_size_ = 0;

    std::vector<Visit> back_, forward_;
    bool selecting_ = false, pressed_ = false, touch_ = false;
    double press_x_ = 0, press_y_ = 0;
    double pan_scroll_ = 0;
    double pinch_zoom_ = 100;
    std::string context_href_;
    std::string needle_;
};

}  // namespace readmd_linux
