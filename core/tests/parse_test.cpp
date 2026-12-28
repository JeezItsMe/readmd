// ReadMD core tests: sample Markdown in, expected document out.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
//   readmd_parse_test          Markdown structure and UTF-8 handling
//   readmd_parse_test utf16    UTF-16 files (what Windows PowerShell 5.1 ">" writes)
//
// Exit code 0 = everything matched.
#include <cstdio>
#include <cstring>
#include <string>

#include "check.h"
#include "readmd/document.h"

namespace {

int g_failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            std::printf("FAILED line %d: %s\n", __LINE__, #cond);  \
            ++g_failures;                                          \
        }                                                          \
    } while (0)

// Stops a test whose later checks would index past the end.
#define REQUIRE(cond)                                              \
    do {                                                           \
        if (!(cond)) {                                             \
            std::printf("FAILED line %d: %s\n", __LINE__, #cond);  \
            ++g_failures;                                          \
            return;                                                \
        }                                                          \
    } while (0)

readmd::Document parse(const std::string& in) {
    readmd::Document doc;
    CHECK(readmd::parse_markdown(in.data(), in.size(), doc));
    const std::string problem = readmd_test::check_document(doc);
    if (!problem.empty()) {
        std::printf("FAILED: document breaks its rules: %s\n", problem.c_str());
        ++g_failures;
    }
    return doc;
}

// The text covered by the first span that has all of `flags`.
std::string styled(const readmd::Inline& in, unsigned flags) {
    for (const readmd::Span& s : in.spans)
        if ((s.flags & flags) == flags) return in.text.substr(s.start, s.end - s.start);
    return "(no such span)";
}

void headings_and_paragraphs() {
    const readmd::Document d = parse("# One\n\n### Three\n\nfirst line\nsecond line\n");
    REQUIRE(d.blocks.size() == 3);
    CHECK(d.blocks[0].kind == readmd::BlockKind::Heading && d.blocks[0].level == 1);
    CHECK(d.blocks[0].content.text == "One");
    CHECK(d.blocks[1].kind == readmd::BlockKind::Heading && d.blocks[1].level == 3);
    CHECK(d.blocks[2].kind == readmd::BlockKind::Paragraph);
    CHECK(d.blocks[2].content.text == "first line second line");
}

void inline_styles() {
    const readmd::Document d = parse("a **bold** *italic* ~~gone~~ `code` [site](https://example.com) z\n");
    REQUIRE(d.blocks.size() == 1);
    const readmd::Inline& in = d.blocks[0].content;
    CHECK(in.text == "a bold italic gone code site z");
    CHECK(styled(in, readmd::kBold) == "bold");
    CHECK(styled(in, readmd::kItalic) == "italic");
    CHECK(styled(in, readmd::kStrike) == "gone");
    CHECK(styled(in, readmd::kCode) == "code");
    CHECK(styled(in, readmd::kLink) == "site");
    REQUIRE(d.links.size() == 1);
    CHECK(d.links[0] == "https://example.com");
}

void images() {
    const readmd::Document d = parse("![a cat](cat.png) and ![](empty.png)\n");
    REQUIRE(d.blocks.size() == 1);
    REQUIRE(d.links.size() == 2);
    CHECK(d.links[0] == "cat.png" && d.links[1] == "empty.png");
    CHECK(styled(d.blocks[0].content, readmd::kImage) == "a cat");
    int images = 0;
    for (const readmd::Span& s : d.blocks[0].content.spans)
        if (s.flags & readmd::kImage) ++images;
    CHECK(images == 2);  // the one without a description is kept too
}

void lists() {
    const readmd::Document d = parse("3. three\n4. four\n\n- [x] done\n- [ ] open\n");
    REQUIRE(d.blocks.size() == 4);
    CHECK(d.blocks[0].marker.present && d.blocks[0].marker.ordered && d.blocks[0].marker.number == 3);
    CHECK(d.blocks[1].marker.number == 4);
    CHECK(d.blocks[2].marker.present && !d.blocks[2].marker.ordered && d.blocks[2].marker.task == 1);
    CHECK(d.blocks[3].marker.task == 0);
}

void quotes_and_code() {
    const readmd::Document d = parse("> quoted\n\n```c\nint x;\n\nint y;\n```\n\n---\n");
    REQUIRE(d.blocks.size() == 3);
    CHECK(d.blocks[0].containers.size() == 1 && d.blocks[0].containers[0] > 0);
    CHECK(d.blocks[1].kind == readmd::BlockKind::Code);
    CHECK(d.blocks[1].info == "c");
    CHECK(d.blocks[1].content.text == "int x;\n\nint y;");
    CHECK(d.blocks[1].containers.empty());
    CHECK(d.blocks[2].kind == readmd::BlockKind::Rule);
}

void tables() {
    const readmd::Document d = parse("| a | b | c |\n|:--|:-:|--:|\n| 1 | **2** | 3 |\n");
    REQUIRE(d.blocks.size() == 1 && d.blocks[0].kind == readmd::BlockKind::Table);
    const readmd::Table& t = d.blocks[0].table;
    REQUIRE(t.column_count() == 3 && t.rows.size() == 2);
    CHECK(t.align[0] == readmd::Align::Left);
    CHECK(t.align[1] == readmd::Align::Center);
    CHECK(t.align[2] == readmd::Align::Right);
    CHECK(t.rows[0].header && !t.rows[1].header);
    REQUIRE(t.rows[1].cells.size() == 3);
    CHECK(t.rows[1].cells[1].text == "2");
    CHECK(styled(t.rows[1].cells[1], readmd::kBold) == "2");
}

void entities_and_slugs() {
    const readmd::Document d = parse("A &amp; B &#x41; &bogus;\n");
    REQUIRE(d.blocks.size() == 1);
    CHECK(d.blocks[0].content.text == "A & B A &bogus;");
    CHECK(readmd::heading_slug("My Title!") == "my-title");
}

void utf8_input() {
    // A byte-order mark is skipped, not shown.
    readmd::Document d = parse("\xEF\xBB\xBF# Title\r\n\r\ntext\r\n");
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[0].kind == readmd::BlockKind::Heading && d.blocks[0].content.text == "Title");
    CHECK(d.blocks[1].content.text == "text");

    // Non-ASCII text comes through byte for byte (euro, Bangla, emoji).
    const std::string words = "\xE2\x82\xAC \xE0\xA6\xAC\xE0\xA6\xBE \xF0\x9F\x98\x80";
    d = parse(words + "\n");
    REQUIRE(d.blocks.size() == 1);
    CHECK(d.blocks[0].content.text == words);

    // Broken bytes must not stop the rest of the file from showing.
    d = parse("bad \xFF\xC3 byte\n\n# After\n");
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[1].content.text == "After");

    d = parse(std::string("a\0b\n", 4));
    REQUIRE(d.blocks.size() == 1);
    CHECK(d.blocks[0].content.text == "a\xEF\xBF\xBD" "b");
}

