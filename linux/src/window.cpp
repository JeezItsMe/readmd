// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "window.h"

#include <gio/gdesktopappinfo.h>
#include <glib/gstdio.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "document_file.h"
#include "feedback.h"
#include "print.h"
#include "readmd/theme.h"
#include "settings.h"

namespace readmd_linux {

namespace theme = readmd::theme;

namespace {

constexpr double kLineStep = 20, kGlideMs = 90, kTocWidth = 240, kTocMinWindow = 560;
constexpr int kMaxHistory = 100;
constexpr int kZoomSteps[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
constexpr int kZoomMin = 50, kZoomMax = 300;
constexpr const char* kDesktopId = "org.readmd.ReadMD.desktop";

bool system_uses_dark() {
    // The desktop's "dark style" choice, where it publishes one.
    bool dark = false;
    if (GSettingsSchemaSource* source = g_settings_schema_source_get_default()) {
        if (GSettingsSchema* schema = g_settings_schema_source_lookup(source, "org.gnome.desktop.interface", TRUE)) {
            if (g_settings_schema_has_key(schema, "color-scheme")) {
                GSettings* s = g_settings_new("org.gnome.desktop.interface");
                char* value = g_settings_get_string(s, "color-scheme");
                dark = std::strcmp(value, "prefer-dark") == 0;
                g_free(value);
                g_object_unref(s);
            }
            g_settings_schema_unref(schema);
        }
    }
    return dark;
}

std::string dir_of(const std::string& path) {
    char* d = g_path_get_dirname(path.c_str());
    std::string out = d;
    g_free(d);
    return out;
}

std::string display_name(const std::string& path) {
    char* base = g_path_get_basename(path.c_str());
    char* shown = g_filename_display_name(base);
    std::string out = shown;
    g_free(shown);
    g_free(base);
    return out;
}

bool stamp_of(const std::string& path, gint64* time, gint64* size) {
    GStatBuf info;
    if (g_stat(path.c_str(), &info) != 0) return false;
    *time = static_cast<gint64>(info.st_mtim.tv_sec) * 1000000000 + info.st_mtim.tv_nsec;
    *size = info.st_size;
    return true;
}

bool animations_on(GtkWidget* widget) {
    gboolean on = TRUE;
    g_object_get(gtk_widget_get_settings(widget), "gtk-enable-animations", &on, nullptr);
    return on;
}

}  // namespace

Window* Window::of(GtkWindow* window) {
    return window ? static_cast<Window*>(g_object_get_data(G_OBJECT(window), "readmd")) : nullptr;
}

Window* Window::create(GtkApplication* app, const std::string& path, const std::string& fragment) {
    Window* w = new Window();
    w->build(app);
    gtk_window_present(w->window_);
    if (!path.empty() && w->open(path) && !fragment.empty()) w->scroll_to_anchor(fragment);
    return w;
}

Window::~Window() {
    stop_glide();
    if (badge_timer_) g_source_remove(badge_timer_);
    if (reload_timer_) g_source_remove(reload_timer_);
    if (monitor_) g_object_unref(monitor_);
    g_object_unref(recent_menu_);
}

// ---- Building ----

void Window::build(GtkApplication* app) {
    app_ = app;
    window_ = GTK_WINDOW(gtk_application_window_new(app));
    gtk_window_set_title(window_, "ReadMD");
    gtk_window_set_default_size(window_, 900, 700);
    gtk_window_set_icon_name(window_, "org.readmd.ReadMD");
    g_object_set_data_full(G_OBJECT(window_), "readmd", this, [](gpointer p) { delete static_cast<Window*>(p); });
    zoom_ = std::clamp(settings().get("Zoom", 100), kZoomMin, kZoomMax) / 100.0;
    toc_on_ = settings().get("TableOfContents", 0) != 0;

    // Actions.
    static const char* const names[] = {
        "new-window", "open", "reload", "page-setup", "print", "set-default", "close", "copy", "select-all",
        "find", "find-next", "find-previous", "zoom-in", "zoom-out", "zoom-reset", "back", "forward",
        "next-heading", "previous-heading", "top", "bottom", "shortcuts", "feedback", "problem", "about",
        "clear-recent", "open-link", "open-link-window", "copy-link"};
    for (const char* name : names) {
        GSimpleAction* a = g_simple_action_new(name, nullptr);
        g_signal_connect(a, "activate", G_CALLBACK(Window::action), this);
        g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(a));
        g_object_unref(a);
    }
    GSimpleAction* recent = g_simple_action_new("open-recent", G_VARIANT_TYPE_STRING);
    g_signal_connect(recent, "activate", G_CALLBACK(Window::action), this);
    g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(recent));
    g_object_unref(recent);

    auto stateful = [&](const char* name, const GVariantType* type, GVariant* state, GCallback changed) {
        GSimpleAction* a = g_simple_action_new_stateful(name, type, state);
        g_signal_connect(a, "change-state", changed, this);
        g_action_map_add_action(G_ACTION_MAP(window_), G_ACTION(a));
        g_object_unref(a);
    };
    stateful("contents", nullptr, g_variant_new_boolean(toc_on_),
             G_CALLBACK(+[](GSimpleAction* a, GVariant* value, gpointer self) {
                 g_simple_action_set_state(a, value);
                 static_cast<Window*>(self)->toggle_toc(g_variant_get_boolean(value));
             }));
    const char* themes[] = {"system", "light", "dark"};
    stateful("theme", G_VARIANT_TYPE_STRING,
             g_variant_new_string(themes[std::clamp(settings().get("Theme", 0), 0, 2)]),
             G_CALLBACK(+[](GSimpleAction*, GVariant* value, gpointer self) {
                 const std::string t = g_variant_get_string(value, nullptr);
                 settings().set("Theme", t == "light" ? kThemeLight : t == "dark" ? kThemeDark : kThemeSystem);
                 refresh_all(static_cast<Window*>(self)->app_);
             }));

