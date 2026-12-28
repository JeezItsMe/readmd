// The Linux view without a window: find, copy, sections, encodings and pages.
#include <glib.h>

#include <cstdio>
#include <string>

#include "document_file.h"
#include "view.h"

using namespace readmd_linux;

namespace {

int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

void set(DocumentView& view, const std::string& text) {
    readmd::Document doc;
    readmd::parse_markdown(text.data(), text.size(), doc);
    view.set_document(std::move(doc), "/tmp");
    view.layout(800);
    view.realize(0, 600);
}

std::string all(DocumentView& view) {
    view.select_all();
    const std::string out = view.selected_text();
    view.clear_selection();
    return out;
}

}  // namespace

int main() {
    DocumentView view;
    set(view, "# Title\n\nHello **bold** world, Hello again.\n\n| a | b |\n|---|---|\n| 1 | 2 |\n");
    CHECK(all(view) == "Title\n\nHello bold world, Hello again.\n\na\tb\n1\t2");
    CHECK(view.headings().size() == 1);
    CHECK(view.heading_y("title") >= 0);

    CHECK(view.find("hello", true, false, false, 0));
    CHECK(view.selected_text() == "Hello");
    const TextPos first = view.anchor();
    CHECK(view.find("hello", true, false, false, 0));
    CHECK(first < view.anchor());
    CHECK(view.find("hello", false, false, false, 0));
    CHECK(view.anchor() == first);
    view.clear_selection();
    CHECK(!view.find("hello", true, true, false, 0));   // match case
    CHECK(!view.find("Hell", true, false, true, 0));    // whole word
    CHECK(view.find("Ünicode", true, false, false, 0) == false);

    set(view, "Grüße ÄPFEL\n");
    CHECK(view.find("äpfel", true, false, false, 0));
    CHECK(view.selected_text() == "ÄPFEL");

    set(view, "<details><summary>More</summary>\n\nHidden words\n\n</details>\n");
    CHECK(all(view).find("Hidden words") == std::string::npos);
    DocumentView paper;
    view.copy_for_print(paper);  // every section open on paper
    paper.layout(800);
    CHECK(all(paper).find("Hidden words") != std::string::npos);
    view.toggle_fold(1);
    view.layout(800);
    CHECK(all(view).find("Hidden words") != std::string::npos);

    // Bytes that aren't UTF-8 don't reach Pango.
    set(view, std::string("bad \xff\xfe bytes\0here\n", 19));
    CHECK(g_utf8_validate(all(view).c_str(), -1, nullptr));

    // Pages: in order, none taller than asked, and they reach the end.
    std::string longer;
    for (int i = 0; i < 500; ++i) longer += "## Part " + std::to_string(i) + "\n\nSome words to fill a line.\n\n";
    set(view, longer);
    view.copy_for_print(paper);
    paper.paginate_begin(600, 800);
    while (!paper.paginate_step(50)) {}
    const auto& breaks = paper.page_breaks();
    CHECK(breaks.size() > 10);
    for (std::size_t i = 1; i < breaks.size(); ++i) {
        CHECK(breaks[i] > breaks[i - 1]);
        CHECK(breaks[i] - breaks[i - 1] <= 800.01);
    }
    CHECK(breaks.back() >= paper.content_height() - 0.01);

    CHECK(is_markdown_path("/x/a.MD"));
    CHECK(is_plain_text_path("/x/a.log"));
    CHECK(!is_markdown_path("/x/a.sh"));
    CHECK(url_scheme("HTTPS://x") == "https");
    CHECK(url_scheme("a/b.md").empty());

    if (failures) return 1;
    std::puts("view tests passed");
    return 0;
}
