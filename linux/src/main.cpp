// ReadMD for Linux: start-up and the command line.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include <fontconfig/fontconfig.h>
#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "document_file.h"
#include "feedback.h"
#include "print.h"
#include "readmd/theme.h"
#include "settings.h"
#include "view.h"
#include "window.h"

namespace {

using namespace readmd_linux;

// ReadMD draws documents in Red Hat Text and Red Hat Mono, which it brings
// with it: installed beside the program, or in the source tree when built.
void add_fonts() {
    char* exe = g_file_read_link("/proc/self/exe", nullptr);
    if (exe) {
        char* bin = g_path_get_dirname(exe);
        char* installed = g_build_filename(bin, "..", "share", "readmd", "fonts", nullptr);
        const char* folder = g_file_test(installed, G_FILE_TEST_IS_DIR) ? installed : READMD_SOURCE_FONTS;
        FcConfigAppFontAddDir(nullptr, reinterpret_cast<const FcChar8*>(folder));
        g_free(installed);
        g_free(bin);
        g_free(exe);
    }
}

bool load_view(const char* path, DocumentView& view) {
    readmd::Document doc;
    std::string error;
    char* full = g_canonicalize_filename(path, nullptr);
    char* dir = g_path_get_dirname(full);
    const bool ok = load_document(full, doc, error);
    if (ok) view.set_document(std::move(doc), dir);
    else std::fprintf(stderr, "%s\n", error.c_str());
    g_free(dir);
    g_free(full);
    return ok;
}

// --render FILE OUT.png: the whole page (up to 8000 px tall), for tests.
int render(const char* path, const char* out, bool dark) {
    DocumentView view;
    view.set_dark(dark);
    if (!load_view(path, view)) return 1;
    const int width = 900;
    view.layout(width);
    view.realize(0, 8000);
    const int height = static_cast<int>(std::min(8000.0, std::max(1.0, view.content_height())));
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
    cairo_t* cr = cairo_create(surface);
    set_color(cr, readmd::theme::kBackground, dark);
    cairo_paint(cr);
    view.paint(cr, 0, width, height);
    const bool ok = cairo_surface_write_to_png(surface, out) == CAIRO_STATUS_SUCCESS;
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return ok ? 0 : 1;
}

// Asked once, on the first start where another app (or none) opens .md files.
void offer_default_app(Window* window) {
    // A snap may not make itself the default, so it does not ask.
    if (g_getenv("SNAP") || settings().get("AskedDefault", 0)) return;
    GDesktopAppInfo* ours = g_desktop_app_info_new("org.readmd.ReadMD.desktop");
    if (!ours) return;  // not installed
    GAppInfo* current = g_app_info_get_default_for_type("text/markdown", FALSE);
    const bool already = current && g_strcmp0(g_app_info_get_id(current), "org.readmd.ReadMD.desktop") == 0;
    if (current) g_object_unref(current);
    g_object_unref(ours);
    if (already) return;
    settings().set("AskedDefault", 1);  // before asking, so it is asked once
    GtkAlertDialog* dialog = gtk_alert_dialog_new("Open .md files with ReadMD?");
    gtk_alert_dialog_set_detail(dialog, "You can also do this later from the menu.");
    const char* buttons[] = {"No", "Yes", nullptr};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 1);
    gtk_alert_dialog_choose(
        dialog, window->gtk(), nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            GtkWindow* parent = GTK_WINDOW(data);
            if (gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, nullptr) == 1 && Window::of(parent))
                g_action_group_activate_action(G_ACTION_GROUP(parent), "set-default", nullptr);
            g_object_unref(parent);
        },
        g_object_ref(window->gtk()));
    g_object_unref(dialog);
}

bool g_started = false;

void after_first_window(Window* window) {
    if (g_started) return;
    g_started = true;
    offer_default_app(window);
    offer_crash_report(window->gtk());
}

void on_activate(GtkApplication* app, gpointer) { after_first_window(Window::create(app)); }

void on_open(GApplication* application, GFile** files, int count, const char*, gpointer) {
    GtkApplication* app = GTK_APPLICATION(application);
    for (int i = 0; i < count; ++i) {
        char* path = g_file_get_path(files[i]);
        if (path) after_first_window(Window::create(app, path));
        g_free(path);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("ReadMD %s\n", READMD_VERSION);
        return 0;
    }
    // A snap starts with a private folder as home. Without the portals, set
    // below, the Open and Print windows would show that folder, not the user's.
    if (g_getenv("SNAP")) {
        if (const char* home = g_getenv("SNAP_REAL_HOME")) g_setenv("HOME", std::string(home).c_str(), TRUE);
    }
    // Every package shows the same print window, ReadMD's: PDF only, with page
    // numbers. A desktop or a sandbox may otherwise put its own in its place,
    // which has neither. Set before GTK starts; it turns off GTK's portals.
    const char* debug = g_getenv("GDK_DEBUG");
    char* without = debug && *debug ? g_strconcat(debug, ",no-portals", nullptr) : g_strdup("no-portals");
    g_setenv("GDK_DEBUG", without, TRUE);
    g_free(without);
    add_fonts();
    settings().load();
    // For tests: parse, draw or print without a window.
    if (argc == 3 && std::strcmp(argv[1], "--check") == 0) {
        DocumentView view;
        if (!load_view(argv[2], view)) return 1;
        std::printf("%zu blocks\n", view.document().blocks.size());
        return 0;
    }
    if ((argc == 4 || argc == 5) && std::strcmp(argv[1], "--render") == 0)
        return render(argv[2], argv[3], argc == 5 && std::strcmp(argv[4], "--dark") == 0);
    if (argc == 4 && std::strcmp(argv[1], "--print-pdf") == 0) {
        gtk_init();
        DocumentView view;
        return load_view(argv[2], view) && export_pdf(view, argv[3]) ? 0 : 1;
    }
    install_crash_handler();
    if (argc == 2 && std::strcmp(argv[1], "--crash-test") == 0) std::raise(SIGSEGV);

    GtkApplication* app = gtk_application_new("org.readmd.ReadMD", G_APPLICATION_HANDLES_OPEN);
    g_signal_connect(app, "startup", G_CALLBACK(+[](GApplication* a, gpointer) {
        Window::install_actions(GTK_APPLICATION(a));
    }), nullptr);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), nullptr);
    g_signal_connect(app, "open", G_CALLBACK(on_open), nullptr);
    const int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