    // Header bar and menu.
    GtkWidget* header = gtk_header_bar_new();
    gtk_window_set_titlebar(window_, header);
    GtkWidget* open_button = gtk_button_new_with_label("Open");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(open_button), "win.open");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), open_button);
    toc_button_ = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(toc_button_), "view-list-symbolic");
    gtk_widget_set_tooltip_text(toc_button_, "Table of Contents (Ctrl+Shift+O)");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(toc_button_), "win.contents");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), toc_button_);

    GMenu* menu = g_menu_new();
    auto section = [&](GMenu* parent) {
        GMenu* s = g_menu_new();
        g_menu_append_section(parent, nullptr, G_MENU_MODEL(s));
        g_object_unref(s);
        return s;
    };
    auto submenu = [&](GMenu* parent, const char* label) {
        GMenu* s = g_menu_new();
        g_menu_append_submenu(parent, label, G_MENU_MODEL(s));
        g_object_unref(s);
        return s;
    };
    GMenu* file = section(menu);
    g_menu_append(file, "New Window", "win.new-window");
    g_menu_append(file, "Open…", "win.open");
    recent_menu_ = g_menu_new();
    g_menu_append_submenu(file, "Open Recent", G_MENU_MODEL(recent_menu_));
    g_menu_append(file, "Reload", "win.reload");
    GMenu* paper = section(menu);
    g_menu_append(paper, "Page Setup…", "win.page-setup");
    g_menu_append(paper, "Print / PDF…", "win.print");
    GMenu* parts = section(menu);
    GMenu* edit = submenu(parts, "Edit");
    g_menu_append(edit, "Copy", "win.copy");
    g_menu_append(edit, "Select All", "win.select-all");
    g_menu_append(edit, "Find…", "win.find");
    g_menu_append(edit, "Find Next", "win.find-next");
    g_menu_append(edit, "Find Previous", "win.find-previous");
    GMenu* view = submenu(parts, "View");
    g_menu_append(view, "Table of Contents", "win.contents");
    g_menu_append(view, "Zoom In", "win.zoom-in");
    g_menu_append(view, "Zoom Out", "win.zoom-out");
    g_menu_append(view, "Reset Zoom", "win.zoom-reset");
    GMenu* themes_menu = submenu(view, "Theme");
    g_menu_append(themes_menu, "Follow System", "win.theme::system");
    g_menu_append(themes_menu, "Light", "win.theme::light");
    g_menu_append(themes_menu, "Dark", "win.theme::dark");
    GMenu* go = submenu(parts, "Go");
    g_menu_append(go, "Back", "win.back");
    g_menu_append(go, "Forward", "win.forward");
    g_menu_append(go, "Next Heading", "win.next-heading");
    g_menu_append(go, "Previous Heading", "win.previous-heading");
    g_menu_append(go, "Top", "win.top");
    g_menu_append(go, "Bottom", "win.bottom");
    GMenu* help = section(menu);
    g_menu_append(help, "Make ReadMD the Default for .md Files", "win.set-default");
    g_menu_append(help, "Keyboard Shortcuts", "win.shortcuts");
    g_menu_append(help, "Send Feedback…", "win.feedback");
    g_menu_append(help, "Report a Problem…", "win.problem");
    g_menu_append(help, "About ReadMD", "win.about");
    GtkWidget* menu_button = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_button), "open-menu-symbolic");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(menu_button), G_MENU_MODEL(menu));
    gtk_menu_button_set_primary(GTK_MENU_BUTTON(menu_button), TRUE);  // F10
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), menu_button);
    g_object_unref(menu);

    // Contents panel.
    toc_model_ = gtk_string_list_new(nullptr);
    toc_selection_ = gtk_single_selection_new(G_LIST_MODEL(toc_model_));
    gtk_single_selection_set_autoselect(toc_selection_, FALSE);
    gtk_single_selection_set_can_unselect(toc_selection_, TRUE);
    GtkListItemFactory* factory = gtk_signal_list_item_factory_new();
    g_signal_connect(factory, "setup", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* item, gpointer) {
        GtkWidget* label = gtk_label_new(nullptr);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_list_item_set_child(GTK_LIST_ITEM(item), label);
    }), nullptr);
    g_signal_connect(factory, "bind", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* item, gpointer) {
        GtkWidget* label = gtk_list_item_get_child(GTK_LIST_ITEM(item));
        GtkStringObject* s = GTK_STRING_OBJECT(gtk_list_item_get_item(GTK_LIST_ITEM(item)));
        const char* text = gtk_string_object_get_string(s);  // "<level> <text>"
        const int level = text[0] - '0';
        gtk_label_set_text(GTK_LABEL(label), text + 2);
        gtk_widget_set_margin_start(label, (level - 1) * 14);
        if (level <= 1) gtk_widget_add_css_class(label, "heading");
        else gtk_widget_remove_css_class(label, "heading");
    }), nullptr);
    toc_list_ = gtk_list_view_new(GTK_SELECTION_MODEL(toc_selection_), factory);
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(toc_list_), TRUE);
    gtk_widget_add_css_class(toc_list_, "navigation-sidebar");
    g_signal_connect(toc_list_, "activate", G_CALLBACK(+[](GtkListView*, guint at, gpointer self) {
        Window* w = static_cast<Window*>(self);
        // Entries are the headings of levels 1 to 4, in order.
        guint seen = 0;
        const auto& hs = w->view_.headings();
        for (std::size_t i = 0; i < hs.size(); ++i)
            if (hs[i].level <= 4 && seen++ == at) {
                w->scroll_to(w->view_.measure_heading(static_cast<int>(i)) - 12);
                break;
            }
        gtk_widget_grab_focus(w->area_);
    }), this);
    GtkWidget* toc_scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(toc_scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(toc_scroller), toc_list_);
    gtk_widget_set_vexpand(toc_scroller, TRUE);
    GtkWidget* toc_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(toc_box, static_cast<int>(kTocWidth), -1);
    GtkWidget* toc_title = gtk_label_new("CONTENTS");
    gtk_label_set_xalign(GTK_LABEL(toc_title), 0);
    gtk_widget_set_margin_start(toc_title, 16);
    gtk_widget_set_margin_top(toc_title, 12);
    gtk_widget_add_css_class(toc_title, "dim-label");
    gtk_box_append(GTK_BOX(toc_box), toc_title);
    gtk_box_append(GTK_BOX(toc_box), toc_scroller);
    toc_revealer_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(toc_revealer_), toc_box);
    gtk_box_append(GTK_BOX(toc_revealer_), gtk_separator_new(GTK_ORIENTATION_VERTICAL));
    gtk_widget_set_visible(toc_revealer_, FALSE);

    // The document.
    area_ = gtk_drawing_area_new();
    gtk_widget_set_hexpand(area_, TRUE);
    gtk_widget_set_vexpand(area_, TRUE);
    gtk_widget_set_focusable(area_, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area_),
                                   +[](GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer self) {
                                       static_cast<Window*>(self)->draw(cr, w, h);
                                   }, this, nullptr);
    g_signal_connect(area_, "resize", G_CALLBACK(+[](GtkDrawingArea*, int width, int, gpointer self) {
        Window* w = static_cast<Window*>(self);
        const double at = w->position();
        gtk_widget_set_visible(w->toc_revealer_,
                               w->toc_on_ && w->view_.has_document() &&
                                   width + (gtk_widget_get_visible(w->toc_revealer_) ? kTocWidth : 0) >= kTocMinWindow);
        if (w->view_.needs_layout(w->view_width())) w->restore_position(at);
        else w->move_to(w->scroll_);
        w->update_scrollbar();
    }), this);

    adjustment_ = gtk_adjustment_new(0, 0, 0, kLineStep * 2, 100, 0);
    g_signal_connect(adjustment_, "value-changed", G_CALLBACK(+[](GtkAdjustment* a, gpointer self) {
        Window* w = static_cast<Window*>(self);
        if (!w->updating_scrollbar_) w->scroll_to(gtk_adjustment_get_value(a));
    }), this);
    GtkWidget* bar = gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, adjustment_);

    // Input.
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);  // every button
    g_signal_connect(click, "pressed", G_CALLBACK(+[](GtkGestureClick* g, int n, double x, double y, gpointer self) {
        static_cast<Window*>(self)->press(g, n, x, y);
    }), this);
    g_signal_connect(click, "released", G_CALLBACK(+[](GtkGestureClick* g, int n, double x, double y, gpointer self) {
        static_cast<Window*>(self)->release(g, n, x, y);
    }), this);
    gtk_widget_add_controller(area_, GTK_EVENT_CONTROLLER(click));

    GtkGesture* drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", G_CALLBACK(+[](GtkGestureDrag* g, double, double, gpointer self) {
        Window* w = static_cast<Window*>(self);
        GdkDevice* device = gtk_gesture_get_device(GTK_GESTURE(g));
        w->touch_ = device && gdk_device_get_source(device) == GDK_SOURCE_TOUCHSCREEN;
        w->pan_scroll_ = w->scroll_;
    }), this);
    g_signal_connect(drag, "drag-update", G_CALLBACK(+[](GtkGestureDrag* g, double dx, double dy, gpointer self) {
        Window* w = static_cast<Window*>(self);
        if (w->touch_) {  // one finger scrolls
            w->scroll_to(w->pan_scroll_ - dy / w->zoom_);
            return;
        }
        double x = 0;
        double y = 0;
        gtk_gesture_drag_get_start_point(g, &x, &y);
        if (w->pressed_ && (w->selecting_ || dx * dx + dy * dy >= 16)) w->drag_to(x + dx, y + dy);
    }), this);
    gtk_widget_add_controller(area_, GTK_EVENT_CONTROLLER(drag));

    GtkGesture* pinch = gtk_gesture_zoom_new();
    g_signal_connect(pinch, "begin", G_CALLBACK(+[](GtkGesture*, GdkEventSequence*, gpointer self) {
        static_cast<Window*>(self)->pinch_zoom_ = static_cast<Window*>(self)->zoom_ * 100;
    }), this);
    g_signal_connect(pinch, "scale-changed", G_CALLBACK(+[](GtkGestureZoom*, double scale, gpointer self) {
        Window* w = static_cast<Window*>(self);
        w->set_zoom(static_cast<int>(std::lround(w->pinch_zoom_ * scale)));
    }), this);
    gtk_widget_add_controller(area_, GTK_EVENT_CONTROLLER(pinch));

    GtkEventController* motion_controller = gtk_event_controller_motion_new();
    g_signal_connect(motion_controller, "motion",
                     G_CALLBACK(+[](GtkEventControllerMotion*, double x, double y, gpointer self) {
                         static_cast<Window*>(self)->motion(x, y);
                     }), this);
    gtk_widget_add_controller(area_, motion_controller);

    GtkEventController* scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll",
                     G_CALLBACK(+[](GtkEventControllerScroll* c, double dx, double dy, gpointer self) -> gboolean {
                         return static_cast<Window*>(self)->wheel(c, dx, dy);
                     }), this);
    gtk_widget_add_controller(area_, scroll);

    GtkEventController* keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed",
                     G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint, GdkModifierType state,
                                    gpointer self) -> gboolean {
                         return static_cast<Window*>(self)->key(keyval, state);
                     }), this);
    gtk_widget_add_controller(area_, keys);

    GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(drop, "drop", G_CALLBACK(+[](GtkDropTarget*, const GValue* value, double, double,
                                                  gpointer self) -> gboolean {
        Window* w = static_cast<Window*>(self);
        GSList* files = gdk_file_list_get_files(static_cast<GdkFileList*>(g_value_get_boxed(value)));
        bool first = true;
        for (GSList* l = files; l; l = l->next) {
            char* path = g_file_get_path(G_FILE(l->data));
            if (path) {
                if (first) w->open(path);
                else create(w->app_, path);
                first = false;
                g_free(path);
            }
        }
        g_slist_free(files);
        return !first;
    }), this);
    gtk_widget_add_controller(GTK_WIDGET(window_), GTK_EVENT_CONTROLLER(drop));

    // Find bar.
    find_entry_ = gtk_search_entry_new();
    gtk_widget_set_hexpand(find_entry_, TRUE);
    g_signal_connect(find_entry_, "search-changed", G_CALLBACK(+[](GtkSearchEntry*, gpointer self) {
        static_cast<Window*>(self)->find_again(true, true);
    }), this);
    g_signal_connect(find_entry_, "activate", G_CALLBACK(+[](GtkSearchEntry*, gpointer self) {
        static_cast<Window*>(self)->find_again(true);
    }), this);
    g_signal_connect(find_entry_, "stop-search", G_CALLBACK(+[](GtkSearchEntry*, gpointer self) {
        static_cast<Window*>(self)->hide_find();
    }), this);
    find_case_ = gtk_check_button_new_with_label("Match case");
    find_word_ = gtk_check_button_new_with_label("Whole word");
    find_status_ = gtk_label_new("");
    GtkWidget* previous = gtk_button_new_from_icon_name("go-up-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(previous), "win.find-previous");
    GtkWidget* next = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(next), "win.find-next");
    GtkWidget* close = gtk_button_new_from_icon_name("window-close-symbolic");
    g_signal_connect_swapped(close, "clicked", G_CALLBACK(+[](gpointer self) {
        static_cast<Window*>(self)->hide_find();
    }), this);
    find_bar_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(find_bar_, 8);
    gtk_widget_set_margin_end(find_bar_, 8);
    gtk_widget_set_margin_top(find_bar_, 4);
    gtk_widget_set_margin_bottom(find_bar_, 4);
    for (GtkWidget* w : {find_entry_, find_status_, previous, next, find_case_, find_word_, close})
        gtk_box_append(GTK_BOX(find_bar_), w);
    gtk_widget_set_visible(find_bar_, FALSE);

    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(row), toc_revealer_);
    gtk_box_append(GTK_BOX(row), area_);
    gtk_box_append(GTK_BOX(row), bar);
    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(column), find_bar_);
    gtk_box_append(GTK_BOX(column), row);
    gtk_window_set_child(window_, column);
    gtk_widget_grab_focus(area_);

    apply_theme();
    rebuild_recent_menu();
}

