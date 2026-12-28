// ReadMD for macOS: a plain C view of the shared core, for Swift.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "readmd_bridge.h"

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

}  // namespace

extern "C" {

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

void readmd_close(readmd_doc* doc) { delete doc; }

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
