// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// GTK's own dialogs. Pages are drawn with the same code as the screen, onto a
// cairo page, so text stays text. Pages are found a few blocks at a time, with
// GTK's progress window and Cancel, so a long file doesn't freeze the app.
#include "print.h"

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
};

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

    g_signal_connect(op, "begin-print", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintContext* c, gpointer data) {
        Job* j = static_cast<Job*>(data);
        const double height = gtk_print_context_get_height(c) - (j->numbers ? kNumberHeight : 0);
        j->paper.paginate_begin(gtk_print_context_get_width(c) / kPointsPerUnit, height / kPointsPerUnit);
        gtk_print_operation_set_n_pages(o, 1);
    }), job);
    g_signal_connect(op, "paginate", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintContext*, gpointer data) -> gboolean {
        Job* j = static_cast<Job*>(data);
        const bool done = j->paper.paginate_step(100);
        gtk_print_operation_set_n_pages(o, static_cast<int>(j->paper.page_breaks().size()) - (done ? 1 : 0));
        return done;
    }), job);
    g_signal_connect(op, "draw-page", G_CALLBACK(+[](GtkPrintOperation*, GtkPrintContext* c, int page, gpointer data) {
        Job* j = static_cast<Job*>(data);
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
    gtk_print_operation_set_embed_page_setup(op, TRUE);
    gtk_print_operation_set_show_progress(op, TRUE);
    gtk_print_operation_set_allow_async(op, TRUE);
    gtk_print_operation_set_custom_tab_label(op, "ReadMD");
    g_signal_connect(op, "create-custom-widget", G_CALLBACK(+[](GtkPrintOperation*, gpointer data) -> GObject* {
        Job* j = static_cast<Job*>(data);
        j->numbers_box = gtk_check_button_new_with_label("Page numbers");
        gtk_check_button_set_active(GTK_CHECK_BUTTON(j->numbers_box), j->numbers);
        return G_OBJECT(j->numbers_box);
    }), job);
    g_signal_connect(op, "custom-widget-apply", G_CALLBACK(+[](GtkPrintOperation*, GtkWidget*, gpointer data) {
        Job* j = static_cast<Job*>(data);
        j->numbers = gtk_check_button_get_active(GTK_CHECK_BUTTON(j->numbers_box));
        settings().set("PageNumbers", j->numbers ? 1 : 0);
    }), job);
    g_signal_connect(op, "done", G_CALLBACK(+[](GtkPrintOperation* o, GtkPrintOperationResult result, gpointer) {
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
