// libFuzzer target: parse arbitrary bytes and check the document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "check.h"
#include "readmd/document.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    readmd::Document doc;
    if (readmd::parse_markdown(reinterpret_cast<const char*>(data), size, doc)) {
        std::string problem = readmd_test::check_document(doc);
        if (!problem.empty()) {
            std::fprintf(stderr, "document check failed: %s\n", problem.c_str());
            std::abort();
        }
    }
    (void)readmd::heading_slug(std::string(reinterpret_cast<const char*>(data), size));
    return 0;
}
