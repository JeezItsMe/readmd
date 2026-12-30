// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// GTK's own dialogs. Pages are drawn with the same code as the screen, onto a
// cairo page, so text stays text. Pages are found a few blocks at a time, with
// GTK's progress window and Cancel, so a long file doesn't freeze the app.
#include "print.h"

#include <gtk/gtkunixprint.h>

#include <algorithm>

#include "settings.h"

namespace readmd_linux {

namespace {

constexpr double kPointsPerUnit = 72.0 / 96.0;
constexpr double kNumberHeight = 20;  // points
constexpr const char* kSettingsGroup = "PrintSettings";
constexpr const char* kSetupGroup = "PageSetup";

struct Job {
    DocumentView paper;
    bool numbers = true;
    GtkWidget* numbers_box = nullptr;
    // Asking before a long print. No window: a test export, never asked.
    bool interactive = false;
    GtkWindow* parent = nullptr;  // cleared if the window is closed
    GCancellable* question = nullptr;
    int answer = -1;  // -1 none yet, 0 no, 1 yes
    GtkWidget* progress = nullptr;  // the small window with Cancel
    GtkWidget* progress_text = nullptr;
    int sent = 0;

    ~Job() {
        close_progress();
        if (parent) g_object_remove_weak_pointer(G_OBJECT(parent), reinterpret_cast<gpointer*>(&parent));
        if (question) g_object_unref(question);
    }

    void close_progress() {
        if (progress) gtk_window_destroy(GTK_WINDOW(progress));
        progress = nullptr;
    }

    // ReadMD's window takes no input meanwhile (the progress window is modal);
    // GTK prints one page at a time from the main loop, so both stay drawn.
    void show_progress(GtkPrintOperation* op, const std::string& text) {
        if (!interactive) return;
        if (!progress) {
            progress = gtk_window_new();
            gtk_window_set_title(GTK_WINDOW(progress), "Printing");
            gtk_window_set_modal(GTK_WINDOW(progress), TRUE);
            gtk_window_set_transient_for(GTK_WINDOW(progress), parent);
            gtk_window_set_resizable(GTK_WINDOW(progress), FALSE);
            GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
            gtk_widget_set_margin_start(column, 16);
            gtk_widget_set_margin_end(column, 16);
            gtk_widget_set_margin_top(column, 16);
            gtk_widget_set_margin_bottom(column, 16);
            progress_text = gtk_label_new(nullptr);
            gtk_label_set_width_chars(GTK_LABEL(progress_text), 30);
            gtk_box_append(GTK_BOX(column), progress_text);
            GtkWidget* cancel = gtk_button_new_with_label("Cancel");
            gtk_widget_set_halign(cancel, GTK_ALIGN_END);
            g_signal_connect(cancel, "clicked", G_CALLBACK(+[](GtkButton*, gpointer o) {
                gtk_print_operation_cancel(GTK_PRINT_OPERATION(o));
            }), op);
            gtk_box_append(GTK_BOX(column), cancel);
            gtk_window_set_child(GTK_WINDOW(progress), column);
            // Closing it means Cancel; it goes away when printing has stopped.
            g_signal_connect(progress, "close-request", G_CALLBACK(+[](GtkWindow*, gpointer o) -> gboolean {
                gtk_print_operation_cancel(GTK_PRINT_OPERATION(o));
                return TRUE;
            }), op);
            gtk_window_present(GTK_WINDOW(progress));
        }
        gtk_label_set_text(GTK_LABEL(progress_text), text.c_str());
    }
};

// Printing more pages than this asks first, as on Windows.
constexpr long long kAskAbove = 50;

// How many sheets the chosen page range and copies come to.
long long pages_wanted(GtkPrintOperation* op, int pages) {
    GtkPrintSettings* s = gtk_print_operation_get_print_settings(op);
    if (!s) return pages;
    long long count = pages;
    const GtkPrintPages which = gtk_print_settings_get_print_pages(s);
    if (which == GTK_PRINT_PAGES_CURRENT) {
        count = 1;
    } else if (which == GTK_PRINT_PAGES_RANGES) {
        int n = 0;
        GtkPageRange* ranges = gtk_print_settings_get_page_ranges(s, &n);
        count = 0;
        for (int i = 0; i < n; ++i)
            count += std::max(0, std::min(ranges[i].end, pages - 1) - std::max(ranges[i].start, 0) + 1);
        g_free(ranges);
    }
    return count * std::max(1, gtk_print_settings_get_n_copies(s));
}

struct Question {
    GtkPrintOperation* op;  // held, so the job outlives the question
    Job* job;
};

void ask(GtkPrintOperation* op, Job* job, long long total) {
    job->question = g_cancellable_new();
    GtkAlertDialog* dialog =
        gtk_alert_dialog_new("This will print %" G_GINT64_FORMAT " pages. Print them?", static_cast<gint64>(total));
    const char* buttons[] = {"No", "Yes", nullptr};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 1);
    gtk_alert_dialog_choose(
        dialog, job->parent, job->question,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            Question* q = static_cast<Question*>(data);
            q->job->answer = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, nullptr) == 1 ? 1 : 0;
            g_object_unref(q->op);
            delete q;
        },
        new Question{GTK_PRINT_OPERATION(g_object_ref(op)), job});
    g_object_unref(dialog);
}

