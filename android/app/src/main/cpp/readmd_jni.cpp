// ReadMD for Android: JNI bridge to the shared core.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The whole document crosses into Kotlin in one byte array, so there is a
// single JNI call per file. Layout (little-endian), read by Core.kt:
//   i32 block count, then per block:
//     u8 kind, u8 level, u8 list depth, u8 quote depth,
//     u8 fold count, i32 each fold the block is inside, i32 fold it heads,
//     string text, i32 span count,
//     per span: i32 start, i32 end, u16 flags, i32 link, i32 image
//     tables only: i32 column count, per column: u8 align, i32 start, i32 end
//   i32 link count, then each link as a string
//   i32 fold count, then u8 each: whether it starts open
// A table arrives as one block per row, so the app can lay out and draw only
// the rows on screen; its level is kHeaderRow and/or kFirstRow. A string is an
// i32 byte length and UTF-8 bytes. Text positions are in UTF-16 units, which is
// what Android's text classes use.
#include <jni.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "readmd/document.h"
#include "readmd/theme.h"

namespace {

constexpr int kHeaderRow = 1;
constexpr int kFirstRow = 2;
constexpr int kContinues = 1;  // a text file: the next block carries straight on
constexpr std::size_t kChunkLines = 100, kChunkBytes = 16 * 1024;
constexpr const char* kObject = "\xEF\xBF\xBC";  // stands in for an image with no alt text

struct Cell {
    int align = 0;
    std::size_t start = 0;  // bytes
    std::size_t end = 0;
};

void put_i32(std::string& out, std::uint32_t v) {
    for (int shift = 0; shift < 32; shift += 8) out += static_cast<char>((v >> shift) & 0xFF);
}

void put_string(std::string& out, const std::string& s) {
    put_i32(out, static_cast<std::uint32_t>(s.size()));
    out += s;
}

// Turns byte offsets into UTF-16 offsets. Cheapest when asked in order.
class Utf16 {
public:
    explicit Utf16(const std::string& text) : text_(text) {}