void Window::install_actions(GtkApplication* app) {
    static const struct { const char* action; const char* keys[3]; } accels[] = {
        {"win.new-window", {"<Control>n", nullptr}},
        {"win.open", {"<Control>o", nullptr}},
        {"win.reload", {"F5", "<Control>r", nullptr}},
        {"win.print", {"<Control>p", nullptr}},
        {"win.close", {"<Control>w", nullptr}},
        {"win.find", {"<Control>f", nullptr}},
        {"win.find-next", {"F3", "<Control>g", nullptr}},
        {"win.find-previous", {"<Shift>F3", "<Control><Shift>g", nullptr}},
        {"win.contents", {"<Control><Shift>o", nullptr}},
        {"win.zoom-in", {"<Control>plus", "<Control>equal", nullptr}},
        {"win.zoom-out", {"<Control>minus", nullptr}},
        {"win.zoom-reset", {"<Control>0", nullptr}},
        {"win.back", {"<Alt>Left", nullptr}},
        {"win.forward", {"<Alt>Right", nullptr}},
        {"win.next-heading", {"<Control>Down", nullptr}},
        {"win.previous-heading", {"<Control>Up", nullptr}},
        {"win.shortcuts", {"F1", nullptr}},
    };
    for (const auto& a : accels) gtk_application_set_accels_for_action(app, a.action, a.keys);
}