// The saved paper and margins; 20 mm margins unless changed.
GtkPageSetup* load_setup() {
    GtkPageSetup* setup = gtk_page_setup_new_from_key_file(settings().file(), kSetupGroup, nullptr);
    if (setup) return setup;
    setup = gtk_page_setup_new();
    gtk_page_setup_set_top_margin(setup, 20, GTK_UNIT_MM);
    gtk_page_setup_set_bottom_margin(setup, 20, GTK_UNIT_MM);
    gtk_page_setup_set_left_margin(setup, 20, GTK_UNIT_MM);
    gtk_page_setup_set_right_margin(setup, 20, GTK_UNIT_MM);
    return setup;
}

// Print to File would also offer PostScript and SVG. Saying that ReadMD makes
// PDF leaves only PDF. GtkPrintOperation doesn't pass this on, so it is set on
// its dialog, found once the "Page numbers" box has been put into it.
void pdf_only(GObject* box, GParamSpec*, gpointer) {
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(box));
    if (!root || !GTK_IS_PRINT_UNIX_DIALOG(root)) return;
    GtkPrintUnixDialog* dialog = GTK_PRINT_UNIX_DIALOG(root);
    const int can = gtk_print_unix_dialog_get_manual_capabilities(dialog) | GTK_PRINT_CAPABILITY_GENERATE_PDF;
    gtk_print_unix_dialog_set_manual_capabilities(dialog, static_cast<GtkPrintCapabilities>(can));
}

// Print to File offers the document's name, in the folder used last time.
void name_output(GtkPrintOperation* op, const std::string& title) {
    GtkPrintSettings* current = gtk_print_operation_get_print_settings(op);
    GtkPrintSettings* s = current ? gtk_print_settings_copy(current) : gtk_print_settings_new();
    if (const char* last = gtk_print_settings_get(s, GTK_PRINT_SETTINGS_OUTPUT_URI)) {
        if (char* path = g_filename_from_uri(last, nullptr, nullptr)) {
            char* folder = g_path_get_dirname(path);
            gtk_print_settings_set(s, GTK_PRINT_SETTINGS_OUTPUT_DIR, folder);
            g_free(folder);
            g_free(path);
        }
        gtk_print_settings_unset(s, GTK_PRINT_SETTINGS_OUTPUT_URI);
    }
    const std::string::size_type dot = title.find_last_of('.');
    const std::string name = dot == std::string::npos || dot == 0 ? title : title.substr(0, dot);
    gtk_print_settings_set(s, GTK_PRINT_SETTINGS_OUTPUT_BASENAME, name.c_str());
    gtk_print_settings_unset(s, GTK_PRINT_SETTINGS_OUTPUT_FILE_FORMAT);  // a saved .svg or .ps choice
    gtk_print_operation_set_print_settings(op, s);
    g_object_unref(s);
}

