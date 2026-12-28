// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// As on Windows: the user writes a comment, sees the details that go with it
// (which cannot be changed), and chooses how it goes: sent anonymously to the
// report server, or by email. Nothing leaves the computer unless they press a
// button.
//
// A report holds versions, the screen scale and theme, the signal and the call
// stack as "module+offset". It never holds memory contents, so no document
// text, file names, folder paths or user name can get into it.
#include "feedback.h"

#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <libsoup/soup.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace readmd_linux {

namespace {

constexpr const char* kAddress = "hello@readmd.org";
constexpr int kMaxTyped = 3000;
constexpr std::size_t kKeepReports = 5;
constexpr std::size_t kMaxMailUrl = 2000;

// Everything the crash handler needs is prepared beforehand.
char g_folder[1024];
char g_about[300];
char g_context[80];
char g_stack[64 * 1024];

std::string describe_system() {
    utsname u = {};
    uname(&u);
    char* os = g_get_os_info(G_OS_INFO_KEY_PRETTY_NAME);
    const char* session = g_getenv("XDG_SESSION_TYPE");
    std::string out = std::string("ReadMD ") + READMD_VERSION + ", " + u.machine + "\n" + (os ? os : "Linux") +
                      " (kernel " + u.release + ")" + (session ? std::string(", ") + session : "") + "\n" +
                      "GTK " + std::to_string(gtk_get_major_version()) + "." +
                      std::to_string(gtk_get_minor_version()) + "." + std::to_string(gtk_get_micro_version()) + "\n";
    g_free(os);
    return out;
}

// ---- Writing a report while crashing ----

void append(char*& end, const char* limit, const char* text) {
    while (*text && end < limit) *end++ = *text++;
}

void append_hex(char*& end, const char* limit, unsigned long value) {
    char digits[20];
    int n = 0;
    do {
        digits[n++] = "0123456789ABCDEF"[value & 15];
        value >>= 4;
    } while (value && n < 16);
    append(end, limit, "0x");
    while (n && end < limit) *end++ = digits[--n];
}

void on_crash(int signal_number) {
    static volatile sig_atomic_t once = 0;
    if (!once && g_folder[0]) {
        once = 1;
        static char report[8192];
        char* end = report;
        const char* limit = report + sizeof(report);
        append(end, limit, g_about);
        append(end, limit, g_context);
        append(end, limit, "Signal ");
        append_hex(end, limit, static_cast<unsigned long>(signal_number));
        append(end, limit, "\nCall stack\n");
        void* frames[32];
        const int count = backtrace(frames, 32);
        for (int i = 0; i < count; ++i) {
            Dl_info info = {};
            if (!dladdr(frames[i], &info) || !info.dli_fname) continue;
            const char* name = std::strrchr(info.dli_fname, '/');
            append(end, limit, "  ");
            append(end, limit, name ? name + 1 : info.dli_fname);  // never the folder
            append(end, limit, "+");
            append_hex(end, limit, reinterpret_cast<unsigned long>(frames[i]) -
                                       reinterpret_cast<unsigned long>(info.dli_fbase));
            append(end, limit, "\n");
        }
        static char file[1200];
        char* f = file;
        const char* file_limit = file + sizeof(file) - 1;
        append(f, file_limit, g_folder);
        append(f, file_limit, "/crash-");
        append_hex(f, file_limit, static_cast<unsigned long>(time(nullptr)));
        append(f, file_limit, ".new.txt");  // ".new" until the user has been asked
        *f = '\0';
        const int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            if (write(fd, report, static_cast<size_t>(end - report)) < 0) {}
            close(fd);
        }
    }
    signal(signal_number, SIG_DFL);  // the system then ends the app as usual
    raise(signal_number);
}

// ---- Saved reports ----

