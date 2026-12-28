// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "settings.h"

#include <algorithm>

namespace readmd_linux {

namespace {
constexpr const char* kGroup = "ReadMD";
}

Settings& settings() {
    static Settings s;
    return s;
}

std::string Settings::path() {
    char* p = g_build_filename(g_get_user_config_dir(), "readmd", "settings.ini", nullptr);
    std::string out = p;
    g_free(p);
    return out;
}

void Settings::load() {
    if (!keys_) keys_ = g_key_file_new();
    g_key_file_load_from_file(keys_, path().c_str(), G_KEY_FILE_NONE, nullptr);  // none yet is fine
}

void Settings::save() const {
    char* dir = g_path_get_dirname(path().c_str());
    g_mkdir_with_parents(dir, 0700);
    g_free(dir);
    g_key_file_save_to_file(keys_, path().c_str(), nullptr);
}

int Settings::get(const char* key, int fallback) const {
    GError* error = nullptr;
    const int value = g_key_file_get_integer(keys_, kGroup, key, &error);
    if (!error) return value;
    g_error_free(error);
    return fallback;
}

void Settings::set(const char* key, int value) {
    g_key_file_set_integer(keys_, kGroup, key, value);
    save();
}

std::vector<std::string> Settings::recent() const {
    std::vector<std::string> out;
    gsize n = 0;
    if (char** list = g_key_file_get_string_list(keys_, kGroup, "Recent", &n, nullptr)) {
        for (gsize i = 0; i < n && i < kMaxRecent; ++i) out.emplace_back(list[i]);
        g_strfreev(list);
    }
    return out;
}

void Settings::store_recent(const std::vector<std::string>& list) {
    std::vector<const char*> raw;
    for (const std::string& s : list) raw.push_back(s.c_str());
    g_key_file_set_string_list(keys_, kGroup, "Recent", raw.data(), raw.size());
    save();
}

void Settings::add_recent(const std::string& file) {
    std::vector<std::string> list = recent();
    list.erase(std::remove(list.begin(), list.end(), file), list.end());
    list.insert(list.begin(), file);
    if (list.size() > kMaxRecent) list.resize(kMaxRecent);
    store_recent(list);
}

void Settings::remove_recent(const std::string& file) {
    std::vector<std::string> list = recent();
    list.erase(std::remove(list.begin(), list.end(), file), list.end());
    store_recent(list);
}

void Settings::clear_recent() { store_recent({}); }

}  // namespace readmd_linux