// "# Hi €" + a blank line + an emoji (a surrogate pair), in UTF-16.
void utf16_input(bool big_endian) {
    const unsigned units[] = {'#', ' ', 'H', 'i', ' ', 0x20AC, '\r', '\n', '\r', '\n', 0xD83D, 0xDE00, '\r', '\n'};
    std::string in = big_endian ? "\xFE\xFF" : "\xFF\xFE";
    for (unsigned u : units) {
        const char high = static_cast<char>(u >> 8), low = static_cast<char>(u & 0xFF);
        in += big_endian ? high : low;
        in += big_endian ? low : high;
    }
    const readmd::Document d = parse(in);
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[0].kind == readmd::BlockKind::Heading);
    CHECK(d.blocks[0].content.text == "Hi \xE2\x82\xAC");
    CHECK(d.blocks[1].content.text == "\xF0\x9F\x98\x80");
}

void marks_and_scripts() {
    const readmd::Document d = parse("==marked== x^2^ H~2~O ~~gone~~ note[^1]\n\n[^1]: text\n");
    const readmd::Inline& in = d.blocks[0].content;
    CHECK(in.text == "marked x2 H2O gone note[1]");
    CHECK(styled(in, readmd::kHighlight) == "marked");
    CHECK(styled(in, readmd::kSuperscript) == "2");
    CHECK(styled(in, readmd::kSubscript) == "2");
    CHECK(styled(in, readmd::kStrike) == "gone");
    CHECK(styled(in, readmd::kFootnote) == "[1]");
}

void emoji_names() {
    const readmd::Document d = parse(":rocket: :nope: a:b `:rocket:` 10:30\n\n```\n:rocket:\n```\n");
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[0].content.text == "\xF0\x9F\x9A\x80 :nope: a:b :rocket: 10:30");
    CHECK(d.blocks[1].content.text == ":rocket:");
}

