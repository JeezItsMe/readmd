// ReadMD for macOS: a plain C view of the shared core, for Swift.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Text is UTF-8 and every position is a byte offset. Pointers stay valid
// until readmd_close.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct readmd_doc readmd_doc;

// Block kinds, in the order of readmd::BlockKind.
enum { README_HEADING, README_PARAGRAPH, README_CODE, README_RULE, README_TABLE };

typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t flags;  // readmd::SpanFlag
    int32_t link;
    int32_t image;
} readmd_span;

typedef struct {
    const char* text;
    size_t length;
    const readmd_span* spans;
    size_t span_count;
} readmd_inline;

typedef struct {
    int kind;
    int level;
    int tight;
    int marker_present;
    int marker_ordered;
    unsigned marker_number;
    char marker_delimiter;
    int marker_task;  // -1 not a task, 0 open, 1 done
    const int* containers;  // > 0 quote, < 0 list item
    size_t container_count;
    readmd_inline content;
    size_t columns;  // tables
    size_t rows;
    const int* folds;  // the <details> sections it sits inside (1-based)
    size_t fold_count;
    int fold_head;     // on a summary line, the section it opens; else 0
} readmd_block;

// Returns NULL only when out of memory.
readmd_doc* readmd_open(const void* bytes, size_t size);
// A text or log file: one code block holding the text as typed.
readmd_doc* readmd_open_plain(const void* bytes, size_t size);
void readmd_close(readmd_doc* doc);
size_t readmd_fold_count(const readmd_doc* doc);
int readmd_fold_open(const readmd_doc* doc, size_t index);  // whether it starts open

size_t readmd_block_count(const readmd_doc* doc);
void readmd_get_block(const readmd_doc* doc, size_t index, readmd_block* out);
int readmd_row_is_header(const readmd_doc* doc, size_t block, size_t row);
int readmd_column_align(const readmd_doc* doc, size_t block, size_t column);  // 0 default, 1 left, 2 centre, 3 right
void readmd_get_cell(const readmd_doc* doc, size_t block, size_t row, size_t column, readmd_inline* out);
const char* readmd_link(const readmd_doc* doc, size_t index);

// The anchor of a heading block, for "#..." links.
const char* readmd_slug(readmd_doc* doc, size_t block);

// From now on a crash writes `about` and the call stack to the file at `path`,
// then ends the app as usual. Call once.
void readmd_catch_crashes(const char* path, const char* about);

// The design system (core/include/readmd/theme.h).
uint32_t readmd_color(int dark, int color);
float readmd_size(int size);

#ifdef __cplusplus
}
#endif
