// Settings in ~/.config/readmd/settings.ini, shared by every window.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <glib.h>

#include <string>
#include <vector>

namespace readmd_linux {

enum Theme { kThemeSystem, kThemeLight, kThemeDark };
constexpr std::size_t kMaxRecent = 10;

class Settings {
public:
    void load();
    void save() const;
    int get(const char* key, int fallback) const;
    void set(const char* key, int value);
    std::vector<std::string> recent() const;
    void add_recent(const std::string& path);
    void remove_recent(const std::string& path);
    void clear_recent();
    GKeyFile* file() const { return keys_; }  // for the print settings

private:
    void store_recent(const std::vector<std::string>& list);
    static std::string path();
    GKeyFile* keys_ = nullptr;
};

Settings& settings();

}  // namespace readmd_linux
