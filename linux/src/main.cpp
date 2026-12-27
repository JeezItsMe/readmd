// ReadMD for Linux: starter app. It opens a file, parses it with the shared
// core and shows the text without styling. Real page layout comes next.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include <gtk/gtk.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "readmd/document.h"

namespace {

// The document's text, one block per paragraph.
std::string plain_text(const readmd::Document& doc) {
    std::string out;
    for (const readmd::Block& block : doc.blocks) {
        if (block.kind == readmd::BlockKind::Table) {
            for (const readmd::TableRow& row : block.table.rows) {
                for (const readmd::Inline& cell : row.cells) out += cell.text + '\t';
                out += '\n';
            }
        } else {
            out += block.content.text + '\n';
        }
        out += '\n';
    }
    return out;
}

bool load(const char* path, readmd::Document& doc) {
    char* data = nullptr;
    gsize size = 0;
    if (!g_file_get_contents(path, &data, &size, nullptr)) return false;
    const bool ok = readmd::parse_markdown(data, size, doc);
    g_free(data);
    return ok;
}

GtkWindow* new_window(GtkApplication* app, const char* title, const std::string& text) {
    GtkWidget* window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), title);
    gtk_window_set_default_size(GTK_WINDOW(window), 800, 600);

    GtkWidget* view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 24);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 24);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)),
                             text.c_str(), -1);

    GtkWidget* scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), view);
    gtk_window_set_child(GTK_WINDOW(window), scroller);
    gtk_window_present(GTK_WINDOW(window));
    return GTK_WINDOW(window);
}

void on_activate(GtkApplication* app, gpointer) {
    new_window(app, "ReadMD", "Open a file with: readmd FILE.md\n");
}

void on_open(GApplication* app, GFile** files, int count, const char*, gpointer) {
    for (int i = 0; i < count; ++i) {
        char* path = g_file_get_path(files[i]);
        char* name = g_file_get_basename(files[i]);
        readmd::Document doc;
        const bool ok = path && load(path, doc);
        // GTK needs valid UTF-8; the core passes bad bytes through.
        char* text = g_utf8_make_valid(ok ? plain_text(doc).c_str() : "Could not open this file.", -1);
        new_window(GTK_APPLICATION(app), name, text);
        g_free(text);
        g_free(name);
        g_free(path);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("ReadMD %s\n", READMD_VERSION);
        return 0;
    }
    // --check FILE: parse without a display, for tests.
    if (argc == 3 && std::strcmp(argv[1], "--check") == 0) {
        readmd::Document doc;
        if (!load(argv[2], doc)) return 1;
        std::printf("%zu blocks\n", doc.blocks.size());
        return 0;
    }

    GtkApplication* app = gtk_application_new("org.readmd.ReadMD", G_APPLICATION_HANDLES_OPEN);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), nullptr);
    g_signal_connect(app, "open", G_CALLBACK(on_open), nullptr);
    const int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
