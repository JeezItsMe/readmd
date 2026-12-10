// ReadMD core stress test: hostile and huge inputs must never crash, hang or
// produce a document that breaks the promises in document.h.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
//   readmd_stress [scale]      scale 1 (default) is a quick run; 4+ is thorough.
//
// Exit code 0 = all good. The program prints one line per case with its time.
// Run it under AddressSanitizer/UBSan in CI (see .github/workflows/core.yml).
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "readmd/document.h"

namespace {

// Seeds: every feature the parser knows, so mutations hit every code path.
const char kSeed[] =
    "---\ntitle: x\n---\n"
    "# Heading *one* with `code` and [a link](https://example.com \"title\")\n\n"
    "Setext heading\n==============\n\n"
    "Paragraph with **bold**, *italic*, ~~strike~~, ***both***, `code`, <b>html</b>, &amp; &#x1F600; &bogus;\n"
    "a hard  \nbreak and a backslash\\\nbreak. Autolink <https://a.b/c> and https://bare.example/x.\n\n"
    "![alt text](pic.png \"t\") ![](empty.png) [![nested](p.png)](https://x.y)\n\n"
    "- item one\n- item two\n  - nested a\n    - deeper\n  - nested b\n- [x] done\n- [ ] open\n\n"
    "1. first\n2. second\n   1) inner\n   2) inner\n10. tenth\n\n"
    "> quote line\n> > nested quote\n> - list in quote\n>\n> > [!NOTE]\n> > Note body\n\n"
    "```c\nint main(void) { return 0; }\n```\n\n    indented code\n\n"
    "~~~\ntilde fence\n~~~\n\n"
    "| a | b | c |\n|:--|:-:|--:|\n| 1 | 2 | 3 |\n| `x\\|y` | **b** | [l](u) |\n| short |\n\n"
    "***\n---\n___\n\n"
    "Footnote ref[^1] and [ref link][r] and [collapsed][] and [shortcut].\n\n"
    "[^1]: The footnote.\n[r]: https://ref.example/ \"Ref\"\n[collapsed]: /c\n[shortcut]: /s\n\n"
    "<div>\nraw *html* block\n</div>\n\n"
    "Term with \xE2\x82\xAC \xF0\x9F\x98\x80 \xD0\x96 \xE6\x97\xA5\xE6\x9C\xAC and a tab\there.\r\nCRLF line\r\n";

struct Rng {
    std::uint64_t s;
    explicit Rng(std::uint64_t seed) : s(seed ? seed : 0x9E3779B97F4A7C15ull) {}
    std::uint64_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
    std::size_t below(std::size_t n) { return n ? static_cast<std::size_t>(next() % n) : 0; }
};

const char* const kBits[] = {"[", "]", "(", ")", "![", "*", "**", "_", "__", "`", "```", "~~", ">", "- ", "1. ", "|",
                             "\n", "\n\n", "\t", "    ", "#", "# ", "<", ">", "</", "<!--", "-->", "&", "&#", "&#x",
                             ";", "\\", "\xFF", "\xC3", "\xE2\x82", "\xF0\x9F", "\xED\xA0\x80", "\xF4\x90\x80\x80",
                             "[^1]", "[^1]:", "[x]", "| - |", "\r", "\r\n", " ", "http://",
                             "<http://", "[!NOTE]"};

std::string mutate(const std::string& in, Rng& r) {
    std::string s = in;
    int n = 1 + static_cast<int>(r.below(8));
    for (int i = 0; i < n; ++i) {
        switch (r.below(7)) {
        case 0:  // flip a byte
            if (!s.empty()) s[r.below(s.size())] = static_cast<char>(r.next());
            break;
        case 1:  // delete a range
            if (!s.empty()) {
                std::size_t a = r.below(s.size()), len = 1 + r.below(40);
                s.erase(a, len);
            }
            break;
        case 2: {  // insert a token
            const std::size_t k = sizeof(kBits) / sizeof(kBits[0]);
            std::string bit = r.below(40) == 0 ? std::string("\0", 1) : std::string(kBits[r.below(k)]);
            s.insert(r.below(s.size() + 1), bit);
            break;
        }
        case 3:  // duplicate a range
            if (!s.empty()) {
                std::size_t a = r.below(s.size()), len = 1 + r.below(200);
                std::string piece = s.substr(a, len);
                s.insert(r.below(s.size() + 1), piece);
            }
            break;
        case 4:  // truncate
            if (!s.empty()) s.resize(r.below(s.size()));
            break;
        case 5:  // swap two ranges
            if (s.size() > 4) {
                std::size_t a = r.below(s.size() - 2), b = r.below(s.size() - 2);
                std::swap(s[a], s[b]);
            }
            break;
        default:  // repeat a token many times
        {
            const std::size_t k = sizeof(kBits) / sizeof(kBits[0]);
            std::string bit = kBits[r.below(k)], many;
            std::size_t times = 2 + r.below(300);
            for (std::size_t t = 0; t < times; ++t) many += bit;
            s.insert(r.below(s.size() + 1), many);
            break;
        }
        }
    }
    return s;
}

std::string repeat(const std::string& unit, std::size_t times) {
    std::string out;
    out.reserve(unit.size() * times);
    for (std::size_t i = 0; i < times; ++i) out += unit;
    return out;
}

using Clock = std::chrono::steady_clock;
int g_failures = 0;
double g_slowest = 0;

// Parses one input, checks the result, reports the time.
void run_case(const char* name, const std::string& input, double max_seconds) {
    auto t0 = Clock::now();
    readmd::Document doc;
    bool ok = readmd::parse_markdown(input.data(), input.size(), doc);
    double parse_s = std::chrono::duration<double>(Clock::now() - t0).count();
    std::string problem;
    if (ok) problem = readmd_test::check_document(doc);
    double total_s = std::chrono::duration<double>(Clock::now() - t0).count();
    if (total_s > g_slowest) g_slowest = total_s;
    const char* verdict = "ok";
    if (!problem.empty()) {
        verdict = "FAIL (document breaks its rules)";
        ++g_failures;
    } else if (total_s > max_seconds) {
        verdict = "FAIL (too slow)";
        ++g_failures;
    }
    std::printf("%-34s %9zu bytes  %7.3f s parse  %7.3f s total  %zu blocks  %s\n", name, input.size(), parse_s, total_s,
                doc.blocks.size(), verdict);
    if (!problem.empty()) std::printf("    -> %s\n", problem.c_str());
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    int scale = argc > 1 ? std::max(1, std::atoi(argv[1])) : 1;
    const std::string seed = kSeed;
    // The time limits are generous: sanitizers make everything 3-10x slower.
    const double kFast = 10.0, kSlow = 30.0;

    run_case("seed document", seed, kFast);
    run_case("empty", std::string(), kFast);
    run_case("one NUL byte", std::string("\0", 1), kFast);
    run_case("only newlines", repeat("\n", 100000), kFast);
    run_case("UTF-8 BOM only", "\xEF\xBB\xBF", kFast);
    run_case("BOM + text", "\xEF\xBB\xBF# Title\n\ntext", kFast);
    run_case("UTF-16 LE bytes", std::string("\xFF\xFE#\0 \0T\0i\0t\0l\0e\0\n\0", 18), kFast);
    {
        std::string all;
        for (int i = 0; i < 256; ++i) all += static_cast<char>(i);
        run_case("all 256 byte values", repeat(all, 40), kFast);
    }

    // Depth bombs and quadratic traps.
    const std::size_t big = 20000 * static_cast<std::size_t>(scale);
    run_case("nested quotes", repeat(">", big) + " x\n", kSlow);
    run_case("nested quotes, spaced", repeat("> ", big) + "x\n", kSlow);
    {
        std::string s;
        for (std::size_t i = 0; i < 3000 * static_cast<std::size_t>(scale); ++i) s += std::string(i % 200, ' ') + "- item\n";
        run_case("nested bullet lists", s, kSlow);
    }
    {
        std::string s;
        for (std::size_t i = 0; i < 2000 * static_cast<std::size_t>(scale); ++i) s += std::string(i % 100, ' ') + "1. n\n";
        run_case("nested numbered lists", s, kSlow);
    }
    run_case("open brackets", repeat("[", big), kSlow);
    run_case("open brackets and parens", repeat("[a](", big), kSlow);
    run_case("open images", repeat("![", big), kSlow);
    run_case("nested emphasis markers", repeat("*a ", big), kSlow);
    run_case("underscore runs", repeat("_", big * 5), kSlow);
    run_case("backtick runs", repeat("`", big * 5), kSlow);
    run_case("alternating backticks", repeat("` ``", big), kSlow);
    run_case("tildes", repeat("~", big * 5), kSlow);
    run_case("many link refs, no defs", repeat("[a][b] ", big), kSlow);
    run_case("many link defs", repeat("[a]: /u\n", big), kSlow);
    run_case("angle brackets", repeat("<", big * 5), kSlow);
    run_case("unclosed html comments", repeat("<!-- ", big), kSlow);
    run_case("entities", repeat("&#xFFFFFFFFFF; &#99999999999; &#0; &bogus; &", big / 4), kSlow);
    run_case("pipes without table", repeat("|", big * 5), kSlow);
    run_case("many emphasis closers", repeat("a*", big) + repeat("*a", big), kSlow);

    // Huge but valid documents.
    run_case("very long single line", std::string(2000000 * static_cast<std::size_t>(scale), 'x'), kSlow);
    run_case("very long line of words", repeat("word ", 400000 * static_cast<std::size_t>(scale)), kSlow);
    run_case("100k paragraphs", repeat("para\n\n", 50000 * static_cast<std::size_t>(scale)), kSlow);
    run_case("100k headings", repeat("# h\n", 50000 * static_cast<std::size_t>(scale)), kSlow);
    run_case("many list items", repeat("- x\n", 100000 * static_cast<std::size_t>(scale)), kSlow);
    run_case("many links", repeat("[a](http://x/y) ", 50000 * static_cast<std::size_t>(scale)), kSlow);
    {
        std::string t = "| a | b | c | d |\n|---|---|---|---|\n";
        t += repeat("| 1 | 2 | 3 | 4 |\n", 40000 * static_cast<std::size_t>(scale));
        run_case("big table", t, kSlow);
    }
    {
        std::string t = repeat("| a ", 3000) + "|\n" + repeat("|---", 3000) + "|\n" + repeat(repeat("| x ", 3000) + "|\n", 100);
        run_case("very wide table", t, kSlow);
    }
    run_case("huge code block", "```\n" + repeat("code line\n", 200000 * static_cast<std::size_t>(scale)) + "```\n", kSlow);
    run_case("seed x 2000", repeat(seed, 2000 * static_cast<std::size_t>(scale)), kSlow);

    // Random mutations of the seed.
    Rng rng(12345);
    int iterations = 6000 * scale;
    auto t0 = Clock::now();
    for (int i = 0; i < iterations; ++i) {
        std::string input = mutate(seed, rng);
        if (i % 7 == 0) input = mutate(input, rng);
        readmd::Document doc;
        bool ok = readmd::parse_markdown(input.data(), input.size(), doc);
        std::string problem = ok ? readmd_test::check_document(doc) : std::string();
        if (!problem.empty()) {
            ++g_failures;
            std::printf("mutation %d FAILED: %s\n   input (%zu bytes): ", i, problem.c_str(), input.size());
            for (unsigned char c : input.substr(0, 300)) std::printf(c >= 32 && c < 127 ? "%c" : "\\x%02X", c);
            std::printf("\n");
            if (g_failures > 10) break;
        }
    }
    std::printf("%d random mutations in %.1f s\n", iterations,
                std::chrono::duration<double>(Clock::now() - t0).count());

    // Pure random bytes, and random bytes biased to markdown punctuation.
    for (int i = 0; i < 1500 * scale; ++i) {
        std::string input;
        std::size_t len = rng.below(3000);
        const char punct[] = "[]()*_`~>-#|<>&!\\\n \t0123456789.:";
        for (std::size_t k = 0; k < len; ++k)
            input += (i % 2) ? static_cast<char>(rng.next()) : punct[rng.below(sizeof(punct) - 1)];
        readmd::Document doc;
        bool ok = readmd::parse_markdown(input.data(), input.size(), doc);
        std::string problem = ok ? readmd_test::check_document(doc) : std::string();
        if (!problem.empty()) {
            ++g_failures;
            std::printf("random input %d FAILED: %s\n", i, problem.c_str());
            if (g_failures > 10) break;
        }
    }

    // heading_slug on hostile text.
    for (int i = 0; i < 2000 * scale; ++i) {
        std::string s;
        std::size_t len = rng.below(200);
        for (std::size_t k = 0; k < len; ++k) s += static_cast<char>(rng.next());
        (void)readmd::heading_slug(s);
    }

    std::printf("\nslowest case: %.3f s, failures: %d\n", g_slowest, g_failures);
    return g_failures == 0 ? 0 : 1;
}