void Window::refresh_all(GtkApplication* app) {
    const char* themes[] = {"system", "light", "dark"};
    for (GList* l = gtk_application_get_windows(app); l; l = l->next) {
        Window* w = of(GTK_WINDOW(l->data));
        if (!w) continue;
        if (GAction* a = g_action_map_lookup_action(G_ACTION_MAP(w->window_), "theme"))
            g_simple_action_set_state(G_SIMPLE_ACTION(a),
                                      g_variant_new_string(themes[std::clamp(settings().get("Theme", 0), 0, 2)]));
        w->apply_theme();
        w->rebuild_recent_menu();
    }
}

void Window::apply_theme() {
    const int chosen = settings().get("Theme", kThemeSystem);
    const bool dark = chosen == kThemeDark || (chosen == kThemeSystem && system_uses_dark());
    g_object_set(gtk_widget_get_settings(GTK_WIDGET(window_)), "gtk-application-prefer-dark-theme",
                 dark ? TRUE : FALSE, nullptr);
    set_crash_context(gtk_widget_get_scale_factor(GTK_WIDGET(window_)), dark);
    const double at = position();
    view_.set_dark(dark);
    if (view_.has_document() && gtk_widget_get_width(area_) > 0) restore_position(at);
    redraw();
}

void Window::rebuild_recent_menu() {
    g_menu_remove_all(recent_menu_);
    const std::vector<std::string> list = settings().recent();
    GMenu* files = g_menu_new();
    for (const std::string& p : list) {
        char* shown = g_filename_display_name(p.c_str());
        std::string label = shown;
        g_free(shown);
        // Long paths keep the start and the file name.
        if (g_utf8_strlen(label.c_str(), -1) > 64) label = "…/" + display_name(p);
        std::string escaped;
        for (char c : label) {
            escaped += c;
            if (c == '_') escaped += '_';  // not a mnemonic
        }
        GMenuItem* item = g_menu_item_new(escaped.c_str(), nullptr);
        g_menu_item_set_action_and_target_value(item, "win.open-recent", g_variant_new_string(p.c_str()));
        g_menu_append_item(files, item);
        g_object_unref(item);
    }
    if (list.empty()) g_menu_append(files, "(none)", "win.none");
    g_menu_append_section(recent_menu_, nullptr, G_MENU_MODEL(files));
    g_object_unref(files);
    GMenu* clear = g_menu_new();
    g_menu_append(clear, "Clear List", "win.clear-recent");
    g_menu_append_section(recent_menu_, nullptr, G_MENU_MODEL(clear));
    g_object_unref(clear);
}

// ---- Opening ----

bool Window::open(const std::string& path) { return load(path, OpenMode::User); }

bool Window::load(const std::string& path_in, OpenMode mode) {
    char* full = g_canonicalize_filename(path_in.c_str(), nullptr);
    const std::string path = full;
    g_free(full);
    const bool had_document = view_.has_document();
    const Visit here = {path_, position()};
    const double keep = position();

    gint64 time = 0, size = 0;
    stamp_of(path, &time, &size);
    readmd::Document doc;
    std::string error;
    if (!load_document(path, doc, error)) {
        if (mode != OpenMode::Reload) {
            char* shown = g_filename_display_name(path.c_str());
            message(std::string("Could not open\n") + shown + "\n\n" + error);
            g_free(shown);
            if (!g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) {
                settings().remove_recent(path);
                refresh_all(app_);
            }
        }
        return false;
    }
    const bool same = path == path_;
    path_ = path;
    stamp_time_ = time;
    stamp_size_ = size;
    view_.set_document(std::move(doc), dir_of(path));
    gtk_window_set_title(window_, (display_name(path) + " - ReadMD").c_str());

    if (monitor_) g_object_unref(monitor_);
    GFile* file = g_file_new_for_path(path.c_str());
    monitor_ = g_file_monitor_file(file, G_FILE_MONITOR_WATCH_MOVES, nullptr, nullptr);
    g_object_unref(file);
    if (monitor_)
        g_signal_connect(monitor_, "changed", G_CALLBACK(+[](GFileMonitor*, GFile*, GFile*, GFileMonitorEvent,
                                                              gpointer self) {
            Window* w = static_cast<Window*>(self);
            // Editors often write a file in steps.
            if (w->reload_timer_) g_source_remove(w->reload_timer_);
            w->reload_timer_ = g_timeout_add(300, +[](gpointer p) -> gboolean {
                static_cast<Window*>(p)->reload_timer_ = 0;
                static_cast<Window*>(p)->file_changed();
                return G_SOURCE_REMOVE;
            }, w);
        }), this);

    if (had_document && !same && (mode == OpenMode::User || mode == OpenMode::Link)) {
        back_.push_back(here);
        if (static_cast<int>(back_.size()) > kMaxHistory) back_.erase(back_.begin());
        forward_.clear();
    }
    if (mode == OpenMode::User) {
        settings().add_recent(path);
        refresh_all(app_);
    }
    stop_glide();
    scroll_ = 0;
    update_toc_visibility();
    relayout_if_needed();
    if (mode == OpenMode::Reload) restore_position(keep);
    else scroll_ = view_.realize(0, view_height());
    sync_toc();
    update_scrollbar();
    redraw();
    return true;
}

