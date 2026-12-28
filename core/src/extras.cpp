// ReadMD shared core: code colouring, emoji names and HTML tags.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "extras.h"

#include <cstring>

namespace readmd {
namespace {

bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_word(char c) { return is_alpha(c) || is_digit(c) || c == '_'; }
char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

std::string lowered(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = lower(c);
    return out;
}

// ---- Code colouring ----

constexpr std::size_t kMaxColoured = 200 * 1024;

struct Language {
    const char* names;     // space separated, as written after ```
    const char* line;      // line comment, or null
    const char* line2;     // a second line comment, or null
    const char* open;      // block comment, or null
    const char* close;
    const char* quotes;    // characters that start a string
    bool any_case;         // keywords match in any case
    const char* keywords;  // space separated
};

const Language kLanguages[] = {
    {"c h cpp c++ cc cxx hpp cs csharp c# java kotlin kt swift go golang rust rs dart scala objc", "//", nullptr,
     "/*", "*/", "\"'", false,
     "abstract as async await auto bool boolean break byte case catch char class companion const constexpr continue "
     "crate data decltype def default defer delete do double dyn else enum explicit export extends extern false final "
     "finally float fn for foreach friend from fun func go goto guard if impl implements import in inline instanceof "
     "int interface internal is let long loop match mod move mut namespace new nil noexcept not null nullptr object "
     "operator or override package private protected pub public readonly ref register return sealed self select short "
     "signed sizeof static string struct super switch synchronized template this throw throws trait true try type "
     "typedef typename union unsafe unsigned use using val var virtual void volatile when where while yield"},
    {"js javascript jsx ts typescript tsx mjs cjs", "//", nullptr, "/*", "*/", "\"'`", false,
     "any as async await boolean break case catch class const continue debugger declare default delete do else enum "
     "export extends false finally for from function get if implements import in instanceof interface keyof let new "
     "null number of private protected public readonly return set static string super switch this throw true try type "
     "typeof undefined var void while with yield"},
    {"py python python3", "#", nullptr, nullptr, nullptr, "\"'", false,
     "False None True and as assert async await break class continue def del elif else except finally for from global "
     "if import in is lambda match case nonlocal not or pass raise return self try while with yield"},
    {"rb ruby", "#", nullptr, nullptr, nullptr, "\"'", false,
     "alias and begin break case class def defined do else elsif end ensure false for if in module next nil not or "
     "redo require rescue retry return self super then true undef unless until when while yield"},
    {"php", "//", "#", "/*", "*/", "\"'", false,
     "abstract and array as break case catch class clone const continue declare default do echo else elseif empty "
     "enum extends false final finally fn for foreach function global goto if implements include instanceof interface "
     "isset match namespace new null or print private protected public readonly require return static switch throw "
     "trait true try unset use var while xor yield"},
    {"sh bash shell zsh console dockerfile makefile make", "#", nullptr, nullptr, nullptr, "\"'", false,
     "case cd do done echo elif else esac exit export fi for function if in local read return set shift source then "
     "unset until while FROM RUN COPY CMD ENV WORKDIR ENTRYPOINT EXPOSE ARG"},
    {"powershell ps1 pwsh ps", "#", nullptr, "<#", "#>", "\"'", true,
     "begin break catch class continue data do else elseif end enum exit filter finally for foreach from function if "
     "in param process return switch throw trap try until using while"},
    {"sql", "--", nullptr, "/*", "*/", "\"'", true,
     "add all alter and as asc between by case check column constraint create cross database default delete desc "
     "distinct drop else end exists foreign from full group having in index inner insert into is join key left like "
     "limit not null offset on or order outer primary references right select set table then top union unique update "
     "values view when where with"},
    {"json jsonc json5", "//", nullptr, "/*", "*/", "\"", false, "true false null"},
    {"yaml yml", "#", nullptr, nullptr, nullptr, "\"'", false, "true false null yes no on off"},
    {"toml ini conf properties", "#", ";", nullptr, nullptr, "\"'", false, "true false"},
    {"cmd bat batch", "::", "rem ", nullptr, nullptr, "\"", true,
     "call cd copy del echo else exit for goto if in not set setlocal endlocal shift start"},
    {"css scss less", nullptr, nullptr, "/*", "*/", "\"'", false, "important media import supports keyframes"},
    {"html xml svg xaml vue", nullptr, nullptr, "<!--", "-->", "\"'", false, ""},
};

// True if `word` is one of the space separated words in `list`.
bool in_list(const char* list, const std::string& word, bool any_case) {
    for (const char* p = list; *p;) {
        const char* end = std::strchr(p, ' ');
        const std::size_t n = end ? static_cast<std::size_t>(end - p) : std::strlen(p);
        if (n == word.size()) {
            std::size_t i = 0;
            while (i < n && (any_case ? lower(p[i]) == lower(word[i]) : p[i] == word[i])) ++i;
            if (i == n) return true;
        }
        p += n;
        while (*p == ' ') ++p;
    }
    return false;
}

bool starts(const std::string& s, std::size_t pos, const char* what) {
    if (!what) return false;
    for (std::size_t i = 0; what[i]; ++i)
        if (pos + i >= s.size() || lower(s[pos + i]) != what[i]) return false;
    return true;
}

void add(std::vector<Span>& spans, std::size_t start, std::size_t end, unsigned flags) {
    Span s;
    s.start = static_cast<std::uint32_t>(start);
    s.end = static_cast<std::uint32_t>(end);
    s.flags = flags;
    spans.push_back(s);
}

// ---- Emoji ----

struct Emoji {
    const char* name;
    const char* text;
};

// The common GitHub names. Others stay as written.
const Emoji kEmoji[] = {
    {"smile", "\U0001F604"}, {"smiley", "\U0001F603"}, {"grinning", "\U0001F600"}, {"grin", "\U0001F601"},
    {"laughing", "\U0001F606"}, {"joy", "\U0001F602"}, {"rofl", "\U0001F923"}, {"sweat_smile", "\U0001F605"},
    {"wink", "\U0001F609"}, {"blush", "\U0001F60A"}, {"innocent", "\U0001F607"}, {"slightly_smiling_face", "\U0001F642"},
    {"upside_down_face", "\U0001F643"}, {"heart_eyes", "\U0001F60D"}, {"kissing_heart", "\U0001F618"},
    {"yum", "\U0001F60B"}, {"stuck_out_tongue", "\U0001F61B"}, {"sunglasses", "\U0001F60E"},
    {"nerd_face", "\U0001F913"}, {"thinking", "\U0001F914"}, {"neutral_face", "\U0001F610"},
    {"expressionless", "\U0001F611"}, {"smirk", "\U0001F60F"}, {"unamused", "\U0001F612"},
    {"roll_eyes", "\U0001F644"}, {"grimacing", "\U0001F62C"}, {"relieved", "\U0001F60C"}, {"pensive", "\U0001F614"},
    {"sleepy", "\U0001F62A"}, {"sleeping", "\U0001F634"}, {"mask", "\U0001F637"}, {"dizzy_face", "\U0001F635"},
    {"exploding_head", "\U0001F92F"}, {"partying_face", "\U0001F973"}, {"confused", "\U0001F615"},
    {"worried", "\U0001F61F"}, {"slightly_frowning_face", "\U0001F641"}, {"open_mouth", "\U0001F62E"},
    {"astonished", "\U0001F632"}, {"flushed", "\U0001F633"}, {"pleading_face", "\U0001F97A"}, {"cry", "\U0001F622"},
    {"sob", "\U0001F62D"}, {"scream", "\U0001F631"}, {"sweat", "\U0001F613"}, {"tired_face", "\U0001F62B"},
    {"triumph", "\U0001F624"}, {"rage", "\U0001F621"}, {"angry", "\U0001F620"}, {"skull", "\U0001F480"},
    {"poop", "\U0001F4A9"}, {"clown_face", "\U0001F921"}, {"ghost", "\U0001F47B"}, {"alien", "\U0001F47D"},
    {"robot", "\U0001F916"}, {"see_no_evil", "\U0001F648"}, {"+1", "\U0001F44D"}, {"thumbsup", "\U0001F44D"},
    {"-1", "\U0001F44E"}, {"thumbsdown", "\U0001F44E"}, {"ok_hand", "\U0001F44C"}, {"clap", "\U0001F44F"},
    {"wave", "\U0001F44B"}, {"raised_hands", "\U0001F64C"}, {"pray", "\U0001F64F"}, {"handshake", "\U0001F91D"},
    {"muscle", "\U0001F4AA"}, {"point_up", "\u261D\uFE0F"}, {"point_down", "\U0001F447"},
    {"point_left", "\U0001F448"}, {"point_right", "\U0001F449"}, {"raised_hand", "\u270B"}, {"v", "\u270C\uFE0F"},
    {"crossed_fingers", "\U0001F91E"}, {"eyes", "\U0001F440"}, {"brain", "\U0001F9E0"}, {"shrug", "\U0001F937"},
    {"facepalm", "\U0001F926"}, {"bust_in_silhouette", "\U0001F464"}, {"busts_in_silhouette", "\U0001F465"},
    {"technologist", "\U0001F9D1\u200D\U0001F4BB"}, {"heart", "\u2764\uFE0F"}, {"broken_heart", "\U0001F494"},
    {"blue_heart", "\U0001F499"}, {"green_heart", "\U0001F49A"}, {"yellow_heart", "\U0001F49B"},
    {"purple_heart", "\U0001F49C"}, {"sparkling_heart", "\U0001F496"}, {"100", "\U0001F4AF"}, {"boom", "\U0001F4A5"},
    {"fire", "\U0001F525"}, {"sparkles", "\u2728"}, {"star", "\u2B50"}, {"star2", "\U0001F31F"},
    {"zap", "\u26A1"}, {"tada", "\U0001F389"}, {"confetti_ball", "\U0001F38A"}, {"balloon", "\U0001F388"},
    {"gift", "\U0001F381"}, {"trophy", "\U0001F3C6"}, {"medal_sports", "\U0001F3C5"}, {"dart", "\U0001F3AF"},
    {"rocket", "\U0001F680"}, {"airplane", "\u2708\uFE0F"}, {"car", "\U0001F697"}, {"bike", "\U0001F6B2"},
    {"ship", "\U0001F6A2"}, {"construction", "\U0001F6A7"}, {"rotating_light", "\U0001F6A8"},
    {"warning", "\u26A0\uFE0F"}, {"no_entry", "\u26D4"}, {"no_entry_sign", "\U0001F6AB"}, {"stop_sign", "\U0001F6D1"},
    {"white_check_mark", "\u2705"}, {"heavy_check_mark", "\u2714\uFE0F"}, {"ballot_box_with_check", "\u2611\uFE0F"},
    {"x", "\u274C"}, {"negative_squared_cross_mark", "\u274E"}, {"question", "\u2753"}, {"grey_question", "\u2754"},
    {"exclamation", "\u2757"}, {"bangbang", "\u203C\uFE0F"}, {"information_source", "\u2139\uFE0F"},
    {"red_circle", "\U0001F534"}, {"orange_circle", "\U0001F7E0"}, {"yellow_circle", "\U0001F7E1"},
    {"green_circle", "\U0001F7E2"}, {"large_blue_circle", "\U0001F535"}, {"white_circle", "\u26AA"},
    {"black_circle", "\u26AB"}, {"arrow_right", "\u27A1\uFE0F"}, {"arrow_left", "\u2B05\uFE0F"},
    {"arrow_up", "\u2B06\uFE0F"}, {"arrow_down", "\u2B07\uFE0F"}, {"arrows_counterclockwise", "\U0001F504"},
    {"recycle", "\u267B\uFE0F"}, {"heavy_plus_sign", "\u2795"}, {"heavy_minus_sign", "\u2796"},
    {"bulb", "\U0001F4A1"}, {"mag", "\U0001F50D"}, {"lock", "\U0001F512"}, {"unlock", "\U0001F513"},
    {"key", "\U0001F511"}, {"bell", "\U0001F514"}, {"bookmark", "\U0001F516"}, {"link", "\U0001F517"},
    {"paperclip", "\U0001F4CE"}, {"pushpin", "\U0001F4CC"}, {"round_pushpin", "\U0001F4CD"},
    {"scissors", "\u2702\uFE0F"}, {"memo", "\U0001F4DD"}, {"pencil", "\U0001F4DD"}, {"pencil2", "\u270F\uFE0F"},
    {"book", "\U0001F4D6"}, {"books", "\U0001F4DA"}, {"notebook", "\U0001F4D3"}, {"page_facing_up", "\U0001F4C4"},
    {"clipboard", "\U0001F4CB"}, {"calendar", "\U0001F4C6"}, {"date", "\U0001F4C5"}, {"file_folder", "\U0001F4C1"},
    {"open_file_folder", "\U0001F4C2"}, {"card_index", "\U0001F4C7"}, {"chart_with_upwards_trend", "\U0001F4C8"},
    {"chart_with_downwards_trend", "\U0001F4C9"}, {"bar_chart", "\U0001F4CA"}, {"email", "\U0001F4E7"},
    {"envelope", "\u2709\uFE0F"}, {"inbox_tray", "\U0001F4E5"}, {"outbox_tray", "\U0001F4E4"},
    {"package", "\U0001F4E6"}, {"mega", "\U0001F4E3"}, {"loudspeaker", "\U0001F4E2"}, {"speech_balloon", "\U0001F4AC"},
    {"phone", "\u260E\uFE0F"}, {"iphone", "\U0001F4F1"}, {"computer", "\U0001F4BB"}, {"desktop_computer", "\U0001F5A5\uFE0F"},
    {"keyboard", "\u2328\uFE0F"}, {"printer", "\U0001F5A8\uFE0F"}, {"floppy_disk", "\U0001F4BE"}, {"cd", "\U0001F4BF"},
    {"camera", "\U0001F4F7"}, {"movie_camera", "\U0001F3A5"}, {"tv", "\U0001F4FA"}, {"battery", "\U0001F50B"},
    {"electric_plug", "\U0001F50C"}, {"wrench", "\U0001F527"}, {"hammer", "\U0001F528"},
    {"hammer_and_wrench", "\U0001F6E0\uFE0F"}, {"gear", "\u2699\uFE0F"}, {"nut_and_bolt", "\U0001F529"},
    {"test_tube", "\U0001F9EA"}, {"microscope", "\U0001F52C"}, {"telescope", "\U0001F52D"}, {"shield", "\U0001F6E1\uFE0F"},
    {"bug", "\U0001F41B"}, {"ant", "\U0001F41C"}, {"bee", "\U0001F41D"}, {"snail", "\U0001F40C"}, {"snake", "\U0001F40D"},
    {"turtle", "\U0001F422"}, {"penguin", "\U0001F427"}, {"whale", "\U0001F433"}, {"dog", "\U0001F436"},
    {"cat", "\U0001F431"}, {"seedling", "\U0001F331"}, {"evergreen_tree", "\U0001F332"}, {"deciduous_tree", "\U0001F333"},
    {"herb", "\U0001F33F"}, {"four_leaf_clover", "\U0001F340"}, {"rose", "\U0001F339"}, {"sunflower", "\U0001F33B"},
    {"earth_africa", "\U0001F30D"}, {"earth_americas", "\U0001F30E"}, {"earth_asia", "\U0001F30F"},
    {"globe_with_meridians", "\U0001F310"}, {"sunny", "\u2600\uFE0F"}, {"cloud", "\u2601\uFE0F"},
    {"snowflake", "\u2744\uFE0F"}, {"rainbow", "\U0001F308"}, {"crescent_moon", "\U0001F319"}, {"apple", "\U0001F34E"},
    {"pizza", "\U0001F355"}, {"coffee", "\u2615"}, {"tea", "\U0001F375"}, {"beer", "\U0001F37A"},
    {"cake", "\U0001F370"}, {"birthday", "\U0001F382"}, {"cookie", "\U0001F36A"}, {"art", "\U0001F3A8"},
    {"musical_note", "\U0001F3B5"}, {"video_game", "\U0001F3AE"}, {"soccer", "\u26BD"}, {"house", "\U0001F3E0"},
    {"office", "\U0001F3E2"}, {"school", "\U0001F3EB"}, {"hospital", "\U0001F3E5"}, {"bank", "\U0001F3E6"},
    {"moneybag", "\U0001F4B0"}, {"money_with_wings", "\U0001F4B8"}, {"dollar", "\U0001F4B5"},
    {"credit_card", "\U0001F4B3"}, {"gem", "\U0001F48E"}, {"crown", "\U0001F451"}, {"label", "\U0001F3F7\uFE0F"},
    {"hourglass", "\u231B"}, {"watch", "\u231A"}, {"alarm_clock", "\u23F0"}, {"stopwatch", "\u23F1\uFE0F"},
};

}  // namespace

void highlight_code(const std::string& language, const std::string& text, std::vector<Span>& spans) {
    if (language.empty() || text.size() > kMaxColoured) return;
    const std::string name = lowered(language);
    const Language* lang = nullptr;
    for (const Language& l : kLanguages)
        if (in_list(l.names, name, false)) {
            lang = &l;
            break;
        }
    if (!lang) return;
    const bool markup = lang->open && std::strcmp(lang->open, "<!--") == 0;

    const std::size_t n = text.size();
    bool in_tag = false;  // markup only: between '<' and '>'
    for (std::size_t i = 0; i < n;) {
        const char c = text[i];
        if (starts(text, i, lang->open)) {
            std::size_t end = text.find(lang->close, i + std::strlen(lang->open));
            end = end == std::string::npos ? n : end + std::strlen(lang->close);
            add(spans, i, end, kSynComment);
            i = end;
        } else if ((starts(text, i, lang->line) || starts(text, i, lang->line2)) &&
                   // "#" inside a word is not a comment: $#, a#b.
                   (c != '#' || i == 0 || text[i - 1] == ' ' || text[i - 1] == '\t' || text[i - 1] == '\n')) {
            std::size_t end = text.find('\n', i);
            if (end == std::string::npos) end = n;
            add(spans, i, end, kSynComment);
            i = end;
        } else if (std::strchr(lang->quotes, c) && c && (!markup || in_tag)) {
            std::size_t end = i + 1;
            // A string ends at its quote, or at the end of the line.
            while (end < n && text[end] != c && (text[end] != '\n' || c == '`')) {
                if (text[end] == '\\' && end + 1 < n && !markup) ++end;
                ++end;
            }
            if (end < n && text[end] == c) {
                add(spans, i, end + 1, kSynString);
                i = end + 1;
            } else if (c == '\'') {
                ++i;  // an apostrophe, or a Rust lifetime
            } else {
                add(spans, i, end, kSynString);
                i = end;
            }
        } else if (markup && c == '<') {
            std::size_t end = i + 1;
            while (end < n && (is_word(text[end]) || text[end] == '/' || text[end] == ':' || text[end] == '-' ||
                               text[end] == '!' || text[end] == '?'))
                ++end;
            add(spans, i, end, kSynKeyword);
            in_tag = true;
            i = end;
        } else if (markup && c == '>') {
            add(spans, i, i + 1, kSynKeyword);
            in_tag = false;
            ++i;
        } else if (is_alpha(c) || c == '_') {
            std::size_t end = i + 1;
            while (end < n && is_word(text[end])) ++end;
            if (!markup && in_list(lang->keywords, text.substr(i, end - i), lang->any_case))
                add(spans, i, end, kSynKeyword);
            i = end;
        } else if (is_digit(c) && !markup) {
            std::size_t end = i + 1;
            while (end < n && (is_word(text[end]) || text[end] == '.')) ++end;
            add(spans, i, end, kSynNumber);
            i = end;
        } else {
            ++i;
        }
    }
}

void replace_emoji(const char* s, std::size_t n, std::string& out) {
    std::size_t i = 0;
    while (i < n) {
        const char* colon = static_cast<const char*>(std::memchr(s + i, ':', n - i));
        if (!colon) break;
        const std::size_t at = static_cast<std::size_t>(colon - s);
        out.append(s + i, at - i);
        std::size_t end = at + 1;
        while (end < n && (is_word(s[end]) || s[end] == '+' || s[end] == '-')) ++end;
        const char* found = nullptr;
        if (end < n && s[end] == ':' && end > at + 1) {
            const std::size_t len = end - at - 1;
            for (const Emoji& e : kEmoji)
                if (std::strlen(e.name) == len && std::memcmp(e.name, s + at + 1, len) == 0) {
                    found = e.text;
                    break;
                }
        }
        if (found) {
            out += found;
            i = end + 1;
        } else {
            out += ':';
            i = at + 1;
        }
    }
    out.append(s + i, n - i);
}

std::size_t read_html_tag(const std::string& s, std::size_t pos, HtmlTag& tag) {
    const std::size_t n = s.size();
    if (pos >= n || s[pos] != '<') return 0;
    tag = HtmlTag();
    if (s.compare(pos, 4, "<!--") == 0) {
        const std::size_t end = s.find("-->", pos + 4);
        tag.name = "!--";
        return end == std::string::npos ? n : end + 3;
    }
    std::size_t i = pos + 1;
    if (i < n && s[i] == '/') {
        tag.closing = true;
        ++i;
    }
    while (i < n && (is_alpha(s[i]) || (is_digit(s[i]) && !tag.name.empty()))) tag.name += lower(s[i++]);
    if (tag.name.empty()) return 0;
    // Attributes. Quoted values may hold '>'.
    while (i < n && s[i] != '>') {
        if (!is_alpha(s[i])) {
            ++i;
            continue;
        }
        std::string key, value;
        while (i < n && (is_word(s[i]) || s[i] == '-' || s[i] == ':')) key += lower(s[i++]);
        if (i < n && s[i] == '=') {
            ++i;
            if (i < n && (s[i] == '"' || s[i] == '\'')) {
                const char quote = s[i++];
                while (i < n && s[i] != quote) value += s[i++];
                if (i < n) ++i;
            } else {
                while (i < n && s[i] != ' ' && s[i] != '>' && s[i] != '\n') value += s[i++];
            }
        }
        if (key == "href") tag.href = value;
        if (key == "src") tag.src = value;
        if (key == "alt") tag.alt = value;
        if (key == "open") tag.open_attribute = true;
    }
    return i < n ? i + 1 : 0;
}

}  // namespace readmd
