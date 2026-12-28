// ReadMD for macOS: a plain C view of the shared core, for Swift.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "readmd_bridge.h"

#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "readmd/document.h"
#include "readmd/theme.h"

static_assert(sizeof(readmd_span) == sizeof(readmd::Span), "readmd_span must match readmd::Span");

struct readmd_doc {
    readmd::Document document;
    std::vector<std::string> slugs;  // one per block, filled when asked
};

namespace {

void fill(const readmd::Inline& in, readmd_inline* out) {
    out->text = in.text.c_str();
    out->length = in.text.size();
    out->spans = reinterpret_cast<const readmd_span*>(in.spans.data());
    out->span_count = in.spans.size();
}

// Everything the crash handler needs is prepared beforehand, and it only makes
// calls that are safe inside a signal handler.
char g_report_path[1024];
char g_about[256];
char g_stack[64 * 1024];  // room to report a stack overflow

void put(int file, const char* text) {
    ssize_t ignored = write(file, text, std::strlen(text));
    (void)ignored;
}

void on_crash(int signal_number) {
    int file = open(g_report_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (file >= 0) {
        char number[4] = {static_cast<char>('0' + signal_number / 10 % 10),
                          static_cast<char>('0' + signal_number % 10), '\n', 0};
        put(file, g_about);
        put(file, "Signal ");
        put(file, number);
        put(file, "Call stack\n");
        // Module names, addresses and symbols; no paths.
        void* frames[32];
        backtrace_symbols_fd(frames, backtrace(frames, 32), file);
        close(file);
    }
    signal(signal_number, SIG_DFL);  // macOS then ends the app as usual
    raise(signal_number);
}

}  // namespace

extern "C" {

void readmd_catch_crashes(const char* path, const char* about) {
    strlcpy(g_report_path, path, sizeof(g_report_path));
    strlcpy(g_about, about, sizeof(g_about));
    void* first[1];
    backtrace(first, 1);  // loads what it needs now, not while crashing
    stack_t alternate = {};
    alternate.ss_sp = g_stack;
    alternate.ss_size = sizeof(g_stack);
    sigaltstack(&alternate, nullptr);
    struct sigaction action = {};
    action.sa_handler = on_crash;
    action.sa_flags = SA_ONSTACK;
    for (int number : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP}) sigaction(number, &action, nullptr);
}

readmd_doc* readmd_open(const void* bytes, size_t size) {
    readmd_doc* doc = new (std::nothrow) readmd_doc;
    if (!doc) return nullptr;
    const char* text = size ? static_cast<const char*>(bytes) : "";
    if (!readmd::parse_markdown(text, size, doc->document)) {
        delete doc;
        return nullptr;
    }
    doc->slugs.resize(doc->document.blocks.size());
    return doc;
}

readmd_doc* readmd_open_plain(const void* bytes, size_t size) {
    readmd_doc* doc = new (std::nothrow) readmd_doc;
    if (!doc) return nullptr;
    readmd::parse_plain(size ? static_cast<const char*>(bytes) : "", size, doc->document);
    doc->slugs.resize(doc->document.blocks.size());
    return doc;
}

void readmd_close(readmd_doc* doc) { delete doc; }

size_t readmd_fold_count(const readmd_doc* doc) { return doc->document.fold_open.size(); }

int readmd_fold_open(const readmd_doc* doc, size_t index) { return doc->document.fold_open[index]; }

size_t readmd_block_count(const readmd_doc* doc) { return doc->document.blocks.size(); }

void readmd_get_block(const readmd_doc* doc, size_t index, readmd_block* out) {
    const readmd::Block& b = doc->document.blocks[index];
    out->kind = static_cast<int>(b.kind);
    out->level = b.level;
    out->tight = b.tight;
    out->marker_present = b.marker.present;
    out->marker_ordered = b.marker.ordered;
    out->marker_number = b.marker.number;
    out->marker_delimiter = b.marker.delimiter;
    out->marker_task = b.marker.task;
    out->containers = b.containers.data();
    out->container_count = b.containers.size();
    fill(b.content, &out->content);
    out->columns = b.table.column_count();
    out->rows = b.table.rows.size();
    out->folds = b.folds.data();
    out->fold_count = b.folds.size();
    out->fold_head = b.fold_head;
}

int readmd_row_is_header(const readmd_doc* doc, size_t block, size_t row) {
    return doc->document.blocks[block].table.rows[row].header;
}

int readmd_column_align(const readmd_doc* doc, size_t block, size_t column) {
    return static_cast<int>(doc->document.blocks[block].table.align[column]);
}

void readmd_get_cell(const readmd_doc* doc, size_t block, size_t row, size_t column, readmd_inline* out) {
    static const readmd::Inline empty;
    const readmd::TableRow& r = doc->document.blocks[block].table.rows[row];
    fill(column < r.cells.size() ? r.cells[column] : empty, out);
}

const char* readmd_link(const readmd_doc* doc, size_t index) {
    return index < doc->document.links.size() ? doc->document.links[index].c_str() : "";
}

const char* readmd_slug(readmd_doc* doc, size_t block) {
    doc->slugs[block] = readmd::heading_slug(doc->document.blocks[block].content.text);
    return doc->slugs[block].c_str();
}

uint32_t readmd_color(int dark, int color) {
    if (color < 0 || color >= readmd::theme::kColorCount) return 0;
    return (dark ? readmd::theme::kDarkColors : readmd::theme::kLightColors)[color];
}

float readmd_size(int size) {
    if (size < 0 || size >= readmd::theme::kSizeCount) return 0;
    return readmd::theme::kSizes[size];
}

}  // extern "C"