std::vector<std::string> saved_reports() {  // oldest first
    std::vector<std::string> names;
    if (GDir* dir = g_dir_open(g_folder, 0, nullptr)) {
        while (const char* name = g_dir_read_name(dir))
            if (g_str_has_prefix(name, "crash-") && g_str_has_suffix(name, ".txt")) names.emplace_back(name);
        g_dir_close(dir);
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::string report_path(const std::string& name) { return std::string(g_folder) + "/" + name; }

std::string read_report(const std::string& name) {
    char* data = nullptr;
    if (!g_file_get_contents(report_path(name).c_str(), &data, nullptr, nullptr)) return {};
    char* valid = g_utf8_make_valid(data, -1);
    std::string out = valid;
    g_free(valid);
    g_free(data);
    return out;
}

// ---- The window that shows it ----

struct Mail {
    std::string title, intro, subject, question, details, close;
    bool can_delete;
    const char* kind;  // "crash", "problem" or "feedback"
};

struct Dialog {
    Mail mail;
    GtkWindow* window = nullptr;
    GtkWidget* comment = nullptr;
    GtkWidget* send = nullptr;
    GtkWidget* email = nullptr;
    GtkWidget* remove = nullptr;
    GtkWidget* copy = nullptr;
    GCancellable* cancel = nullptr;
    bool sending = false;
};

std::string comment_of(Dialog* d) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(d->comment));
    GtkTextIter a, z;
    gtk_text_buffer_get_bounds(buffer, &a, &z);
    char* text = gtk_text_buffer_get_text(buffer, &a, &z, FALSE);
    std::string out = text;
    g_free(text);
    if (g_utf8_strlen(out.c_str(), -1) > kMaxTyped)
        out.resize(static_cast<std::size_t>(g_utf8_offset_to_pointer(out.c_str(), kMaxTyped) - out.c_str()));
    return out;
}

// What goes out: the question, the user's comment, then the details.
std::string whole_text(Dialog* d) { return d->mail.question + "\n" + comment_of(d) + "\n\n" + d->mail.details; }

void tell(GtkWindow* owner, const char* text) {
    GtkAlertDialog* alert = gtk_alert_dialog_new("%s", text);
    gtk_alert_dialog_show(alert, owner);
    g_object_unref(alert);
}

void set_sending(Dialog* d, bool sending) {
    d->sending = sending;
    gtk_button_set_label(GTK_BUTTON(d->send), sending ? "Sending…" : "Send");
    for (GtkWidget* w : {d->send, d->email, d->remove}) gtk_widget_set_sensitive(w, !sending);
}

struct Sending {
    GtkWindow* window;  // held until the answer is in
    SoupSession* session;
    SoupMessage* message;
    bool left = false;  // the text was written out
};

void sent(GObject* source, GAsyncResult* result, gpointer data) {
    Sending* s = static_cast<Sending*>(data);
    GError* error = nullptr;
    GBytes* body = soup_session_send_and_read_finish(SOUP_SESSION(source), result, &error);
    Dialog* d = static_cast<Dialog*>(g_object_get_data(G_OBJECT(s->window), "readmd-dialog"));
    if (d && !g_cancellable_is_cancelled(d->cancel)) {
        set_sending(d, false);
        if (!error && soup_message_get_status(s->message) == SOUP_STATUS_OK) {
            tell(gtk_window_get_transient_for(s->window), "Sent. Thank you.");
            gtk_window_destroy(s->window);
        } else {
            tell(s->window, error && s->left
                                ? "No answer came back, so it may or may not have arrived. Sending again could send "
                                  "it twice."
                                : "It could not be sent. Check your internet connection, or use Open email or Copy.");
        }
    }
    if (body) g_bytes_unref(body);
    g_clear_error(&error);
    g_object_unref(s->window);
    g_object_unref(s->message);
    g_object_unref(s->session);
    delete s;
}

void send(Dialog* d) {
    const std::string comment = comment_of(d);
    if (std::strcmp(d->mail.kind, "feedback") == 0 && comment.find_first_not_of(" \r\n\t") == std::string::npos) {
        tell(d->window, "Write your comment first.");
        return;
    }
    const std::string url = std::string(READMD_REPORT_URL) + "?kind=" + d->mail.kind + "&version=" + READMD_VERSION;
    SoupMessage* message = soup_message_new("POST", url.c_str());
    if (!message) return;
    const std::string text = whole_text(d);
    GBytes* bytes = g_bytes_new(text.data(), text.size());
    soup_message_set_request_body_from_bytes(message, "text/plain; charset=utf-8", bytes);
    g_bytes_unref(bytes);
    soup_message_add_flags(message, SOUP_MESSAGE_NO_REDIRECT);
    SoupSession* session = soup_session_new_with_options("user-agent", "ReadMD/" READMD_VERSION, "timeout", 30, nullptr);
    Sending* s = new Sending{GTK_WINDOW(g_object_ref(d->window)), session, message};
    g_signal_connect(message, "wrote-body", G_CALLBACK(+[](SoupMessage*, gpointer p) {
        static_cast<Sending*>(p)->left = true;
    }), s);
    set_sending(d, true);  // greyed out, so nothing goes twice
    soup_session_send_and_read_async(session, message, G_PRIORITY_DEFAULT, d->cancel, sent, s);
}