    std::uint32_t at(std::size_t byte) {
        if (byte < done_) {
            done_ = 0;
            units_ = 0;
        }
        for (; done_ < byte && done_ < text_.size(); ++done_) {
            const auto c = static_cast<unsigned char>(text_[done_]);
            if ((c & 0xC0) != 0x80) units_ += c >= 0xF0 ? 2 : 1;
        }
        return units_;
    }

private:
    const std::string& text_;
    std::size_t done_ = 0;
    std::uint32_t units_ = 0;
};

// Appends a run of styled text, moving its spans (byte offsets) along with it.
void append(std::string& text, std::vector<readmd::Span>& spans, const readmd::Inline& in) {
    std::size_t copied = 0;
    const std::size_t base = text.size();
    std::size_t added = 0;  // bytes of stand-ins inserted so far
    for (readmd::Span s : in.spans) {
        const bool empty_image = (s.flags & readmd::kImage) && s.start == s.end;
        if (empty_image) {
            text.append(in.text, copied, s.start - copied);
            copied = s.start;
            text += kObject;
        }
        s.start = static_cast<std::uint32_t>(base + added + s.start);
        if (empty_image) added += 3;
        s.end = static_cast<std::uint32_t>(base + added + s.end);
        spans.push_back(s);
    }
    text.append(in.text, copied, std::string::npos);
}

std::string list_marker(const readmd::ListMarker& marker) {
    if (!marker.present) return {};
    if (marker.task >= 0) return marker.task ? "\xE2\x98\x91 " : "\xE2\x98\x90 ";  // checked, unchecked box
    if (marker.ordered) return std::to_string(marker.number) + marker.delimiter + " ";
    return "\xE2\x80\xA2 ";  // bullet
}

void put_block(std::string& out, const readmd::Block& b, int level, const std::string& text,
               const std::vector<readmd::Span>& spans, const std::vector<Cell>& cells) {
    int lists = 0, quotes = 0;
    for (int id : b.containers) (id < 0 ? lists : quotes) += 1;

    out += static_cast<char>(b.kind);
    out += static_cast<char>(level);
    out += static_cast<char>(lists > 8 ? 8 : lists);
    out += static_cast<char>(quotes > 8 ? 8 : quotes);
    out += static_cast<char>(b.folds.size() > 255 ? 255 : b.folds.size());
    for (std::size_t i = 0; i < b.folds.size() && i < 255; ++i) put_i32(out, static_cast<std::uint32_t>(b.folds[i]));
    put_i32(out, static_cast<std::uint32_t>(b.fold_head));
    put_string(out, text);
    Utf16 units(text);
    put_i32(out, static_cast<std::uint32_t>(spans.size()));
    for (const readmd::Span& s : spans) {
        put_i32(out, units.at(s.start));
        put_i32(out, units.at(s.end));
        out += static_cast<char>(s.flags & 0xFF);
        out += static_cast<char>((s.flags >> 8) & 0xFF);
        put_i32(out, static_cast<std::uint32_t>(s.link));
        put_i32(out, static_cast<std::uint32_t>(s.image));
    }
    if (b.kind != readmd::BlockKind::Table) return;
    put_i32(out, static_cast<std::uint32_t>(cells.size()));
    for (const Cell& cell : cells) {
        out += static_cast<char>(cell.align);
        put_i32(out, units.at(cell.start));
        put_i32(out, units.at(cell.end));
    }
}

// One block per table row. Cells are separated by tabs, so copied text pastes
// into a spreadsheet as columns. Returns the number of blocks written.
std::uint32_t put_table(std::string& out, const readmd::Block& b) {
    std::uint32_t rows = 0;
    for (const readmd::TableRow& row : b.table.rows) {
        std::string text = rows == 0 ? list_marker(b.marker) : std::string();
        std::vector<readmd::Span> spans;
        std::vector<Cell> cells;
        for (std::size_t c = 0; c < b.table.column_count(); ++c) {
            if (c) text += '\t';
            Cell cell;
            cell.align = static_cast<int>(b.table.align[c]);
            cell.start = c == 0 ? 0 : text.size();
            if (c < row.cells.size()) append(text, spans, row.cells[c]);
            cell.end = text.size();
            cells.push_back(cell);
        }
        const int level = (row.header ? kHeaderRow : 0) | (rows == 0 ? kFirstRow : 0);
        put_block(out, b, level, text, spans, cells);
        ++rows;
    }
    return rows;
}

// A text file is one block in the core. It is cut into runs of lines, so that a
// long log is laid out a screen at a time. Returns the number written.
std::uint32_t put_plain(std::string& out, const readmd::Block& b) {
    const std::string& all = b.content.text;
    std::uint32_t count = 0;
    std::size_t start = 0;
    do {
        std::size_t end = start, lines = 0;
        while (end < all.size() && end - start < kChunkBytes) {
            if (all[end] == '\n' && ++lines == kChunkLines) break;
            ++end;
        }
        // A single very long line is cut between characters.
        while (end < all.size() && (static_cast<unsigned char>(all[end]) & 0xC0) == 0x80) ++end;
        const bool more = end < all.size();
        std::size_t length = end - start;
        const bool newline = more && all[end] == '\n';
        put_block(out, b, more ? kContinues : 0, all.substr(start, length), {}, {});
        start = end + (newline ? 1 : 0);
        ++count;
    } while (start < all.size());
    return count;
}

jbyteArray to_array(JNIEnv* env, const std::string& out) {
    const jsize length = static_cast<jsize>(out.size());
    jbyteArray result = env->NewByteArray(length);
    if (result) env->SetByteArrayRegion(result, 0, length, reinterpret_cast<const jbyte*>(out.data()));
    return result;
}

}  // namespace

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_readmd_app_Core_parse(JNIEnv* env, jobject, jbyteArray utf8, jboolean plain) {
    const jsize size = env->GetArrayLength(utf8);
    std::string input(static_cast<std::size_t>(size), '\0');
    env->GetByteArrayRegion(utf8, 0, size, reinterpret_cast<jbyte*>(&input[0]));

    readmd::Document doc;
    if (plain)
        readmd::parse_plain(input.data(), input.size(), doc);
    else if (!readmd::parse_markdown(input.data(), input.size(), doc))
        return nullptr;

    std::string body;
    std::uint32_t count = 0;
    for (const readmd::Block& b : doc.blocks) {
        if (doc.plain) {
            count += put_plain(body, b);
            continue;
        }
        if (b.kind == readmd::BlockKind::Table) {
            count += put_table(body, b);
            continue;
        }
        std::string text = list_marker(b.marker);
        std::vector<readmd::Span> spans;
        append(text, spans, b.content);
        put_block(body, b, b.level, text, spans, {});
        ++count;
    }

    std::string out;
    put_i32(out, count);
    out += body;
    put_i32(out, static_cast<std::uint32_t>(doc.links.size()));
    for (const std::string& link : doc.links) put_string(out, link);
    put_i32(out, static_cast<std::uint32_t>(doc.fold_open.size()));
    for (bool open : doc.fold_open) out += static_cast<char>(open ? 1 : 0);
    return to_array(env, out);
}

extern "C" JNIEXPORT jintArray JNICALL
Java_org_readmd_app_Core_colors(JNIEnv* env, jobject, jboolean dark) {
    using namespace readmd::theme;
    jint argb[kColorCount];
    for (int i = 0; i < kColorCount; ++i) {
        argb[i] = static_cast<jint>(0xFF000000u | (dark ? kDarkColors : kLightColors)[i]);
    }
    jintArray result = env->NewIntArray(kColorCount);
    if (result) env->SetIntArrayRegion(result, 0, kColorCount, argb);
    return result;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_org_readmd_app_Core_sizes(JNIEnv* env, jobject) {
    using namespace readmd::theme;
    jfloatArray result = env->NewFloatArray(kSizeCount);
    if (result) env->SetFloatArrayRegion(result, 0, kSizeCount, kSizes);
    return result;
}