void Window::file_changed() {
    gint64 time = 0, size = 0;
    if (path_.empty() || !stamp_of(path_, &time, &size)) return;  // a save in progress
    if (time == stamp_time_ && size == stamp_size_) return;
    load(path_, OpenMode::Reload);
}

void Window::message(const std::string& text) {
    GtkAlertDialog* dialog = gtk_alert_dialog_new("%s", text.c_str());
    gtk_alert_dialog_show(dialog, window_);
    g_object_unref(dialog);
}

// ---- Scrolling and zoom ----

double Window::view_width() const { return std::max(1, gtk_widget_get_width(area_)) / zoom_; }
double Window::view_height() const { return std::max(1, gtk_widget_get_height(area_)) / zoom_; }

void Window::redraw() { gtk_widget_queue_draw(area_); }

void Window::relayout_if_needed() {
    if (view_.has_document() && gtk_widget_get_width(area_) > 0 && view_.needs_layout(view_width()))
        view_.layout(view_width());
}

void Window::update_scrollbar() {
    updating_scrollbar_ = true;
    const double page = view_height();
    const double upper = view_.has_document() ? std::max(view_.content_height(), page) : page;
    gtk_adjustment_configure(adjustment_, scroll_, 0, upper, kLineStep * 2, std::max(kLineStep, page - 2 * kLineStep),
                             page);
    updating_scrollbar_ = false;
}

void Window::move_to(double y) {
    if (!view_.has_document()) return;
    relayout_if_needed();
    const double max_scroll = std::max(0.0, view_.content_height() - view_height());
    y = std::clamp(y, 0.0, max_scroll);
    scroll_ = view_.realize(y, view_height());
    sync_toc();
    update_scrollbar();
    redraw();
}

// A jump: contents, links, Find, Home, End and the scrollbar.
void Window::scroll_to(double y) {
    stop_glide();
    move_to(y);
}

// Scrolls towards the target over a few frames. The distance left is kept, not
// the target: a big file's positions shift as its blocks are measured.
void Window::glide_by(double d) {
    if (!animations_on(area_)) {
        move_to(scroll_ + d);
        return;
    }
    if ((d < 0) != (glide_left_ < 0)) glide_left_ = 0;  // turned round
    glide_left_ += d;
    if (glide_id_) return;
    glide_time_ = g_get_monotonic_time() - 16000;
    glide_id_ = gtk_widget_add_tick_callback(area_, +[](GtkWidget*, GdkFrameClock*, gpointer self) -> gboolean {
        Window* w = static_cast<Window*>(self);
        const gint64 now = g_get_monotonic_time();
        const double share = 1.0 - std::exp(-(now - w->glide_time_) / 1000.0 / kGlideMs);
        w->glide_time_ = now;
        const double step = std::abs(w->glide_left_) < 1.0 ? w->glide_left_ : w->glide_left_ * share;
        const double before = w->scroll_;
        w->move_to(w->scroll_ + step);
        w->glide_left_ -= step;
        if (w->scroll_ == before || w->glide_left_ == 0) {
            w->glide_left_ = 0;
            w->glide_id_ = 0;
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }, this, nullptr);
}

void Window::stop_glide() {
    glide_left_ = 0;
    if (!glide_id_) return;
    gtk_widget_remove_tick_callback(area_, glide_id_);
    glide_id_ = 0;
}

void Window::restore_position(double position) {
    stop_glide();
    if (!view_.has_document()) return;
    relayout_if_needed();
    scroll_ = view_.realize(view_.scroll_for_position(position), view_height());
    sync_toc();
    update_scrollbar();
    redraw();
}

void Window::set_zoom(int percent) {
    percent = std::clamp(percent, kZoomMin, kZoomMax);
    if (percent != static_cast<int>(std::lround(zoom_ * 100))) {
        const double at = position();
        zoom_ = percent / 100.0;
        view_.invalidate_layout();
        restore_position(at);
        settings().set("Zoom", percent);
    }
    // The percentage shows for a moment after every change.
    if (badge_timer_) g_source_remove(badge_timer_);
    badge_timer_ = g_timeout_add(1500, +[](gpointer self) -> gboolean {
        static_cast<Window*>(self)->badge_timer_ = 0;
        static_cast<Window*>(self)->redraw();
        return G_SOURCE_REMOVE;
    }, this);
    redraw();
}

void Window::step_zoom(int direction) {
    const int current = static_cast<int>(std::lround(zoom_ * 100));
    int next = current;
    if (direction > 0) {
        for (int z : kZoomSteps)
            if (z > current) { next = z; break; }
    } else if (direction < 0) {
        for (int z : kZoomSteps)
            if (z < current) next = z;
    } else {
        next = 100;
    }
    set_zoom(next);
}

// ---- Drawing ----

void Window::draw(cairo_t* cr, int width, int height) {
    const bool dark = view_.dark();
    set_color(cr, theme::kBackground, dark);
    cairo_paint(cr);
    if (!view_.has_document()) {
        PangoLayout* hint = gtk_widget_create_pango_layout(area_, "Open a Markdown file with Open (Ctrl+O).");
        int w = 0, h = 0;
        pango_layout_get_pixel_size(hint, &w, &h);
        set_color(cr, theme::kMuted, dark);
        cairo_move_to(cr, (width - w) / 2.0, (height - h) / 2.0);
        pango_cairo_show_layout(cr, hint);
        g_object_unref(hint);
        return;
    }
    relayout_if_needed();
    scroll_ = view_.realize(scroll_, view_height());
    cairo_save(cr);
    cairo_scale(cr, zoom_, zoom_);
    view_.paint(cr, scroll_, view_width(), view_height());
    cairo_restore(cr);
    if (badge_timer_) {
        const std::string text = std::to_string(std::lround(zoom_ * 100)) + "%";
        PangoLayout* label = gtk_widget_create_pango_layout(area_, text.c_str());
        int w = 0, h = 0;
        pango_layout_get_pixel_size(label, &w, &h);
        const double x = width - 16 - w - 24, y = height - 16 - h - 12;
        set_color(cr, theme::kSidebar, dark);
        cairo_rectangle(cr, x, y, w + 24, h + 12);
        cairo_fill_preserve(cr);
        set_color(cr, theme::kRule, dark);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
        set_color(cr, theme::kText, dark);
        cairo_move_to(cr, x + 12, y + 6);
        pango_cairo_show_layout(cr, label);
        g_object_unref(label);
    }
}

void Window::to_document(double x, double y, double* dx, double* dy) const {
    *dx = x / zoom_;
    *dy = y / zoom_ + scroll_;
}

// ---- Mouse, touch and keyboard ----

void Window::press(GtkGestureClick* gesture, int presses, double x, double y) {
    gtk_widget_grab_focus(area_);
    const guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
    if (button == 3) {
        context_menu(x, y);
        return;
    }
    if (button != 1) return;
    double dx = 0, dy = 0;
    to_document(x, y, &dx, &dy);
    pressed_ = true;
    selecting_ = false;
    press_x_ = x;
    press_y_ = y;
    const GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
    if (presses == 2) {
        view_.select_word(view_.hit_test(dx, dy, true));
        selecting_ = true;
        pressed_ = false;
    } else if (presses >= 3) {
        view_.select_paragraph(view_.hit_test(dx, dy, true));
        selecting_ = true;
        pressed_ = false;
    } else {
        const TextPos at = view_.hit_test(dx, dy);
        if ((state & GDK_SHIFT_MASK) && view_.anchor().valid()) {
            view_.set_selection(view_.anchor(), at);
            selecting_ = true;
        } else {
            view_.set_selection(at, at);
        }
    }
    redraw();
}

void Window::drag_to(double x, double y) {
    selecting_ = true;
    if (y < 0) move_to(scroll_ - kLineStep);
    else if (y > gtk_widget_get_height(area_)) move_to(scroll_ + kLineStep);
    double dx = 0, dy = 0;
    to_document(x, y, &dx, &dy);
    view_.set_selection(view_.anchor(), view_.hit_test(dx, dy));
    redraw();
}

void Window::release(GtkGestureClick* gesture, int presses, double x, double y) {
    const guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
    if (button == 8 || button == 9) {  // the mouse's back and forward buttons
        go_history(button == 8);
        return;
    }
    const bool was_pressed = pressed_;
    pressed_ = false;
    double dx = 0, dy = 0;
    to_document(x, y, &dx, &dy);
    std::string href;
    const GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
    if (button == 2) {
        if (view_.link_at(dx, dy, &href)) activate_link(href, true);
        return;
    }
    if (button != 1 || !was_pressed || selecting_ || presses != 1) return;
    if (std::hypot(x - press_x_, y - press_y_) < 4 && view_.link_at(dx, dy, &href))
        activate_link(href, (state & GDK_CONTROL_MASK) != 0);
}

void Window::motion(double x, double y) {
    double dx = 0, dy = 0;
    to_document(x, y, &dx, &dy);
    const char* cursor = view_.link_at(dx, dy, nullptr) ? "pointer" : view_.over_text(dx, dy) ? "text" : "default";
    gtk_widget_set_cursor_from_name(area_, cursor);
}

bool Window::wheel(GtkEventControllerScroll* controller, double, double dy) {
    const GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller));
    const bool touchpad = gtk_event_controller_scroll_get_unit(controller) == GDK_SCROLL_UNIT_SURFACE;
    if (state & GDK_CONTROL_MASK) {
        if (dy < 0) step_zoom(1);
        if (dy > 0) step_zoom(-1);
        return true;
    }
    if (touchpad) {  // by exactly what arrived
        stop_glide();
        move_to(scroll_ + dy / zoom_);
    } else {
        glide_by(dy * 3 * kLineStep / zoom_);
    }
    return true;
}