GtkPrintOperation* prepare(const DocumentView& view, const std::string& title) {
    GtkPrintOperation* op = gtk_print_operation_new();
    Job* job = new Job();
    view.copy_for_print(job->paper);  // a later reload doesn't change the pages
    job->numbers = settings().get("PageNumbers", 1) != 0;
    g_object_set_data_full(G_OBJECT(op), "readmd-job", job, [](gpointer p) { delete static_cast<Job*>(p); });

    gtk_print_operation_set_job_name(op, title.c_str());
    gtk_print_operation_set_unit(op, GTK_UNIT_POINTS);
    GtkPageSetup* setup = load_setup();
    gtk_print_operation_set_default_page_setup(op, setup);
    g_object_unref(setup);
    if (GtkPrintSettings* saved = gtk_print_settings_new_from_key_file(settings().file(), kSettingsGroup, nullptr)) {
        gtk_print_operation_set_print_settings(op, saved);
        g_object_unref(saved);
    }

    name_output(op, title);

    g_signal_connect(op, "begin-print", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintContext* c, gpointer data) {
        Job* j = static_cast<Job*>(data);
        const double height = gtk_print_context_get_height(c) - (j->numbers ? kNumberHeight : 0);
        j->paper.paginate_begin(gtk_print_context_get_width(c) / kPointsPerUnit, height / kPointsPerUnit);
        gtk_print_operation_set_n_pages(o, 1);
        j->show_progress(o, "Preparing pages…");
    }), job);
    g_signal_connect(op, "paginate", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintContext*, gpointer data) -> gboolean {
        Job* j = static_cast<Job*>(data);
        const bool done = j->paper.paginate_step(100);
        const int pages = static_cast<int>(j->paper.page_breaks().size()) - (done ? 1 : 0);
        gtk_print_operation_set_n_pages(o, pages);
        if (!done && !j->question) j->show_progress(o, "Preparing pages: " + std::to_string(pages));
        if (!done || !j->interactive) return done;
        // GTK calls this again and again until it returns TRUE, so the question
        // can be waited for without stopping the window.
        const long long total = pages_wanted(o, pages);
        if (total <= kAskAbove) return TRUE;
        if (!j->question) {
            j->close_progress();  // only the question on screen
            ask(o, j, total);
        }
        if (j->answer < 0) {
            g_usleep(10000);  // don't spin while waiting
            return FALSE;
        }
        if (j->answer == 0) gtk_print_operation_cancel(o);
        return TRUE;
    }), job);
    g_signal_connect(op, "draw-page", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintContext* c, int page, gpointer data) {
        Job* j = static_cast<Job*>(data);
        const long long total = pages_wanted(o, static_cast<int>(j->paper.page_breaks().size()) - 1);
        j->show_progress(o, "Printing page " + std::to_string(++j->sent) + " of " + std::to_string(total));
        const std::vector<double>& breaks = j->paper.page_breaks();
        if (page + 1 >= static_cast<int>(breaks.size())) return;
        cairo_t* cr = gtk_print_context_get_cairo_context(c);
        cairo_save(cr);
        cairo_scale(cr, kPointsPerUnit, kPointsPerUnit);
        j->paper.print_page(cr, breaks[static_cast<std::size_t>(page)], breaks[static_cast<std::size_t>(page) + 1]);
        cairo_restore(cr);
        if (!j->numbers) return;
        PangoLayout* number = gtk_print_context_create_pango_layout(c);
        PangoFontDescription* font = pango_font_description_from_string("Red Hat Text");
        pango_font_description_set_absolute_size(font, 9 * PANGO_SCALE);
        pango_layout_set_font_description(number, font);
        pango_font_description_free(font);
        pango_layout_set_text(number, std::to_string(page + 1).c_str(), -1);
        int w = 0;
        int h = 0;
        pango_layout_get_size(number, &w, &h);
        cairo_set_source_rgb(cr, 0.35, 0.39, 0.43);
        cairo_move_to(cr, gtk_print_context_get_width(c) - pango_units_to_double(w),
                      gtk_print_context_get_height(c) - pango_units_to_double(h));
        pango_cairo_show_layout(cr, number);
        g_object_unref(number);
    }), job);
    return op;
}

}  // namespace