void front_matter_block() {
    const readmd::Document d = parse("---\ntitle: One\ntags: [a]\n---\n\n# Head\n");
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[0].kind == readmd::BlockKind::Code && d.blocks[0].info == "yaml");
    CHECK(d.blocks[0].content.text == "title: One\ntags: [a]");
    CHECK(d.blocks[1].content.text == "Head");
    // A divider at the top is not front matter.
    CHECK(parse("---\n\ntext\n").blocks[0].kind == readmd::BlockKind::Rule);
    CHECK(parse("---\ntitle: never closed\n").blocks[0].kind == readmd::BlockKind::Rule);
}

void code_colours() {
    const readmd::Document d = parse("```c\nint x = 42; // why\nputs(\"int\");\n```\n");
    const readmd::Inline& in = d.blocks[0].content;
    CHECK(styled(in, readmd::kSynKeyword) == "int");
    CHECK(styled(in, readmd::kSynNumber) == "42");
    CHECK(styled(in, readmd::kSynComment) == "// why");
    CHECK(styled(in, readmd::kSynString) == "\"int\"");
    CHECK(parse("```unknown\nint x;\n```\n").blocks[0].content.spans.empty());
    for (const char* lang : {"py", "sh", "html", "css", "sql", "rust", "json", "ps1", "bat"})
        parse(std::string("```") + lang + "\n<a b=\"c> 'x # // /* <!-- 1.2 `\n```\n");
}

void html_tags() {
    readmd::Document d = parse("a<br>b <sup>2</sup> <kbd>Esc</kbd> <!-- hidden -->end\n");
    CHECK(d.blocks[0].content.text == "a\nb 2 Esc end");
    CHECK(styled(d.blocks[0].content, readmd::kSuperscript) == "2");
    CHECK(styled(d.blocks[0].content, readmd::kCode) == "Esc");

    d = parse("<p align=\"center\">\n  <a href=\"x.md\"><img src=\"a.png\" alt=\"Logo\"></a>\n</p>\n");
    REQUIRE(d.blocks.size() == 1);
    CHECK(d.blocks[0].kind == readmd::BlockKind::Paragraph);
    CHECK(styled(d.blocks[0].content, readmd::kImage | readmd::kLink) == "Logo");

    d = parse("<details>\n<summary>More</summary>\n\nHidden *text*.\n\n</details>\n\nAfter\n");
    REQUIRE(d.blocks.size() == 3);
    CHECK(d.blocks[0].fold_head == 1 && d.blocks[0].content.text == "More" && d.blocks[0].folds.empty());
    CHECK(d.blocks[1].folds.size() == 1 && d.blocks[2].folds.empty());
    CHECK(d.fold_open.size() == 1 && !d.fold_open[0]);

    // No summary line, never closed, and open from the start.
    d = parse("<details open>\n\nInside\n");
    REQUIRE(d.blocks.size() == 2);
    CHECK(d.blocks[0].fold_head == 1 && d.fold_open[0]);
    CHECK(d.blocks[1].folds.size() == 1);

    // A tag ahead of the first text still applies, and ends with its block.
    d = parse("<p><b>Bold</b> start</p>\n\n<p><i>open\n\nplain\n");
    CHECK(styled(d.blocks[0].content, readmd::kBold) == "Bold");
    CHECK(d.blocks.back().content.text == "plain" && d.blocks.back().content.spans.empty());

    // Anything else is still shown as written.
    d = parse("<table><tr><td>1</td></tr></table>\n");
    CHECK(d.blocks[0].kind == readmd::BlockKind::Code);
    for (const char* bad : {"<", "</", "<a href=\"", "<!--", "<details><summary>", "</details></summary>\n",
                            "<summary>x</summary>", "<p><details></p>"})
        parse(bad);
}

void plain_text() {
    readmd::Document d;
    const std::string s = "# not a heading\r\n*not* italic\r:smile: <b>x</b>\n";
    readmd::parse_plain(s.data(), s.size(), d);
    REQUIRE(d.blocks.size() == 1);
    CHECK(d.plain);
    CHECK(d.blocks[0].content.text == "# not a heading\n*not* italic\n:smile: <b>x</b>");
    CHECK(d.blocks[0].content.spans.empty() && d.links.empty());
    readmd::parse_plain("", 0, d);
    CHECK(d.blocks.empty() && d.plain);
    readmd::parse_markdown("a", 1, d);
    CHECK(!d.plain);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "utf16") == 0) {
        utf16_input(false);
        utf16_input(true);
    } else {
        headings_and_paragraphs();
        inline_styles();
        images();
        lists();
        quotes_and_code();
        tables();
        entities_and_slugs();
        utf8_input();
        marks_and_scripts();
        emoji_names();
        front_matter_block();
        code_colours();
        html_tags();
        plain_text();
    }
    std::printf("%d failure(s)\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