bool Window::key(guint keyval, GdkModifierType state) {
    // Copy and Select All belong to the document only while it has the focus,
    // so they are not application shortcuts: the find box keeps its own.
    if ((state & GDK_CONTROL_MASK) && !(state & GDK_ALT_MASK)) {
        const guint lower = gdk_keyval_to_lower(keyval);
        if (lower == GDK_KEY_c || keyval == GDK_KEY_Insert) {
            copy_selection();
            return true;
        }
        if (lower == GDK_KEY_a) {
            view_.select_all();
            redraw();
            return true;
        }
        return false;
    }
    if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK)) return false;
    const double page = std::max(kLineStep, view_height() - 2 * kLineStep);
    switch (keyval) {
    case GDK_KEY_Up: glide_by(-kLineStep * 2); return true;
    case GDK_KEY_Down: glide_by(kLineStep * 2); return true;
    case GDK_KEY_Page_Up: glide_by(-page); return true;
    case GDK_KEY_Page_Down: glide_by(page); return true;
    case GDK_KEY_space: glide_by((state & GDK_SHIFT_MASK) ? -page : page); return true;
    case GDK_KEY_Home: scroll_to(0); return true;
    case GDK_KEY_End: scroll_to(view_.content_height()); return true;
    case GDK_KEY_BackSpace: go_history(true); return true;
    case GDK_KEY_Escape:
        if (gtk_widget_get_visible(find_bar_)) hide_find();
        view_.clear_selection();
        redraw();
        return true;
    }
    return false;
}

void Window::context_menu(double x, double y) {
    double dx = 0, dy = 0;
    to_document(x, y, &dx, &dy);
    context_href_.clear();
    GMenu* menu = g_menu_new();
    auto section = [&]() {
        GMenu* s = g_menu_new();
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(s));
        g_object_unref(s);
        return s;
    };
    if (view_.link_at(dx, dy, &context_href_) && context_href_.rfind("readmd:", 0) != 0) {
        GMenu* link = section();
        g_menu_append(link, "Open Link", "win.open-link");
        g_menu_append(link, "Open Link in New Window", "win.open-link-window");
        g_menu_append(link, "Copy Link Address", "win.copy-link");
    }
    GMenu* edit = section();
    if (!back_.empty()) g_menu_append(edit, "Back", "win.back");
    g_menu_append(edit, "Copy", "win.copy");
    g_menu_append(edit, "Select All", "win.select-all");
    GMenu* more = section();
    g_menu_append(more, "Find…", "win.find");
    g_menu_append(more, "Find Next", "win.find-next");
    g_menu_append(more, "Reload", "win.reload");
    if (popover_) gtk_widget_unparent(popover_);
    popover_ = gtk_popover_menu_new_from_model_full(G_MENU_MODEL(menu), GTK_POPOVER_MENU_NESTED);
    g_object_unref(menu);
    gtk_widget_set_parent(popover_, area_);
    gtk_popover_set_has_arrow(GTK_POPOVER(popover_), FALSE);
    const GdkRectangle at = {static_cast<int>(x), static_cast<int>(y), 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(popover_), &at);
    gtk_popover_popup(GTK_POPOVER(popover_));
    // A drawing area never sizes its popups again, and the first measure is
    // taken before the menu has its style, so present it once more.
    g_idle_add_full(G_PRIORITY_LOW, +[](gpointer p) -> gboolean {
        if (gtk_widget_get_visible(GTK_WIDGET(p))) {
            gtk_widget_queue_resize(GTK_WIDGET(p));
            gtk_popover_present(GTK_POPOVER(p));
        }
        return G_SOURCE_REMOVE;
    }, g_object_ref(popover_), g_object_unref);
}

// ---- Links, history, headings ----