void page_setup(GtkWindow* parent) {
    GtkPageSetup* current = load_setup();
    GtkPrintSettings* print = gtk_print_settings_new_from_key_file(settings().file(), kSettingsGroup, nullptr);
    if (!print) print = gtk_print_settings_new();
    GtkPageSetup* chosen = gtk_print_run_page_setup_dialog(parent, current, print);
    if (chosen) {
        gtk_page_setup_to_key_file(chosen, settings().file(), kSetupGroup);
        settings().save();
        if (chosen != current) g_object_unref(chosen);
    }
    g_object_unref(current);
    g_object_unref(print);
}

void print_document(GtkWindow* parent, const DocumentView& view, const std::string& title) {
    GtkPrintOperation* op = prepare(view, title);
    Job* job = static_cast<Job*>(g_object_get_data(G_OBJECT(op), "readmd-job"));
    job->interactive = true;
    job->parent = parent;
    g_object_add_weak_pointer(G_OBJECT(parent), reinterpret_cast<gpointer*>(&job->parent));
    gtk_print_operation_set_embed_page_setup(op, TRUE);
    gtk_print_operation_set_allow_async(op, TRUE);
    gtk_print_operation_set_custom_tab_label(op, "ReadMD");
    g_signal_connect(op, "create-custom-widget", G_CALLBACK(+[](GtkPrintOperation*, gpointer data) -> GObject* {
        Job* j = static_cast<Job*>(data);
        j->numbers_box = gtk_check_button_new_with_label("Page numbers");
        gtk_check_button_set_active(GTK_CHECK_BUTTON(j->numbers_box), j->numbers);
        g_signal_connect(j->numbers_box, "notify::root", G_CALLBACK(pdf_only), nullptr);
        return G_OBJECT(j->numbers_box);
    }), job);
    g_signal_connect(op, "custom-widget-apply", G_CALLBACK(+[](GtkPrintOperation*, GtkWidget*, gpointer data) {
        Job* j = static_cast<Job*>(data);
        j->numbers = gtk_check_button_get_active(GTK_CHECK_BUTTON(j->numbers_box));
        settings().set("PageNumbers", j->numbers ? 1 : 0);
    }), job);
    g_signal_connect(op, "done", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintOperationResult result, gpointer) {
        Job* j = static_cast<Job*>(g_object_get_data(G_OBJECT(o), "readmd-job"));
        j->close_progress();
        if (result == GTK_PRINT_OPERATION_RESULT_APPLY) {
            gtk_print_settings_to_key_file(gtk_print_operation_get_print_settings(o), settings().file(),
                                           kSettingsGroup);
            settings().save();
        }
        g_object_unref(o);
    }), nullptr);
    GError* error = nullptr;
    gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, parent, &error);
    if (error) {
        GtkAlertDialog* dialog = gtk_alert_dialog_new("Printing stopped.\n\n%s", error->message);
        gtk_alert_dialog_show(dialog, parent);
        g_object_unref(dialog);
        g_error_free(error);
    }
}

bool export_pdf(const DocumentView& view, const std::string& path) {
    GtkPrintOperation* op = prepare(view, "ReadMD");
    gtk_print_operation_set_export_filename(op, path.c_str());
    GError* error = nullptr;
    const GtkPrintOperationResult result =
        gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_EXPORT, nullptr, &error);
    if (error) {
        g_printerr("%s\n", error->message);
        g_error_free(error);
    }
    g_object_unref(op);
    return result == GTK_PRINT_OPERATION_RESULT_APPLY;
}

}  // namespace readmd_linux
