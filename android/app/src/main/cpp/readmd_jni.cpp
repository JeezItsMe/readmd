// ReadMD for Android: JNI bridge to the shared core.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The whole document crosses into Kotlin in one byte array, so there is a
// single JNI call per file. Layout (little-endian), read by Core.kt:
//   i32 block count, then per block: u8 kind, u8 level, i32 length, UTF-8 text
#include <jni.h>

#include <cstdint>
#include <string>

#include "readmd/document.h"

namespace {

void put_i32(std::string& out, std::uint32_t v) {
    for (int shift = 0; shift < 32; shift += 8) out += static_cast<char>((v >> shift) & 0xFF);
}

// Text shown for a block. Lists and tables are plain text until they get
// their own drawing.
std::string block_text(const readmd::Block& b) {
    std::string out;
    if (b.marker.present) {
        if (b.marker.task >= 0) {
            out += b.marker.task ? "\xE2\x98\x91 " : "\xE2\x98\x90 ";  // checked, unchecked box
        } else if (b.marker.ordered) {
            out += std::to_string(b.marker.number) + b.marker.delimiter + " ";
        } else {
            out += "\xE2\x80\xA2 ";  // bullet
        }
    }
    if (b.kind != readmd::BlockKind::Table) return out + b.content.text;
    for (const readmd::TableRow& row : b.table.rows) {
        if (!out.empty()) out += '\n';
        for (std::size_t i = 0; i < row.cells.size(); ++i) {
            if (i) out += "  |  ";
            out += row.cells[i].text;
        }
    }
    return out;
}

}  // namespace

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_readmd_app_Core_parse(JNIEnv* env, jobject, jbyteArray utf8) {
    const jsize size = env->GetArrayLength(utf8);
    std::string input(static_cast<std::size_t>(size), '\0');
    env->GetByteArrayRegion(utf8, 0, size, reinterpret_cast<jbyte*>(&input[0]));

    readmd::Document doc;
    if (!readmd::parse_markdown(input.data(), input.size(), doc)) return nullptr;

    std::string out;
    put_i32(out, static_cast<std::uint32_t>(doc.blocks.size()));
    for (const readmd::Block& b : doc.blocks) {
        const std::string text = block_text(b);
        out += static_cast<char>(b.kind);
        out += static_cast<char>(b.level);
        put_i32(out, static_cast<std::uint32_t>(text.size()));
        out += text;
    }

    const jsize length = static_cast<jsize>(out.size());
    jbyteArray result = env->NewByteArray(length);
    if (result) env->SetByteArrayRegion(result, 0, length, reinterpret_cast<const jbyte*>(out.data()));
    return result;
}