void Window::scroll_to_anchor(const std::string& fragment) {
    relayout_if_needed();
    const double y = view_.heading_y(percent_decode(fragment));
    if (y >= 0) scroll_to(y - 12);
}

// Web and mail links open in the default browser or mail app. Relative links to
// Markdown files open in ReadMD. Nothing else is launched.
void Window::activate_link(const std::string& href, bool new_window) {
    if (href.empty()) return;
    if (href.compare(0, 12, "readmd:fold:") == 0) {  // a <details> summary line
        const double at = position();
        view_.toggle_fold(std::atoi(href.c_str() + 12));
        sync_toc();
        restore_position(at);
        return;
    }
    if (href[0] == '#') {
        if (new_window) {
            create(app_, path_, href.substr(1));
            return;
        }
        push_history();
        scroll_to_anchor(href.substr(1));
        return;
    }
    const std::string scheme = url_scheme(href);
    if (scheme == "http" || scheme == "https" || scheme == "mailto") {
        GtkUriLauncher* launcher = gtk_uri_launcher_new(href.c_str());
        gtk_uri_launcher_launch(launcher, window_, nullptr, nullptr, nullptr);
        g_object_unref(launcher);
        return;
    }
    if (!scheme.empty()) {
        message("ReadMD doesn't open \"" + scheme + ":\" links.");
        return;
    }
    std::string target = href, fragment;
    const std::size_t hash = target.find('#');
    if (hash != std::string::npos) {
        fragment = target.substr(hash + 1);
        target.resize(hash);
    }
    const std::size_t query = target.find('?');
    if (query != std::string::npos) target.resize(query);
    char* full = g_canonicalize_filename(percent_decode(target).c_str(), dir_of(path_).c_str());
    const std::string path = full;
    g_free(full);
    if (!is_markdown_path(path)) {
        message("ReadMD only follows links to Markdown files.\n\n" + href);
        return;
    }
    if (new_window) {
        create(app_, path, fragment);
        return;
    }
    if (path == path_) push_history();
    else if (!load(path, OpenMode::Link)) return;
    if (!fragment.empty()) scroll_to_anchor(fragment);
}

void Window::push_history() {
    if (!view_.has_document()) return;
    back_.push_back({path_, position()});
    if (static_cast<int>(back_.size()) > kMaxHistory) back_.erase(back_.begin());
    forward_.clear();
}

void Window::go_history(bool back) {
    std::vector<Visit>& from = back ? back_ : forward_;
    std::vector<Visit>& to = back ? forward_ : back_;
    if (from.empty()) return;
    const Visit v = from.back();
    const Visit here = {path_, position()};
    if (v.path != path_ && !load(v.path, OpenMode::History)) {
        from.pop_back();  // the file is gone; drop it
        return;
    }
    from.pop_back();
    to.push_back(here);
    restore_position(v.position);
}

void Window::jump_heading(bool next) {
    relayout_if_needed();
    constexpr double kAbove = 12;
    const int count = static_cast<int>(view_.headings().size());
    int low = 0, high = count;
    while (low < high) {
        const int mid = (low + high) / 2;
        if (view_.heading_top(mid) - kAbove > scroll_ + (next ? 1 : -1)) high = mid;
        else low = mid + 1;
    }
    if (next) {
        if (low < count) scroll_to(view_.measure_heading(low) - kAbove);
    } else {
        scroll_to(low > 0 ? view_.measure_heading(low - 1) - kAbove : 0);
    }
}

// ---- Copy and find ----

void Window::copy_text(const std::string& text) {
    if (!text.empty()) gdk_clipboard_set_text(gtk_widget_get_clipboard(area_), text.c_str());
}

void Window::copy_selection() { copy_text(view_.selected_text()); }

void Window::show_find() {
    if (!view_.has_document()) return;
    gtk_widget_set_visible(find_bar_, TRUE);
    gtk_widget_grab_focus(find_entry_);
    gtk_editable_select_region(GTK_EDITABLE(find_entry_), 0, -1);
}

void Window::hide_find() {
    gtk_widget_set_visible(find_bar_, FALSE);
    gtk_widget_grab_focus(area_);
}

void Window::find_again(bool forward, bool from_current) {
    needle_ = gtk_editable_get_text(GTK_EDITABLE(find_entry_));
    if (needle_.empty()) {
        gtk_label_set_text(GTK_LABEL(find_status_), "");
        return;
    }
    relayout_if_needed();
    // While typing, search again from where the current match starts.
    if (from_current && view_.has_selection()) view_.set_selection(view_.anchor(), view_.anchor());
    const bool found = view_.find(needle_, forward, gtk_check_button_get_active(GTK_CHECK_BUTTON(find_case_)),
                                  gtk_check_button_get_active(GTK_CHECK_BUTTON(find_word_)), view_.unit_at(scroll_));
    gtk_label_set_text(GTK_LABEL(find_status_), found ? "" : "No matches");
    if (!found) return;
    double top = 0, bottom = 0;
    TextPos at = view_.anchor();
    if (view_.position_extent(at, &top, &bottom) && (top < scroll_ || bottom > scroll_ + view_height()))
        scroll_to(top - view_height() / 3);
    else
        redraw();
}

// ---- Contents ----

void Window::update_toc_visibility() {
    int width = gtk_widget_get_width(GTK_WIDGET(window_));
    if (width <= 0) gtk_window_get_default_size(window_, &width, nullptr);
    gtk_widget_set_visible(toc_revealer_, toc_on_ && view_.has_document() && width >= kTocMinWindow);
}

void Window::sync_toc() {
    if (toc_generation_ != view_.generation()) {
        toc_generation_ = view_.generation();
        std::vector<std::string> entries;
        for (std::size_t i = 0; i < view_.headings().size(); ++i) {
            const int level = view_.headings()[i].level;
            if (level > 4) continue;
            std::string text = view_.heading_text(static_cast<int>(i));
            if (text.empty()) text = "(untitled)";
            entries.push_back(std::to_string(level) + " " + text);
        }
        std::vector<const char*> raw;
        for (const std::string& e : entries) raw.push_back(e.c_str());
        raw.push_back(nullptr);
        gtk_string_list_splice(toc_model_, 0, g_list_model_get_n_items(G_LIST_MODEL(toc_model_)), raw.data());
    }
    if (!toc_on_) return;
    // The section being read: the last heading above the top of the view.
    const auto& hs = view_.headings();
    const bool at_bottom = scroll_ > 0 && scroll_ >= view_.content_height() - view_height() - 1;
    int current = -1, entry = 0;
    for (std::size_t i = 0; i < hs.size(); ++i) {
        if (hs[i].level > 4) continue;
        if (!at_bottom && view_.heading_top(static_cast<int>(i)) > scroll_ + 16) break;
        current = entry++;
    }
    const guint wanted = current < 0 ? GTK_INVALID_LIST_POSITION : static_cast<guint>(current);
    if (gtk_single_selection_get_selected(toc_selection_) == wanted) return;
    gtk_single_selection_set_selected(toc_selection_, wanted);
    if (current >= 0 && gtk_widget_get_mapped(toc_list_))
        gtk_list_view_scroll_to(GTK_LIST_VIEW(toc_list_), wanted, GTK_LIST_SCROLL_NONE, nullptr);
}