void open_email(Dialog* d) {
    std::string body = whole_text(d);
    auto escape = [](const std::string& s) {
        char* e = g_uri_escape_string(s.c_str(), nullptr, FALSE);
        std::string out = e;
        g_free(e);
        return out;
    };
    const std::string head = std::string("mailto:") + kAddress + "?subject=" + escape(d->mail.subject) + "&body=";
    std::string encoded = escape(body);
    while (!body.empty() && head.size() + encoded.size() > kMaxMailUrl) {
        std::size_t keep = body.size() * 9 / 10;
        while (keep > 0 && (static_cast<unsigned char>(body[keep]) & 0xC0) == 0x80) --keep;
        body.resize(keep);
        encoded = escape(body);
    }
    GError* error = nullptr;
    if (g_app_info_launch_default_for_uri((head + encoded).c_str(), nullptr, &error)) {
        gtk_window_destroy(d->window);
    } else {
        tell(d->window, (std::string("No email program answered. Use Copy, then send the text to ") + kAddress + ".")
                            .c_str());
        g_clear_error(&error);
    }
}

GtkWidget* text_box(GtkWidget* view, int height) {
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 6);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 4);
    GtkWidget* scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), view);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_widget_set_size_request(scroller, -1, height);
    gtk_widget_set_vexpand(scroller, TRUE);
    return scroller;
}

GtkWidget* left_label(const std::string& text) {
    GtkWidget* label = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 60);
    return label;
}

void show(GtkWindow* owner, const Mail& mail) {
    Dialog* d = new Dialog{mail};
    d->cancel = g_cancellable_new();
    d->window = GTK_WINDOW(gtk_window_new());
    g_object_set_data_full(G_OBJECT(d->window), "readmd-dialog", d, [](gpointer p) {
        Dialog* dialog = static_cast<Dialog*>(p);
        g_cancellable_cancel(dialog->cancel);
        g_object_unref(dialog->cancel);
        delete dialog;
    });
    gtk_window_set_title(d->window, mail.title.c_str());
    gtk_window_set_transient_for(d->window, owner);
    gtk_window_set_modal(d->window, TRUE);
    gtk_window_set_default_size(d->window, 520, 440);

    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(column, 16);
    gtk_widget_set_margin_end(column, 16);
    gtk_widget_set_margin_top(column, 16);
    gtk_widget_set_margin_bottom(column, 16);
    gtk_box_append(GTK_BOX(column), left_label(mail.intro));
    gtk_box_append(GTK_BOX(column), left_label(mail.question));
    d->comment = gtk_text_view_new();
    gtk_box_append(GTK_BOX(column), text_box(d->comment, 100));
    GtkWidget* details = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(details), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(details), TRUE);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(details)), mail.details.c_str(), -1);
    gtk_box_append(GTK_BOX(column), text_box(details, 110));

    GtkWidget* buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    auto button = [&](const char* label, GCallback clicked) {
        GtkWidget* b = gtk_button_new_with_label(label);
        g_signal_connect(b, "clicked", clicked, d);
        gtk_box_append(GTK_BOX(buttons), b);
        return b;
    };
    d->remove = button("Delete saved reports", G_CALLBACK(+[](GtkButton*, gpointer p) {
        for (const std::string& name : saved_reports()) g_unlink(report_path(name).c_str());
        gtk_window_destroy(static_cast<Dialog*>(p)->window);
    }));
    gtk_widget_set_visible(d->remove, mail.can_delete);
    d->copy = button("Copy", G_CALLBACK(+[](GtkButton* b, gpointer p) {
        Dialog* dialog = static_cast<Dialog*>(p);
        const std::string text = std::string("To: ") + kAddress + "\nSubject: " + dialog->mail.subject + "\n\n" +
                                 whole_text(dialog);
        gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(b)), text.c_str());
        gtk_button_set_label(b, "Copied");
    }));
    d->email = button("Open email", G_CALLBACK(+[](GtkButton*, gpointer p) { open_email(static_cast<Dialog*>(p)); }));
    button(mail.close.c_str(), G_CALLBACK(+[](GtkButton*, gpointer p) {
        gtk_window_destroy(static_cast<Dialog*>(p)->window);
    }));
    d->send = button("Send", G_CALLBACK(+[](GtkButton*, gpointer p) { send(static_cast<Dialog*>(p)); }));
    gtk_widget_add_css_class(d->send, "suggested-action");
    gtk_box_append(GTK_BOX(column), buttons);
    gtk_window_set_child(d->window, column);
    // Escape closes it, as on Windows.
    GtkEventController* keys = gtk_shortcut_controller_new();
    gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(keys),
                                         gtk_shortcut_new(gtk_shortcut_trigger_parse_string("Escape"),
                                                          gtk_named_action_new("window.close")));
    gtk_widget_add_controller(GTK_WIDGET(d->window), keys);
    gtk_window_present(d->window);
    gtk_widget_grab_focus(d->comment);
}