void Window::toggle_toc(bool on) {
    toc_on_ = on;
    settings().set("TableOfContents", on ? 1 : 0);
    update_toc_visibility();
    if (on && view_.has_document() && !gtk_widget_get_visible(toc_revealer_))
        message("The window is too narrow for the table of contents. Make it wider to see it.");
    sync_toc();
    redraw();
}

// ---- Dialogs ----

void Window::show_open_dialog() {
    GtkFileDialog* dialog = gtk_file_dialog_new();
    GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    auto add = [&](const char* name, std::initializer_list<const char*> patterns) {
        GtkFileFilter* f = gtk_file_filter_new();
        gtk_file_filter_set_name(f, name);
        for (const char* p : patterns) gtk_file_filter_add_pattern(f, p);
        g_list_store_append(filters, f);
        g_object_unref(f);
    };
    add("Markdown files", {"*.md", "*.markdown", "*.mdown", "*.mkd", "*.mkdn", "*.MD"});
    add("Text and log files", {"*.txt", "*.log"});
    add("All files", {"*"});
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
    g_object_unref(filters);
    gtk_file_dialog_open_multiple(
        dialog, window_, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            GtkWindow* parent = GTK_WINDOW(data);
            GListModel* files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(source), result, nullptr);
            Window* w = of(parent);
            if (files && w) {
                // The first file opens here, each of the others in its own window.
                for (guint i = 0; i < g_list_model_get_n_items(files); ++i) {
                    GFile* file = G_FILE(g_list_model_get_item(files, i));
                    if (char* path = g_file_get_path(file)) {
                        if (i == 0) w->open(path);
                        else create(w->app_, path);
                        g_free(path);
                    }
                    g_object_unref(file);
                }
            }
            if (files) g_object_unref(files);
            g_object_unref(parent);
        },
        g_object_ref(window_));
    g_object_unref(dialog);
}

void Window::show_shortcuts() {
    message(
        "Keyboard shortcuts\n\n"
        "Ctrl+O  Open files (each extra file gets its own window)\n"
        "Ctrl+N  New window\nCtrl+W  Close window\nF5, Ctrl+R  Reload\nCtrl+P  Print / PDF\n\n"
        "Ctrl+C  Copy\nCtrl+A  Select all\nCtrl+F  Find\nF3, Shift+F3  Find next, previous\n\n"
        "Ctrl+Shift+O  Table of contents\nCtrl+Plus, Ctrl+Minus  Zoom in, out (also Ctrl+wheel)\n"
        "Ctrl+0  Reset zoom\n\n"
        "Alt+Left, Backspace  Back\nAlt+Right  Forward\nMiddle-click, Ctrl+click  Open a link in a new window\n"
        "Ctrl+Down, Ctrl+Up  Next, previous heading\nUp, Down, Space, PgUp, PgDn  Scroll\n"
        "Home, End  Top, bottom\nEsc  Clear the selection\n\nTouch: drag to scroll, pinch to zoom.");
}

void Window::show_about() {
    gtk_show_about_dialog(window_, "program-name", "ReadMD", "version", READMD_VERSION, "logo-icon-name",
                          "org.readmd.ReadMD", "comments", "A free, open-source Markdown reader.", "website",
                          "https://readmd.org", "license-type", GTK_LICENSE_GPL_3_0, nullptr);
}

void Window::make_default_app() {
    // A snap is sandboxed and may not change which app opens a file type.
    if (g_getenv("SNAP")) {
        message("In Files, right-click a .md file, choose Open With and pick ReadMD.");
        return;
    }
    GDesktopAppInfo* info = g_desktop_app_info_new(kDesktopId);
    if (!info) {
        message("Install ReadMD first: the system does not know about this copy of it.");
        return;
    }
    GError* error = nullptr;
    for (const char* type : {"text/markdown", "text/x-markdown"})
        if (!error) g_app_info_set_as_default_for_type(G_APP_INFO(info), type, &error);
    message(error ? std::string("Could not set it: ") + error->message : "ReadMD opens your .md files.");
    g_clear_error(&error);
    g_object_unref(info);
}

// ---- Commands ----

void Window::action(GSimpleAction* action, GVariant* parameter, gpointer self) {
    Window* w = static_cast<Window*>(self);
    const std::string name = g_action_get_name(G_ACTION(action));
    if (name == "new-window") create(w->app_);
    else if (name == "open") w->show_open_dialog();
    else if (name == "open-recent") w->open(g_variant_get_string(parameter, nullptr));
    else if (name == "clear-recent") { settings().clear_recent(); refresh_all(w->app_); }
    else if (name == "reload") { if (!w->path_.empty()) w->load(w->path_, OpenMode::Reload); }
    else if (name == "page-setup") page_setup(w->window_);
    else if (name == "print") { if (w->view_.has_document()) print_document(w->window_, w->view_, display_name(w->path_)); }
    else if (name == "set-default") w->make_default_app();
    else if (name == "close") gtk_window_close(w->window_);
    else if (name == "copy") w->copy_selection();
    else if (name == "select-all") { w->view_.select_all(); w->redraw(); }
    else if (name == "find") w->show_find();
    else if (name == "find-next" || name == "find-previous") {
        if (w->needle_.empty()) w->show_find();
        else w->find_again(name == "find-next");
    }
    else if (name == "zoom-in") w->step_zoom(1);
    else if (name == "zoom-out") w->step_zoom(-1);
    else if (name == "zoom-reset") w->step_zoom(0);
    else if (name == "back") w->go_history(true);
    else if (name == "forward") w->go_history(false);
    else if (name == "next-heading") w->jump_heading(true);
    else if (name == "previous-heading") w->jump_heading(false);
    else if (name == "top") w->scroll_to(0);
    else if (name == "bottom") w->scroll_to(w->view_.content_height());
    else if (name == "shortcuts") w->show_shortcuts();
    else if (name == "feedback") send_feedback(w->window_);
    else if (name == "problem") report_problem(w->window_);
    else if (name == "about") w->show_about();
    else if (name == "open-link") w->activate_link(w->context_href_, false);
    else if (name == "open-link-window") w->activate_link(w->context_href_, true);
    else if (name == "copy-link") w->copy_text(w->context_href_);
}

}  // namespace readmd_linux