std::string subject(const char* what) { return std::string("ReadMD ") + READMD_VERSION + " " + what; }

}  // namespace

void install_crash_handler() {
    g_strlcpy(g_about, describe_system().c_str(), sizeof(g_about));
    char* folder = g_build_filename(g_get_user_state_dir(), "readmd", "crashes", nullptr);
    if (g_mkdir_with_parents(folder, 0700) == 0) g_strlcpy(g_folder, folder, sizeof(g_folder));
    g_free(folder);
    void* warm[1];
    backtrace(warm, 1);  // loads what it needs now, not while crashing
    stack_t stack = {};
    stack.ss_sp = g_stack;  // room to report a stack overflow
    stack.ss_size = sizeof(g_stack);
    sigaltstack(&stack, nullptr);
    struct sigaction action = {};
    action.sa_handler = on_crash;
    action.sa_flags = SA_ONSTACK;
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) sigaction(s, &action, nullptr);
}

void set_crash_context(int scale, bool dark) {
    snprintf(g_context, sizeof(g_context), "Scale %d, %s theme\n", scale, dark ? "dark" : "light");
}

void offer_crash_report(GtkWindow* owner) {
    std::vector<std::string> names = saved_reports();
    while (names.size() > kKeepReports) {
        g_unlink(report_path(names.front()).c_str());
        names.erase(names.begin());
    }
    std::string newest;
    for (const std::string& name : names) {
        const std::size_t mark = name.rfind(".new.txt");
        if (mark == std::string::npos) continue;
        // Marked as asked before asking, so a second window stays quiet.
        const std::string seen = name.substr(0, mark) + ".txt";
        if (g_rename(report_path(name).c_str(), report_path(seen).c_str()) == 0) newest = seen;
    }
    if (newest.empty()) return;
    show(owner, {"ReadMD crash report",
                 "ReadMD closed unexpectedly last time. Send passes this report to us, to help fix it. Send is "
                 "anonymous: no name, email address or ID goes with it, and no document text or file names.",
                 subject("crash report"), "What were you doing when it closed? (optional)", read_report(newest),
                 "Don't send", false, "crash"});
}

void send_feedback(GtkWindow* owner) {
    show(owner, {"Send Feedback",
                 "Send passes your comment to us, with the details below. Send is anonymous: no name, email "
                 "address or ID goes with it. If you want a reply, use Open email instead.",
                 subject("feedback"), "Your comment or suggestion:", describe_system(), "Close", false, "feedback"});
}

void report_problem(GtkWindow* owner) {
    const std::vector<std::string> names = saved_reports();
    show(owner, {"Report a Problem",
                 "Send passes your description to us, with the details below. Send is anonymous: no name, email "
                 "address or ID goes with it. If you want a reply, use Open email instead.",
                 subject("problem report"), "What went wrong?",
                 names.empty() ? describe_system() : read_report(names.back()), "Close", !names.empty(), "problem"});
}

}  // namespace readmd_linux
