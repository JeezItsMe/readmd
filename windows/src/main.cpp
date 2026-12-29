// ReadMD for Windows: Win32 + Direct2D/DirectWrite.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The window, menus, scrolling, mouse, touch and keyboard, settings,
// history and auto-reload. Layout and drawing of the document and the
// table of contents live in view.cpp. Only Direct2D 1.0, DirectWrite 1.0
// and WIC 1 are used, so it runs on Windows 7 SP1; newer APIs (per-monitor
// DPI, dark title bar) are loaded at run time when the system has them.
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assoc.h"
#include "feedback.h"
#include "print.h"
#include "version.h"
#include "readmd/document.h"
#include "view.h"

using namespace readmd_win;

namespace {

constexpr wchar_t kAppName[] = L"ReadMD";
constexpr wchar_t kWindowClass[] = L"ReadMD.MainWindow";
constexpr wchar_t kSettingsKey[] = L"Software\\ReadMD";

enum CommandId : UINT {
    IDM_OPEN = 100,
    IDM_NEW_WINDOW,
    IDM_OPEN_LINK_NEW_WINDOW,
    IDM_RELOAD,
    IDM_CLEAR_RECENT,
    IDM_SET_DEFAULT,
    IDM_EXIT,
    IDM_COPY,
    IDM_SELECT_ALL,
    IDM_FIND,
    IDM_FIND_NEXT,
    IDM_FIND_PREV,
    IDM_OPEN_LINK,
    IDM_COPY_LINK,
    IDM_TOC,
    IDM_ZOOM_IN,
    IDM_ZOOM_OUT,
    IDM_ZOOM_RESET,
    IDM_THEME_SYSTEM,
    IDM_THEME_LIGHT,
    IDM_THEME_DARK,
    IDM_BACK,
    IDM_FORWARD,
    IDM_NEXT_HEADING,
    IDM_PREV_HEADING,
    IDM_TOP,
    IDM_BOTTOM,
    IDM_SHORTCUTS,
    IDM_FEEDBACK,
    IDM_PROBLEM,
    IDM_ABOUT,
    IDM_PRINT,
    IDM_PAGE_SETUP,
    IDM_RECENT_FIRST = 1000,  // + index into the recent list
};

enum Theme { kThemeSystem = 0, kThemeLight = 1, kThemeDark = 2 };

constexpr float kLineStep = 20.0f;   // one "line" for arrows and the wheel, in DIPs
constexpr float kTocWidth = 240.0f;  // DIPs
constexpr float kTocMinWindow = 560.0f;  // narrower windows hide the sidebar
constexpr int kMaxRecent = 10;
constexpr int kMaxHistory = 100;
constexpr UINT_PTR kReloadTimer = 1;
constexpr UINT_PTR kZoomBadgeTimer = 2;
constexpr UINT_PTR kGlideTimer = 3;
constexpr double kGlideMs = 90.0;  // smooth scrolling: each 90 ms covers about two thirds of what is left
constexpr UINT kZoomBadgeMs = 1500;  // how long the zoom percentage stays up
constexpr UINT kReloadDelayMs = 300;  // editors often write a file in steps
constexpr UINT kWmOfferCrashReport = WM_APP + 1;
constexpr UINT kWmDpiChanged = 0x02E0;  // WM_DPICHANGED (Windows 8.1+)

const int kZoomSteps[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
constexpr int kZoomMin = 50, kZoomMax = 300;

// ---- Small RAII helpers ----

struct FileHandle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit FileHandle(HANDLE handle) : h(handle) {}
    ~FileHandle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
};

struct RegKey {
    HKEY h = nullptr;
    ~RegKey() { if (h) RegCloseKey(h); }
    RegKey() = default;
    RegKey(const RegKey&) = delete;
    RegKey& operator=(const RegKey&) = delete;
};

// A directory change notification handle.
struct ChangeWatch {
    HANDLE h = INVALID_HANDLE_VALUE;
    std::wstring dir;
    ~ChangeWatch() { reset(); }
    ChangeWatch() = default;
    ChangeWatch(const ChangeWatch&) = delete;
    ChangeWatch& operator=(const ChangeWatch&) = delete;
    void reset() {
        if (h != INVALID_HANDLE_VALUE) FindCloseChangeNotification(h);
        h = INVALID_HANDLE_VALUE;
        dir.clear();
    }
    void watch(const std::wstring& d) {
        if (h != INVALID_HANDLE_VALUE && _wcsicmp(d.c_str(), dir.c_str()) == 0) return;
        reset();
        h = FindFirstChangeNotificationW(d.c_str(), FALSE,
                                         FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
                                             FILE_NOTIFY_CHANGE_SIZE);
        if (h != INVALID_HANDLE_VALUE) dir = d;
    }
};

// ---- Newer system APIs, loaded at run time ----

FARPROC system_proc(const wchar_t* dll, const char* name) {
    HMODULE m = GetModuleHandleW(dll);
    if (!m) {
        // Load from System32 by full path (never from the app's folder).
        wchar_t sys[MAX_PATH];
        UINT n = GetSystemDirectoryW(sys, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return nullptr;
        std::wstring path = std::wstring(sys, n) + L"\\" + dll;
        m = LoadLibraryW(path.c_str());
        if (!m) return nullptr;
    }
    return GetProcAddress(m, name);
}

template <class Fn>
Fn system_fn(const wchar_t* dll, const char* name) {
    return reinterpret_cast<Fn>(reinterpret_cast<void*>(system_proc(dll, name)));
}

UINT system_dpi() {
    HDC screen = GetDC(nullptr);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96u;
}

// Per-monitor DPI on Windows 10 (GetDpiForWindow) and 8.1 (GetDpiForMonitor);
// the system DPI on Windows 7 and 8.
UINT window_dpi(HWND hwnd) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static GetDpiForWindowFn for_window = system_fn<GetDpiForWindowFn>(L"user32.dll", "GetDpiForWindow");
    static GetDpiForMonitorFn for_monitor = system_fn<GetDpiForMonitorFn>(L"shcore.dll", "GetDpiForMonitor");
    if (for_window) {
        UINT d = for_window(hwnd);
        if (d) return d;
    }
    if (for_monitor) {
        UINT x = 0, y = 0;
        if (SUCCEEDED(for_monitor(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), 0 /*MDT_EFFECTIVE_DPI*/, &x, &y)) &&
            x)
            return x;
    }
    return system_dpi();
}

// Dark title bar (Windows 10 1809+) and dark scrollbar (Windows 10 1809+).
// Older systems ignore both.
void apply_dark_frame(HWND hwnd, bool dark) {
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    using SetWindowThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    static DwmSetWindowAttributeFn set_attr =
        system_fn<DwmSetWindowAttributeFn>(L"dwmapi.dll", "DwmSetWindowAttribute");
    static SetWindowThemeFn set_theme = system_fn<SetWindowThemeFn>(L"uxtheme.dll", "SetWindowTheme");
    if (set_attr) {
        BOOL value = dark ? TRUE : FALSE;
        // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 20H1+); 19 before that.
        if (FAILED(set_attr(hwnd, 20, &value, sizeof(value)))) set_attr(hwnd, 19, &value, sizeof(value));
    }
    if (set_theme) set_theme(hwnd, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
    // Redraw the frame now, not at the next activation.
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    // Windows 10 ignores that for the caption: it keeps the old colour and
    // loses the window buttons until the next activation change. Fake one.
    if (IsWindowVisible(hwnd)) {
        BOOL active = GetActiveWindow() == hwnd;
        SendMessageW(hwnd, WM_NCACTIVATE, !active, 0);
        SendMessageW(hwnd, WM_NCACTIVATE, active, 0);
    }
}


// "Choose your app mode" in Windows 10/11 Settings. Light on older systems.
bool system_uses_dark_apps() {
    DWORD value = 1, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return false;
    return value == 0;
}

// ---- Files ----

constexpr int kMaxFileMB = 50;  // tested up to this size

bool read_whole_file(const std::wstring& path, std::string& out, DWORD& error) {
    FileHandle f(CreateFileW(path.c_str(), GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (f.h == INVALID_HANDLE_VALUE) { error = GetLastError(); return false; }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(f.h, &size)) { error = GetLastError(); return false; }
    if (size.QuadPart > kMaxFileMB * 1024LL * 1024) { error = ERROR_FILE_TOO_LARGE; return false; }
    out.resize(static_cast<std::size_t>(size.QuadPart));
    std::size_t done = 0;
    while (done < out.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(out.size() - done, 1u << 30));
        DWORD got = 0;
        if (!ReadFile(f.h, &out[done], chunk, &got, nullptr)) { error = GetLastError(); return false; }
        if (got == 0) break;
        done += got;
    }
    out.resize(done);
    return true;
}

struct FileStamp {
    FILETIME time = {};
    ULONGLONG size = 0;
    bool ok = false;
    bool same(const FileStamp& o) const {
        return ok == o.ok && size == o.size && CompareFileTime(&time, &o.time) == 0;
    }
};

FileStamp stamp_of(const std::wstring& path) {
    FileStamp s;
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) {
        s.time = a.ftLastWriteTime;
        s.size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
        s.ok = true;
    }
    return s;
}

std::wstring full_path(const std::wstring& p) {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(p.c_str(), static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])), buf, nullptr);
    return (n > 0 && n < sizeof(buf) / sizeof(buf[0])) ? std::wstring(buf, n) : p;
}

std::wstring dir_of(const std::wstring& path) {
    std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : path.substr(0, slash);
}

std::wstring file_name_of(const std::wstring& path) {
    std::size_t slash = path.find_last_of(L"\\/");
    return path.substr(slash == std::wstring::npos ? 0 : slash + 1);
}

bool same_path(const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }

// Files shown exactly as typed.
bool is_plain_text_path(const std::wstring& path) {
    const std::size_t n = path.size();
    return n > 4 && (_wcsicmp(path.c_str() + n - 4, L".txt") == 0 || _wcsicmp(path.c_str() + n - 4, L".log") == 0);
}

// Older tools write text in the PC's own code page. If it isn't UTF-8 (or
// UTF-16 with its mark), read it that way, as Notepad does.
void to_utf8(std::string& bytes) {
    if (bytes.empty() || bytes.size() > 0x7FFFFFFF) return;
    const auto first = static_cast<unsigned char>(bytes[0]);
    if (first == 0xFF || first == 0xFE) return;
    const int n = static_cast<int>(bytes.size());
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), n, nullptr, 0)) return;
    // Not CP_ACP: the manifest makes that UTF-8 on newer Windows.
    DWORD page = 1252;
    GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                   reinterpret_cast<wchar_t*>(&page), sizeof(page) / sizeof(wchar_t));
    const int count = MultiByteToWideChar(page, 0, bytes.data(), n, nullptr, 0);
    if (count <= 0) return;
    std::wstring wide(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(page, 0, bytes.data(), n, &wide[0], count);
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return;
    bytes.resize(static_cast<std::size_t>(size));
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, &bytes[0], size, nullptr, nullptr);
}

bool is_markdown_path(const std::wstring& path) {
    std::size_t dot = path.find_last_of(L'.');
    std::size_t slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return false;
    std::wstring ext = path.substr(dot);
    for (wchar_t& c : ext) c = static_cast<wchar_t>(towlower(c));
    return ext == L".md" || ext == L".markdown" || ext == L".mdown" || ext == L".mkd" || ext == L".mkdn" ||
           is_plain_text_path(path);
}

// "C:\very\long\...\file.md" for menus.
std::wstring short_path(const std::wstring& p) {
    constexpr std::size_t kMax = 64;
    if (p.size() <= kMax) return p;
    std::wstring name = file_name_of(p);
    if (name.size() + 8 >= kMax) return L"...\\" + name;
    std::size_t head = kMax - name.size() - 4;
    return p.substr(0, head) + L"...\\" + name;
}

// ---- Windows ----
//
// Every window is its own ReadMD process (as when Explorer opens several
// files): simple, and one window can't take the others down with it.

// Starts a new ReadMD window, empty or showing path (scrolled to #fragment).
bool launch_window(const std::wstring& path, const std::string& fragment) {
    wchar_t exe[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(sizeof(exe) / sizeof(exe[0])));
    if (n == 0 || n >= sizeof(exe) / sizeof(exe[0])) return false;
    std::wstring cmd = L"\"" + std::wstring(exe, n) + L"\"";
    if (!path.empty()) {
        cmd += L" \"" + path + L"\"";
        if (!fragment.empty()) cmd += L" \"#" + widen(fragment) + L"\"";
    }
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

// ---- Settings (HKCU\Software\ReadMD) ----

struct Settings {
    int zoom = 100;  // percent
    int theme = kThemeSystem;
    bool toc = false;
    std::vector<std::wstring> recent;  // most recent first
};

DWORD read_dword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD value = 0, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS ||
        type != REG_DWORD)
        return fallback;
    return value;
}

Settings load_settings() {
    Settings s;
    RegKey key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &key.h) != ERROR_SUCCESS) return s;
    s.zoom = std::min(std::max(static_cast<int>(read_dword(key.h, L"Zoom", 100)), kZoomMin), kZoomMax);
    DWORD theme = read_dword(key.h, L"Theme", kThemeSystem);
    s.theme = theme <= kThemeDark ? static_cast<int>(theme) : kThemeSystem;
    s.toc = read_dword(key.h, L"TableOfContents", 0) != 0;

    DWORD type = 0, bytes = 0;
    if (RegQueryValueExW(key.h, L"Recent", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS && type == REG_MULTI_SZ &&
        bytes > 0 && bytes < 256 * 1024) {
        std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 2, 0);
        if (RegQueryValueExW(key.h, L"Recent", nullptr, &type, reinterpret_cast<BYTE*>(buf.data()), &bytes) ==
            ERROR_SUCCESS) {
            const wchar_t* p = buf.data();
            while (*p && static_cast<int>(s.recent.size()) < kMaxRecent) {
                s.recent.emplace_back(p);
                p += wcslen(p) + 1;
            }
        }
    }
    return s;
}

// Each window is its own process, so settings are written one value at a
// time, when they change: a window never overwrites another's changes.
void save_dword(const wchar_t* name, DWORD value) {
    RegKey key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key.h, nullptr) !=
        ERROR_SUCCESS)
        return;
    RegSetValueExW(key.h, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void save_recent(const std::vector<std::wstring>& recent) {
    RegKey key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key.h, nullptr) !=
        ERROR_SUCCESS)
        return;
    std::wstring multi;
    for (const std::wstring& r : recent) {
        multi += r;
        multi += L'\0';
    }
    multi += L'\0';
    RegSetValueExW(key.h, L"Recent", 0, REG_MULTI_SZ, reinterpret_cast<const BYTE*>(multi.data()),
                   static_cast<DWORD>(multi.size() * sizeof(wchar_t)));
}

// ---- The app ----

enum class OpenMode {
    User,     // File > Open, drag and drop, recent files, command line
    Link,     // a relative .md link
    History,  // Back / Forward
    Reload,   // the file changed on disk, or F5
};

class App {
public:
    bool init(HINSTANCE instance, int show);
    int run();
    bool open_file(const std::wstring& path, OpenMode mode);
    void show_anchor(const std::string& fragment) {
        relayout_if_needed();
        scroll_to_anchor(fragment);
    }

private:
    struct Visit {
        std::wstring path;
        double position;  // DocumentView::position_at, so it survives zoom changes
    };

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    HMENU build_menu();

    bool create_render_target();
    void discard_render_target();
    void paint();
    void show_open_dialog();
    void open_files(const std::vector<std::wstring>& files);

    // Geometry. Window sizes are in DIPs; document sizes in document units
    // (DIPs divided by the zoom).
    float client_width() const;
    float client_height() const;
    float toc_width() const;
    float doc_view_width() const { return std::max(1.0f, (client_width() - toc_width()) / zoom_); }
    float doc_view_height() const { return client_height() / zoom_; }
    float pixels_to_dips(int px) const;
    DocPoint to_doc(LPARAM lp) const;   // client pixels -> document coordinates
    bool over_toc(LPARAM lp) const;

    void scroll_to(double y);
    void scroll_by(float dy) { scroll_to(scroll_ + dy); }
    void scroll_by_dips(float d) { scroll_by(d / zoom_); }
    void glide_by_dips(float d);  // smooth, for the wheel and keys
    void glide_step();
    void stop_glide();
    void move_to(double y);
    void update_scrollbar();
    void relayout_if_needed();
    double position() const { return view_.position_at(scroll_); }
    void restore_position(double position);
    void sync_toc();

    void copy_selection();
    void copy_text(const std::wstring& text);
    void show_context_menu(LPARAM lp);
    void show_find_dialog();
    void on_find_message(const FINDREPLACEW& fr);
    void find_again(bool forward);
    void scroll_into_view(TextPos p);
    void activate_link(const std::string& href, bool new_window = false);
    void broadcast_settings();
    void scroll_to_anchor(const std::string& fragment);
    void jump_heading(bool next);

    bool load(const std::wstring& path, bool quiet);
    void push_history();
    void go_history(bool back);
    void add_recent(const std::wstring& path);
    void on_file_changed();

    void set_zoom(int percent, bool save);
    void step_zoom(int direction);
    void set_theme(int theme);
    void apply_theme();
    void fit_to_work_area();
    void toggle_toc();
    bool on_gesture(LPARAM lp);  // false: pass to DefWindowProc
    void show_shortcuts();
    void make_default_app();
    void offer_default_app();
    void paint_zoom_badge(float right, float bottom);
    void show_zoom_badge();

    HWND hwnd_ = nullptr;
    HACCEL accel_ = nullptr;
    HMENU recent_menu_ = nullptr;
    HMENU theme_menu_ = nullptr;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteTextFormat> badge_format_;
    bool zoom_badge_ = false;  // the zoom percentage is showing
    ComPtr<ID2D1HwndRenderTarget> rt_;
    DocumentView view_;
    TocView toc_;
    Settings settings_;
    float zoom_ = 1.0f;

    std::wstring path_;
    FileStamp stamp_;
    ChangeWatch watch_;
    std::vector<Visit> back_, forward_;

    double scroll_ = 0.0;  // document units
    int zoom_wheel_remainder_ = 0;
    double glide_left_ = 0.0;  // document units still to scroll
    DWORD glide_tick_ = 0;
    bool gliding_ = false;

    bool mouse_down_ = false;
    bool selecting_ = false;
    bool tracking_leave_ = false;
    POINT down_pt_ = {};

    // Touch: pan and pinch-zoom gestures.
    POINT pan_last_ = {};
    DWORD zoom_start_distance_ = 0;
    int zoom_start_percent_ = 100;

    // Find (the standard Windows Find dialog, modeless).
    UINT settings_msg_ = 0;  // another window changed a shared setting
    UINT find_msg_ = 0;
    HWND find_dlg_ = nullptr;
    FINDREPLACEW fr_ = {};
    wchar_t find_buf_[256] = {};
    std::wstring find_text_;
    DWORD find_flags_ = FR_DOWN;

    std::string context_href_;  // link under the right-click, if any

    // Double-click selects a word; a third click soon after selects the paragraph.
    DWORD dblclick_time_ = 0;
    POINT dblclick_pt_ = {};
};

bool App::create_render_target() {
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rc.right - rc.left),
                                   static_cast<UINT32>(rc.bottom - rc.top));
    float dpi = static_cast<float>(window_dpi(hwnd_));
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = dpi;
    if (FAILED(d2d_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(hwnd_, size),
                                            rt_.GetAddressOf())))
        return false;
    view_.set_render_target(rt_.Get());
    return true;
}

void App::discard_render_target() {
    view_.set_render_target(nullptr);
    rt_.Reset();
}

float App::pixels_to_dips(int px) const {
    FLOAT dpi_x = 96, dpi_y = 96;
    if (rt_) rt_->GetDpi(&dpi_x, &dpi_y);
    else dpi_x = static_cast<float>(window_dpi(hwnd_));
    return static_cast<float>(px) * 96.0f / dpi_x;
}

float App::client_width() const {
    if (rt_) return rt_->GetSize().width;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return pixels_to_dips(rc.right - rc.left);
}

float App::client_height() const {
    if (rt_) return rt_->GetSize().height;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return pixels_to_dips(rc.bottom - rc.top);
}

float App::toc_width() const {
    // No panel until a file is open: an empty "CONTENTS" list says nothing.
    return (settings_.toc && view_.has_document() && client_width() >= kTocMinWindow) ? kTocWidth : 0.0f;
}

DocPoint App::to_doc(LPARAM lp) const {
    float x = pixels_to_dips(GET_X_LPARAM(lp)), y = pixels_to_dips(GET_Y_LPARAM(lp));
    return {(x - toc_width()) / zoom_, scroll_ + y / zoom_};
}

bool App::over_toc(LPARAM lp) const {
    float tw = toc_width();
    return tw > 0 && pixels_to_dips(GET_X_LPARAM(lp)) < tw;
}

void App::relayout_if_needed() {
    float w = doc_view_width();
    if (!view_.needs_layout(w)) return;
    // Keep the same text at the top: its offset changes with the width.
    const bool keep = view_.is_laid_out();
    const double at = keep ? position() : 0.0;
    stop_glide();
    view_.layout(w);
    if (keep) scroll_ = view_.scroll_for_position(at);
    scroll_ = view_.realize(scroll_, doc_view_height());
    update_scrollbar();
}

void App::sync_toc() {
    if (toc_width() <= 0) return;
    toc_.update(view_, kTocWidth);
    const bool at_bottom = scroll_ > 0 && scroll_ >= view_.content_height() - doc_view_height() - 1.0;
    if (toc_.set_current(view_, scroll_, at_bottom)) toc_.reveal_current(client_height());
}

void App::paint() {
    if (!create_render_target()) return;
    relayout_if_needed();
    const double settled = view_.realize(scroll_, doc_view_height());
    if (settled != scroll_) scroll_ = settled;
    update_scrollbar();
    float tw = toc_width(), w = client_width(), h = client_height();
    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(theme_color(kBackground, view_.dark())));
    if (tw > 0) {
        sync_toc();
        toc_.paint(rt_.Get(), view_, tw, h);
    }
    rt_->PushAxisAlignedClip(D2D1::RectF(tw, 0, w, h), D2D1_ANTIALIAS_MODE_ALIASED);
    view_.paint(rt_.Get(), tw, zoom_, scroll_, doc_view_width(), doc_view_height());
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->PopAxisAlignedClip();
    if (zoom_badge_) paint_zoom_badge(w, h);
    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET) {
        discard_render_target();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void App::update_scrollbar() {
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMin = 0;
    si.nMax = view_.has_document() ? static_cast<int>(std::ceil(view_.content_height())) - 1 : 0;
    si.nPage = static_cast<UINT>(std::max(0.0f, doc_view_height()));
    si.nPos = static_cast<int>(scroll_);
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

// Scrolls towards the target over a few frames. The distance left is kept, not
// the target position: a big file's positions shift as its blocks are measured.
void App::glide_by_dips(float d) {
    BOOL animate = TRUE;  // Windows' own "animations" setting
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    if (!animate) {
        scroll_by_dips(d);
        return;
    }
    const double add = d / zoom_;
    if ((add < 0) != (glide_left_ < 0)) glide_left_ = 0;  // turned round
    glide_left_ += add;
    if (gliding_) return;
    gliding_ = true;
    glide_tick_ = GetTickCount() - 16;
    SetTimer(hwnd_, kGlideTimer, 10, nullptr);
    glide_step();
}

void App::glide_step() {
    const DWORD now = GetTickCount();
    const double share = 1.0 - std::exp(-static_cast<double>(now - glide_tick_) / kGlideMs);
    glide_tick_ = now;
    if (share <= 0) return;
    const double step = std::abs(glide_left_) < 1.0 ? glide_left_ : glide_left_ * share;
    const double before = scroll_;
    move_to(scroll_ + step);
    glide_left_ -= step;
    if (scroll_ == before || glide_left_ == 0) stop_glide();  // arrived, or at an end
}

void App::stop_glide() {
    glide_left_ = 0;
    if (!gliding_) return;
    gliding_ = false;
    KillTimer(hwnd_, kGlideTimer);
}

// A jump: the contents panel, links, Find, Home, End and the scrollbar thumb.
void App::scroll_to(double y) {
    stop_glide();
    move_to(y);
}

void App::move_to(double y) {
    double max_scroll = std::max(0.0, view_.content_height() - doc_view_height());
    y = std::min(std::max(0.0, y), max_scroll);
    if (y == scroll_) return;
    scroll_ = view_.realize(y, doc_view_height());
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::restore_position(double position) {
    stop_glide();
    relayout_if_needed();
    scroll_ = view_.realize(view_.scroll_for_position(position), doc_view_height());
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// Reads and shows a file. Errors show a message unless quiet.
bool App::load(const std::wstring& path, bool quiet) {
    std::string bytes;
    DWORD err = 0;
    if (!read_whole_file(path, bytes, err)) {
        if (!quiet) {
            wchar_t* sys = nullptr;
            FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                           nullptr, err, 0, reinterpret_cast<wchar_t*>(&sys), 0, nullptr);
            std::wstring why = sys ? sys : L"";
            if (err == ERROR_FILE_TOO_LARGE)
                why = L"ReadMD opens files up to " + std::to_wstring(kMaxFileMB) + L" MB.";
            std::wstring msg = L"Could not open\n" + path + L"\n\n" + why;
            if (sys) LocalFree(sys);
            MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_OK | MB_ICONERROR);
        }
        return false;
    }
    readmd::Document doc;
    if (is_plain_text_path(path)) {
        to_utf8(bytes);
        readmd::parse_plain(bytes.data(), bytes.size(), doc);
    } else if (!readmd::parse_markdown(bytes.data(), bytes.size(), doc)) {
        if (!quiet) MessageBoxW(hwnd_, L"Could not read this file as Markdown.", kAppName, MB_OK | MB_ICONERROR);
        return false;
    }
    path_ = path;
    stamp_ = stamp_of(path_);
    watch_.watch(dir_of(path_));
    view_.set_document(std::move(doc), dir_of(path_));

    std::wstring title = file_name_of(path_) + L" - " + kAppName;
    SetWindowTextW(hwnd_, title.c_str());
    return true;
}

bool App::open_file(const std::wstring& path_in, OpenMode mode) {
    std::wstring path = full_path(path_in);
    bool had_doc = view_.has_document();
    Visit here = {path_, position()};
    double keep = position();
    if (!load(path, mode == OpenMode::Reload)) return false;

    if (had_doc && (mode == OpenMode::User || mode == OpenMode::Link) && !same_path(here.path, path)) {
        back_.push_back(here);
        if (static_cast<int>(back_.size()) > kMaxHistory) back_.erase(back_.begin());
        forward_.clear();
    }
    if (mode == OpenMode::User) add_recent(path);

    stop_glide();
    scroll_ = 0;
    relayout_if_needed();
    if (mode == OpenMode::Reload) restore_position(keep);
    else scroll_ = view_.realize(0, doc_view_height());
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void App::push_history() {
    if (!view_.has_document()) return;
    back_.push_back({path_, position()});
    if (static_cast<int>(back_.size()) > kMaxHistory) back_.erase(back_.begin());
    forward_.clear();
}

void App::go_history(bool back) {
    std::vector<Visit>& from = back ? back_ : forward_;
    std::vector<Visit>& to = back ? forward_ : back_;
    if (from.empty()) return;
    Visit v = from.back();
    Visit here = {path_, position()};
    if (!same_path(v.path, path_) && !open_file(v.path, OpenMode::History)) {
        from.pop_back();  // the file is gone; drop it
        return;
    }
    from.pop_back();
    to.push_back(here);
    restore_position(v.position);
}

void App::add_recent(const std::wstring& path) {
    settings_.recent = load_settings().recent;  // other windows may have added files
    auto& r = settings_.recent;
    r.erase(std::remove_if(r.begin(), r.end(), [&](const std::wstring& p) { return same_path(p, path); }), r.end());
    r.insert(r.begin(), path);
    if (static_cast<int>(r.size()) > kMaxRecent) r.resize(kMaxRecent);
    save_recent(r);
}

void App::on_file_changed() {
    if (path_.empty()) return;
    FileStamp now = stamp_of(path_);
    if (!now.ok || now.same(stamp_)) return;  // missing for now (a save in progress), or not our file
    open_file(path_, OpenMode::Reload);
}

void App::show_open_dialog() {
    wchar_t file[32768] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"Markdown files (*.md;*.markdown;*.mdown;*.mkd)\0*.md;*.markdown;*.mdown;*.mkd\0"
                      L"Text and log files (*.txt;*.log)\0*.txt;*.log\0"
                      L"All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(file) / sizeof(file[0]));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY | OFN_ALLOWMULTISELECT;
    if (!GetOpenFileNameW(&ofn)) return;
    // One file: "C:\dir\a.md\0\0". Several: "C:\dir\0a.md\0b.md\0\0".
    std::vector<std::wstring> files;
    const wchar_t* first = file;
    const wchar_t* p = first + wcslen(first) + 1;
    if (*p == 0) {
        files.emplace_back(first);
    } else {
        for (; *p; p += wcslen(p) + 1) files.push_back(std::wstring(first) + L"\\" + p);
    }
    open_files(files);
}

// The first file opens in this window, each of the others in a new window.
void App::open_files(const std::vector<std::wstring>& files) {
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (i == 0) open_file(files[i], OpenMode::User);
        else launch_window(full_path(files[i]), std::string());
    }
}

void App::set_zoom(int percent, bool save) {
    percent = std::min(std::max(percent, kZoomMin), kZoomMax);
    if (percent != settings_.zoom) {
        double pos = position();
        settings_.zoom = percent;
        zoom_ = static_cast<float>(percent) / 100.0f;
        view_.invalidate_layout();
        restore_position(pos);
    }
    show_zoom_badge();
    if (save) save_dword(L"Zoom", static_cast<DWORD>(settings_.zoom));
}

// Shows the zoom percentage for a moment after every zoom change.
void App::show_zoom_badge() {
    zoom_badge_ = true;
    SetTimer(hwnd_, kZoomBadgeTimer, kZoomBadgeMs, nullptr);  // restarts while zooming
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// A small rounded label at the bottom right of the window, at UI size.
void App::paint_zoom_badge(float right, float bottom) {
    if (!badge_format_ || !view_.brush(kText)) return;
    std::wstring text = std::to_wstring(settings_.zoom) + L"%";
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), badge_format_.Get(), 200.0f,
                                         50.0f, layout.GetAddressOf())))
        return;
    DWRITE_TEXT_METRICS m = {};
    layout->GetMetrics(&m);
    constexpr float kPadX = 12, kPadY = 6, kMargin = 16;
    float w = std::ceil(m.width) + 2 * kPadX, h = std::ceil(m.height) + 2 * kPadY;
    D2D1_RECT_F r = D2D1::RectF(right - kMargin - w, bottom - kMargin - h, right - kMargin, bottom - kMargin);
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 6, 6);
    rt_->FillRoundedRectangle(rr, view_.brush(kSidebar));
    rt_->DrawRoundedRectangle(rr, view_.brush(kRule), 1.0f);
    rt_->DrawTextLayout(D2D1::Point2F(r.left + kPadX, r.top + kPadY), layout.Get(), view_.brush(kText));
}

void App::step_zoom(int direction) {
    int cur = settings_.zoom, next = cur;
    if (direction > 0) {
        for (int z : kZoomSteps)
            if (z > cur) { next = z; break; }
    } else if (direction < 0) {
        for (int z : kZoomSteps)
            if (z < cur) next = z;
    } else {
        next = 100;
    }
    set_zoom(next, true);
}

// The default size is made for a large screen. On a small one (1024x768,
// or a cascaded second window) keep the whole window inside the work area,
// so the bottom edge and the zoom label are not hidden under the taskbar.
void App::fit_to_work_area() {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) return;
    RECT r;
    if (!GetWindowRect(hwnd_, &r)) return;
    const RECT& wa = mi.rcWork;
    int w = std::min<int>(r.right - r.left, wa.right - wa.left);
    int h = std::min<int>(r.bottom - r.top, wa.bottom - wa.top);
    int x = std::max<int>(wa.left, std::min<int>(r.left, wa.right - w));
    int y = std::max<int>(wa.top, std::min<int>(r.top, wa.bottom - h));
    SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void App::apply_theme() {
    bool dark = settings_.theme == kThemeDark || (settings_.theme == kThemeSystem && system_uses_dark_apps());
    bool changed = dark != view_.dark();
    view_.set_dark(dark);
    apply_dark_frame(hwnd_, dark);
    set_crash_context(window_dpi(hwnd_), dark);
    if (changed) {
        relayout_if_needed();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void App::set_theme(int theme) {
    settings_.theme = theme;
    save_dword(L"Theme", static_cast<DWORD>(theme));
    apply_theme();
    broadcast_settings();
}

// Tells the other ReadMD windows to re-read the theme.
void App::broadcast_settings() {
    HWND other = nullptr;
    while ((other = FindWindowExW(nullptr, other, kWindowClass, nullptr)) != nullptr)
        if (other != hwnd_) PostMessageW(other, settings_msg_, 0, 0);
}

void App::toggle_toc() {
    settings_.toc = !settings_.toc;
    save_dword(L"TableOfContents", settings_.toc ? 1u : 0u);
    if (client_width() < kTocMinWindow && settings_.toc)
        MessageBoxW(hwnd_, L"The window is too narrow for the table of contents. Make it wider to see it.",
                    kAppName, MB_OK | MB_ICONINFORMATION);
    relayout_if_needed();
    scroll_to(scroll_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::jump_heading(bool next) {
    relayout_if_needed();
    const auto& hs = view_.headings();
    constexpr double kAbove = 12.0;  // headings land a little below the top edge
    const int count = static_cast<int>(hs.size());
    // The first heading that lands below the current offset.
    int low = 0, high = count;
    while (low < high) {
        int mid = (low + high) / 2;
        if (view_.heading_top(mid) - kAbove > scroll_ + (next ? 1 : -1)) high = mid;
        else low = mid + 1;
    }
    if (next) {
        if (low < count) scroll_to(view_.measure_heading(low) - kAbove);
    } else {
        if (low > 0) scroll_to(std::max(0.0, view_.measure_heading(low - 1) - kAbove));
        else scroll_to(0);
    }
}

void App::copy_selection() { copy_text(view_.selected_text()); }

void App::scroll_into_view(TextPos p) {
    double top = 0, bottom = 0;
    if (!view_.position_extent(p, &top, &bottom)) return;
    float vh = doc_view_height();
    if (top < scroll_ + 8 || bottom > scroll_ + vh - 8) scroll_to(top - vh / 3);
}

void App::show_find_dialog() {
    if (find_dlg_) {
        SetFocus(find_dlg_);
        return;
    }
    // Start with the selected text when it is a short, single line.
    std::wstring sel = view_.selected_text();
    if (!sel.empty() && sel.size() < 200 && sel.find(L'\n') == std::wstring::npos) find_text_ = sel;
    wcsncpy_s(find_buf_, find_text_.c_str(), _TRUNCATE);
    fr_ = {};
    fr_.lStructSize = sizeof(fr_);
    fr_.hwndOwner = hwnd_;
    fr_.lpstrFindWhat = find_buf_;
    fr_.wFindWhatLen = static_cast<WORD>(sizeof(find_buf_) / sizeof(find_buf_[0]));
    fr_.Flags = find_flags_ & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD);
    find_dlg_ = FindTextW(&fr_);
}

void App::find_again(bool forward) {
    if (find_text_.empty()) {
        show_find_dialog();
        return;
    }
    relayout_if_needed();
    int start_unit = view_.unit_at(scroll_);
    if (view_.find(find_text_, forward, (find_flags_ & FR_MATCHCASE) != 0, (find_flags_ & FR_WHOLEWORD) != 0,
                   start_unit)) {
        TextPos a = view_.anchor();
        scroll_into_view(a);
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else {
        std::wstring msg = L"Cannot find \"" + find_text_ + L"\"";
        MessageBoxW(find_dlg_ ? find_dlg_ : hwnd_, msg.c_str(), kAppName, MB_OK | MB_ICONINFORMATION);
    }
}

void App::on_find_message(const FINDREPLACEW& fr) {
    if (fr.Flags & FR_DIALOGTERM) {
        find_dlg_ = nullptr;
        return;
    }
    if (fr.Flags & FR_FINDNEXT) {
        find_text_ = fr.lpstrFindWhat;
        find_flags_ = fr.Flags & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD);
        find_again((fr.Flags & FR_DOWN) != 0);
    }
}

void App::show_context_menu(LPARAM lp) {
    POINT screen;
    if (lp == static_cast<LPARAM>(-1)) {  // keyboard: Shift+F10 or the menu key
        RECT rc;
        GetClientRect(hwnd_, &rc);
        screen = {rc.right / 3, rc.bottom / 3};
        ClientToScreen(hwnd_, &screen);
        context_href_.clear();
    } else {
        screen = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        POINT client = screen;
        ScreenToClient(hwnd_, &client);
        LPARAM clp = MAKELPARAM(client.x, client.y);
        context_href_.clear();
        if (over_toc(clp)) return;
        DocPoint p = to_doc(clp);
        view_.link_at(p.x, p.y, &context_href_);
    }

    HMENU menu = CreatePopupMenu();
    if (!context_href_.empty()) {
        AppendMenuW(menu, MF_STRING, IDM_OPEN_LINK, L"&Open link");
        if (url_scheme(context_href_).empty())
            AppendMenuW(menu, MF_STRING, IDM_OPEN_LINK_NEW_WINDOW, L"Open link in &new window");
        AppendMenuW(menu, MF_STRING, IDM_COPY_LINK, L"Copy link &address");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    if (!back_.empty()) {
        AppendMenuW(menu, MF_STRING, IDM_BACK, L"&Back\tAlt+Left");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING | (view_.has_selection() ? 0 : MF_GRAYED), IDM_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_SELECT_ALL,
                L"Select &All\tCtrl+A");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_FIND, L"&Find...\tCtrl+F");
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_FIND_NEXT, L"Find &Next\tF3");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_RELOAD, L"&Reload\tF5");
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
}

void App::copy_text(const std::wstring& text) {
    if (text.empty() || !OpenClipboard(hwnd_)) return;
    EmptyClipboard();
    std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* p = GlobalLock(mem);
        if (p) {
            std::memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

void App::scroll_to_anchor(const std::string& fragment) {
    double y = view_.heading_y(percent_decode(fragment));
    if (y >= 0) scroll_to(y - 12);
}

// Web and mail links open in the default browser or mail app. Relative
// links to Markdown files open in ReadMD. Nothing else is launched.
void App::activate_link(const std::string& href, bool new_window) {
    if (href.empty()) return;
    if (href.compare(0, 12, "readmd:fold:") == 0) {  // a <details> summary line
        const double at = position();
        view_.toggle_fold(std::atoi(href.c_str() + 12));
        stop_glide();
        view_.layout(doc_view_width());
        scroll_ = view_.realize(view_.scroll_for_position(at), doc_view_height());
        update_scrollbar();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (href[0] == '#' && new_window) {
        launch_window(path_, href.substr(1));
        return;
    }
    if (href[0] == '#') {
        push_history();
        scroll_to_anchor(href.substr(1));
        return;
    }
    std::string scheme = url_scheme(href);
    if (scheme == "http" || scheme == "https" || scheme == "mailto") {
        std::wstring url = widen(href);
        ShellExecuteW(hwnd_, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (!scheme.empty()) {
        std::wstring msg = L"ReadMD doesn't open \"" + widen(scheme) + L":\" links.";
        MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::string target = href, fragment;
    std::size_t hash = target.find('#');
    if (hash != std::string::npos) {
        fragment = target.substr(hash + 1);
        target.resize(hash);
    }
    std::size_t query = target.find('?');
    if (query != std::string::npos) target.resize(query);
    std::wstring rel = widen(percent_decode(target));
    for (wchar_t& c : rel)
        if (c == L'/') c = L'\\';
    bool absolute = (rel.size() > 1 && rel[1] == L':') || (!rel.empty() && rel[0] == L'\\');
    std::wstring path = full_path(absolute ? rel : dir_of(path_) + L"\\" + rel);
    if (!is_markdown_path(path)) {
        std::wstring msg = L"ReadMD only follows links to Markdown files.\n\n" + path;
        MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (new_window) {
        launch_window(path, fragment);
        return;
    }
    if (same_path(path, path_)) {
        push_history();
    } else if (!open_file(path, OpenMode::Link)) {
        return;
    }
    if (!fragment.empty()) {
        relayout_if_needed();
        scroll_to_anchor(fragment);
    }
}

// Touch screens: one finger pans (with inertia), two fingers pinch-zoom.
// Taps arrive as mouse clicks, and press-and-hold as a right-click.
bool App::on_gesture(LPARAM lp) {
    GESTUREINFO gi = {};
    gi.cbSize = sizeof(gi);
    HGESTUREINFO h = reinterpret_cast<HGESTUREINFO>(lp);
    if (!GetGestureInfo(h, &gi)) return false;
    if (gi.dwID != GID_PAN && gi.dwID != GID_ZOOM) return false;  // GID_BEGIN, GID_END, ...: the system's
    switch (gi.dwID) {
    case GID_PAN: {
        POINT pt = {gi.ptsLocation.x, gi.ptsLocation.y};
        if (!(gi.dwFlags & GF_BEGIN)) scroll_by_dips(-pixels_to_dips(pt.y - pan_last_.y));
        pan_last_ = pt;
        break;
    }
    case GID_ZOOM: {
        DWORD distance = static_cast<DWORD>(gi.ullArguments & 0xFFFFFFFF);
        if (gi.dwFlags & GF_BEGIN) {
            zoom_start_distance_ = distance;
            zoom_start_percent_ = settings_.zoom;
        } else if (zoom_start_distance_ > 0) {
            double pct = zoom_start_percent_ * static_cast<double>(distance) / zoom_start_distance_;
            set_zoom(static_cast<int>(std::lround(pct)), (gi.dwFlags & GF_END) != 0);
        }
        break;
    }
    }
    CloseGestureInfoHandle(h);
    return true;
}

// File > Make ReadMD the default. Registers ReadMD as a choice for .md
// files (the Store package is already one), then lets the user pick it:
// Windows 8+ allows nothing else.
void App::make_default_app() {
    if (!is_packaged() && !register_file_types()) {
        MessageBoxW(hwnd_, L"Could not register ReadMD for Markdown files.", kAppName, MB_OK | MB_ICONERROR);
        return;
    }
    if (is_default_markdown_app()) {
        MessageBoxW(hwnd_, L"ReadMD opens your .md files.", kAppName, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (default_apps_in_settings()) {
        // Settings differs: Windows 11 shows ReadMD's own page, Windows 10 a
        // general page where file types are behind a link.
        const wchar_t* steps =
            default_apps_has_app_page()
                ? L"Windows asks you to make this choice yourself.\n\n"
                  L"In the Settings window that opens, pick .md and choose ReadMD. "
                  L"Or right-click any .md file, then Open with > Choose another app > ReadMD > Always."
                : L"Windows asks you to make this choice yourself.\n\n"
                  L"In the Settings window that opens, scroll down to \"Choose default apps by file type\", "
                  L"find .md and choose ReadMD. "
                  L"Or right-click any .md file, then Open with > Choose another app > ReadMD > Always.";
        if (MessageBoxW(hwnd_, steps, kAppName, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return;
    }
    if (!show_default_apps(hwnd_))
        MessageBoxW(hwnd_,
                    L"Could not open the Windows settings.\n\nRight-click any .md file, then Open with > Choose "
                    L"default program > ReadMD.",
                    kAppName, MB_OK | MB_ICONINFORMATION);
}

// Asked once, on the first start where another app (or none) opens .md files.
// A Store package runs nothing at install time, so this is the earliest chance.
void App::offer_default_app() {
    {
        RegKey key;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &key.h) == ERROR_SUCCESS &&
            read_dword(key.h, L"AskedDefault", 0) != 0)
            return;
    }
    if (is_default_markdown_app()) return;
    save_dword(L"AskedDefault", 1);  // before asking, so a second window does not ask too
    if (MessageBoxW(hwnd_, L"Open .md files with ReadMD?\n\nYou can also do this later from the File menu.",
                    kAppName, MB_YESNO | MB_ICONQUESTION) == IDYES)
        make_default_app();
}

void App::show_shortcuts() {
    MessageBoxW(hwnd_,
                L"Ctrl+O\tOpen files (each extra file gets its own window)\n"
                L"Ctrl+N\tNew window\n"
                L"F5, Ctrl+R\tReload\n"
                L"Alt+F, R\tOpen a recent file\n"
                L"Ctrl+P\tPrint / PDF\n"
                L"\n"
                L"Ctrl+C\tCopy\n"
                L"Ctrl+A\tSelect all\n"
                L"Ctrl+F\tFind\n"
                L"F3, Shift+F3\tFind next, previous\n"
                L"\n"
                L"Ctrl+Shift+O\tTable of contents\n"
                L"Ctrl+Plus, Ctrl+Minus\tZoom in, out (also Ctrl+wheel)\n"
                L"Ctrl+0\tReset zoom\n"
                L"\n"
                L"Alt+Left, Backspace\tBack\n"
                L"Alt+Right\tForward\n"
                L"Middle-click, Ctrl+click\tOpen a link in a new window\n"
                L"Ctrl+Down, Ctrl+Up\tNext, previous heading\n"
                L"Up, Down, Space, PgUp, PgDn\tScroll\n"
                L"Home, End\tTop, bottom\n"
                L"Esc\tClear the selection\n"
                L"\n"
                L"Touch: drag to scroll, pinch to zoom.",
                L"Keyboard shortcuts", MB_OK);
}

LRESULT CALLBACK App::wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* app = static_cast<App*>(cs->lpCreateParams);
        app->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (app) return app->handle(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT App::handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (find_msg_ != 0 && msg == find_msg_) {
        on_find_message(*reinterpret_cast<const FINDREPLACEW*>(lp));
        return 0;
    }
    if (settings_msg_ != 0 && msg == settings_msg_) {
        DWORD theme = load_settings().theme;
        settings_.theme = static_cast<int>(theme);
        apply_theme();
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        DragAcceptFiles(hwnd_, TRUE);
        // Pan vertically with one finger (with inertia), and pinch to zoom.
        GESTURECONFIG gc[] = {
            {GID_ZOOM, GC_ZOOM, 0},
            {GID_PAN, GC_PAN | GC_PAN_WITH_SINGLE_FINGER_VERTICALLY | GC_PAN_WITH_INERTIA,
             GC_PAN_WITH_SINGLE_FINGER_HORIZONTALLY | GC_PAN_WITH_GUTTER},
        };
        SetGestureConfig(hwnd_, 0, static_cast<UINT>(sizeof(gc) / sizeof(gc[0])), gc, sizeof(GESTURECONFIG));
        return 0;
    }

    case WM_CONTEXTMENU:
        show_context_menu(lp);
        return 0;

    case WM_COMMAND: {
        UINT id = LOWORD(wp);
        if (id >= IDM_RECENT_FIRST && id < IDM_RECENT_FIRST + kMaxRecent) {
            std::size_t i = id - IDM_RECENT_FIRST;
            if (i < settings_.recent.size()) {
                std::wstring p = settings_.recent[i];
                if (!open_file(p, OpenMode::User)) {
                    auto& r = settings_.recent;
                    r = load_settings().recent;
                    r.erase(std::remove_if(r.begin(), r.end(), [&](const std::wstring& x) { return same_path(x, p); }),
                            r.end());
                    save_recent(r);
                }
            }
            return 0;
        }
        switch (id) {
        case IDM_OPEN: show_open_dialog(); return 0;
        case IDM_NEW_WINDOW: launch_window(std::wstring(), std::string()); return 0;
        case IDM_OPEN_LINK_NEW_WINDOW: activate_link(context_href_, true); return 0;
        case IDM_RELOAD: if (!path_.empty()) open_file(path_, OpenMode::Reload); return 0;
        case IDM_CLEAR_RECENT:
            settings_.recent.clear();
            save_recent(settings_.recent);
            return 0;
        case IDM_EXIT: DestroyWindow(hwnd_); return 0;
        case IDM_PRINT:
            if (view_.has_document())
                print_document(hwnd_, view_, d2d_.Get(), dwrite_.Get(), path_.substr(path_.find_last_of(L'\\') + 1));
            return 0;
        case IDM_PAGE_SETUP: show_page_setup(hwnd_); return 0;
        case IDM_COPY: copy_selection(); return 0;
        case IDM_SELECT_ALL:
            view_.select_all();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case IDM_FIND: if (view_.has_document()) show_find_dialog(); return 0;
        case IDM_FIND_NEXT: if (view_.has_document()) find_again((find_flags_ & FR_DOWN) != 0); return 0;
        case IDM_FIND_PREV: if (view_.has_document()) find_again((find_flags_ & FR_DOWN) == 0); return 0;
        case IDM_OPEN_LINK: activate_link(context_href_); return 0;
        case IDM_COPY_LINK: copy_text(widen(context_href_)); return 0;
        case IDM_TOC: toggle_toc(); return 0;
        case IDM_ZOOM_IN: step_zoom(1); return 0;
        case IDM_ZOOM_OUT: step_zoom(-1); return 0;
        case IDM_ZOOM_RESET: step_zoom(0); return 0;
        case IDM_THEME_SYSTEM: set_theme(kThemeSystem); return 0;
        case IDM_THEME_LIGHT: set_theme(kThemeLight); return 0;
        case IDM_THEME_DARK: set_theme(kThemeDark); return 0;
        case IDM_BACK: go_history(true); return 0;
        case IDM_FORWARD: go_history(false); return 0;
        case IDM_NEXT_HEADING: jump_heading(true); return 0;
        case IDM_PREV_HEADING: jump_heading(false); return 0;
        case IDM_TOP: scroll_to(0); return 0;
        case IDM_BOTTOM: scroll_to(view_.content_height()); return 0;
        case IDM_SHORTCUTS: show_shortcuts(); return 0;
        case IDM_SET_DEFAULT: make_default_app(); return 0;
        case IDM_FEEDBACK: send_feedback(hwnd_); return 0;
        case IDM_PROBLEM: report_problem(hwnd_); return 0;
        case IDM_ABOUT:
            MessageBoxW(hwnd_, L"ReadMD\nVersion " READMD_VERSION L"\n\nA free, lightweight Markdown reader.\nhttps://readmd.org\n\n"
                        L"Free software under GPL-3.0: readmd.org/license\nPrivacy: readmd.org/privacy",
                        L"About ReadMD", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        break;
    }

    case kWmOfferCrashReport:
        offer_crash_report(hwnd_);
        offer_default_app();  // after the report window, never over it
        return 0;

    case WM_INITMENUPOPUP: {
        HMENU popup = reinterpret_cast<HMENU>(wp);
        if (popup == recent_menu_) {
            settings_.recent = load_settings().recent;  // other windows may have changed it
            while (GetMenuItemCount(recent_menu_) > 0) DeleteMenu(recent_menu_, 0, MF_BYPOSITION);
            for (std::size_t i = 0; i < settings_.recent.size(); ++i) {
                std::wstring label = (i < 9 ? L"&" + std::to_wstring(i + 1) : std::wstring(L"1&0")) + L"  " +
                                     short_path(settings_.recent[i]);
                // A single '&' in a path would become a mnemonic.
                std::wstring escaped;
                for (std::size_t k = 0; k < label.size(); ++k) {
                    escaped += label[k];
                    if (label[k] == L'&' && k > 2) escaped += L'&';
                }
                AppendMenuW(recent_menu_, MF_STRING, IDM_RECENT_FIRST + i, escaped.c_str());
            }
            if (settings_.recent.empty()) AppendMenuW(recent_menu_, MF_STRING | MF_GRAYED, 0, L"(none)");
            AppendMenuW(recent_menu_, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(recent_menu_, MF_STRING | (settings_.recent.empty() ? MF_GRAYED : 0), IDM_CLEAR_RECENT,
                        L"&Clear list");
            return 0;
        }
        HMENU menu = GetMenu(hwnd_);
        auto enable = [&](UINT id, bool on) { EnableMenuItem(menu, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
        bool doc = view_.has_document();
        enable(IDM_COPY, view_.has_selection());
        enable(IDM_SELECT_ALL, doc);
        enable(IDM_FIND, doc);
        enable(IDM_FIND_NEXT, doc);
        enable(IDM_FIND_PREV, doc);
        enable(IDM_RELOAD, doc);
        enable(IDM_BACK, !back_.empty());
        enable(IDM_FORWARD, !forward_.empty());
        enable(IDM_NEXT_HEADING, doc && !view_.headings().empty());
        enable(IDM_PREV_HEADING, doc && !view_.headings().empty());
        enable(IDM_ZOOM_IN, settings_.zoom < kZoomMax);
        enable(IDM_ZOOM_OUT, settings_.zoom > kZoomMin);
        CheckMenuItem(menu, IDM_TOC, MF_BYCOMMAND | (settings_.toc ? MF_CHECKED : MF_UNCHECKED));
        std::wstring reset = L"&Reset Zoom (" + std::to_wstring(settings_.zoom) + L"%)\tCtrl+0";
        ModifyMenuW(menu, IDM_ZOOM_RESET, MF_BYCOMMAND | MF_STRING, IDM_ZOOM_RESET, reset.c_str());
        if (theme_menu_)
            CheckMenuRadioItem(theme_menu_, IDM_THEME_SYSTEM, IDM_THEME_DARK, IDM_THEME_SYSTEM + settings_.theme,
                               MF_BYCOMMAND);
        return 0;
    }

    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        std::vector<std::wstring> files;
        for (UINT i = 0; i < count && i < 64; ++i) {
            UINT len = DragQueryFileW(drop, i, nullptr, 0);
            if (len == 0 || len >= 32768) continue;
            std::wstring file(len + 1, L' ');
            DragQueryFileW(drop, i, &file[0], len + 1);
            file.resize(len);
            files.push_back(file);
        }
        DragFinish(drop);
        if (!files.empty()) {
            SetForegroundWindow(hwnd_);
            open_files(files);
        }
        return 0;
    }

    case WM_TIMER:
        if (wp == kReloadTimer) {
            KillTimer(hwnd_, kReloadTimer);
            on_file_changed();
            return 0;
        }
        if (wp == kGlideTimer) {
            glide_step();
            return 0;
        }
        if (wp == kZoomBadgeTimer) {
            KillTimer(hwnd_, kZoomBadgeTimer);
            zoom_badge_ = false;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        break;

    case WM_SETTINGCHANGE:
        if (lp && wcscmp(reinterpret_cast<const wchar_t*>(lp), L"ImmersiveColorSet") == 0 &&
            settings_.theme == kThemeSystem)
            apply_theme();
        break;

    case kWmDpiChanged: {
        UINT dpi = LOWORD(wp);
        if (rt_) rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        view_.invalidate_layout();
        relayout_if_needed();
        scroll_to(scroll_);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }

    case WM_SIZE:
        if (rt_) rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        else create_render_target();  // so sizes below are in DIPs
        relayout_if_needed();
        update_scrollbar();
        scroll_to(scroll_);  // re-clamp after the content height changed
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd_, &ps);
        paint();
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_DISPLAYCHANGE:
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_VSCROLL: {
        SCROLLINFO si = {};
        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd_, SB_VERT, &si);
        float page = std::max(kLineStep, client_height() - 2 * kLineStep);
        switch (LOWORD(wp)) {
        case SB_LINEUP: glide_by_dips(-kLineStep * 2); break;
        case SB_LINEDOWN: glide_by_dips(kLineStep * 2); break;
        case SB_PAGEUP: glide_by_dips(-page); break;
        case SB_PAGEDOWN: glide_by_dips(page); break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: scroll_to(static_cast<float>(si.nTrackPos)); break;
        case SB_TOP: scroll_to(0); break;
        case SB_BOTTOM: scroll_to(view_.content_height()); break;
        }
        return 0;
    }

    case WM_GESTURE:
        if (on_gesture(lp)) return 0;
        break;

    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) {  // also a touchpad pinch
            zoom_wheel_remainder_ += delta;
            int notches = zoom_wheel_remainder_ / WHEEL_DELTA;
            zoom_wheel_remainder_ -= notches * WHEEL_DELTA;
            for (; notches > 0; --notches) step_zoom(1);
            for (; notches < 0; ++notches) step_zoom(-1);
            return 0;
        }
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd_, &pt);
        if (over_toc(MAKELPARAM(pt.x, pt.y))) {
            float step = lines == WHEEL_PAGESCROLL ? client_height() / 2 : static_cast<float>(lines) * kLineStep;
            toc_.scroll_to(toc_.scroll() - static_cast<float>(delta) / WHEEL_DELTA * step, client_height());
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        // By exactly what arrived, so a touchpad can stop anywhere. It sends part
        // notches, shown at once; a whole notch from a wheel glides.
        const float step = lines == WHEEL_PAGESCROLL ? client_height() - 2 * kLineStep
                                                     : static_cast<float>(lines) * kLineStep;
        const float move = -static_cast<float>(delta) / WHEEL_DELTA * step;
        if (delta % WHEEL_DELTA != 0)
            scroll_by_dips(move);
        else
            glide_by_dips(move);
        return 0;
    }

    case WM_XBUTTONUP:  // mouse back/forward buttons
        go_history(GET_XBUTTON_WPARAM(wp) == XBUTTON1);
        return TRUE;

    case WM_LBUTTONDOWN: {
        SetFocus(hwnd_);
        if (over_toc(lp)) {
            int e = toc_.entry_at(pixels_to_dips(GET_Y_LPARAM(lp)));
            if (e >= 0) {
                int heading = toc_.heading_of(e);
                if (heading < static_cast<int>(view_.headings().size()))
                    scroll_to(view_.measure_heading(heading) - 12);
            }
            return 0;
        }
        SetCapture(hwnd_);
        mouse_down_ = true;
        selecting_ = false;
        down_pt_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        DocPoint p = to_doc(lp);
        int tx = GET_X_LPARAM(lp) - dblclick_pt_.x, ty = GET_Y_LPARAM(lp) - dblclick_pt_.y;
        if (dblclick_time_ && GetMessageTime() - static_cast<LONG>(dblclick_time_) <=
                                  static_cast<LONG>(GetDoubleClickTime()) &&
            std::abs(tx) <= GetSystemMetrics(SM_CXDOUBLECLK) && std::abs(ty) <= GetSystemMetrics(SM_CYDOUBLECLK)) {
            dblclick_time_ = 0;  // triple click
            view_.select_paragraph(view_.hit_test(p.x, p.y, true));
            selecting_ = true;   // keep the selection on mouse up
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        TextPos pos = view_.hit_test(p.x, p.y);
        if ((wp & MK_SHIFT) && view_.anchor().valid()) {
            view_.set_selection(view_.anchor(), pos);
            selecting_ = true;
        } else {
            view_.set_selection(pos, pos);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        SetFocus(hwnd_);
        if (over_toc(lp)) return handle(WM_LBUTTONDOWN, wp, lp);  // a second click on an entry
        DocPoint p = to_doc(lp);
        view_.select_word(view_.hit_test(p.x, p.y, true));
        dblclick_time_ = static_cast<DWORD>(GetMessageTime());
        dblclick_pt_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        mouse_down_ = false;  // no drag from a double-click
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    }

    case WM_MOUSEMOVE:
        if (mouse_down_) {
            int dx = GET_X_LPARAM(lp) - down_pt_.x, dy = GET_Y_LPARAM(lp) - down_pt_.y;
            if (!selecting_ && dx * dx + dy * dy < 16) return 0;
            selecting_ = true;
            RECT rc;
            GetClientRect(hwnd_, &rc);
            int y = GET_Y_LPARAM(lp);
            if (y < 0) scroll_by_dips(-kLineStep);
            else if (y > rc.bottom) scroll_by_dips(kLineStep);
            DocPoint p = to_doc(lp);
            view_.set_selection(view_.anchor(), view_.hit_test(p.x, p.y));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else {
            int e = over_toc(lp) ? toc_.entry_at(pixels_to_dips(GET_Y_LPARAM(lp))) : -1;
            if (toc_.set_hover(e)) InvalidateRect(hwnd_, nullptr, FALSE);
            if (!tracking_leave_) {
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd_, 0};
                tracking_leave_ = TrackMouseEvent(&tme) != FALSE;
            }
        }
        return 0;

    case WM_MOUSELEAVE:
        tracking_leave_ = false;
        if (toc_.set_hover(-1)) InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;

    case WM_LBUTTONUP:
        if (mouse_down_) {
            mouse_down_ = false;
            ReleaseCapture();
            if (!selecting_) {
                view_.clear_selection();
                InvalidateRect(hwnd_, nullptr, FALSE);
                DocPoint p = to_doc(lp);
                std::string href;
                if (view_.link_at(p.x, p.y, &href)) activate_link(href, (wp & MK_CONTROL) != 0);
            }
        }
        return 0;

    case WM_MBUTTONUP: {  // middle-click a link: open it in a new window
        if (over_toc(lp)) return 0;
        DocPoint p = to_doc(lp);
        std::string href;
        if (view_.link_at(p.x, p.y, &href)) activate_link(href, true);
        return 0;
    }

    case WM_CAPTURECHANGED:
        mouse_down_ = false;
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd_, &pt);
            LPARAM clp = MAKELPARAM(pt.x, pt.y);
            LPCWSTR cursor = IDC_ARROW;
            if (over_toc(clp)) {
                if (toc_.entry_at(pixels_to_dips(pt.y)) >= 0) cursor = IDC_HAND;
            } else {
                DocPoint p = to_doc(clp);
                if (view_.link_at(p.x, p.y, nullptr)) cursor = IDC_HAND;
                else if (view_.over_text(p.x, p.y)) cursor = IDC_IBEAM;
            }
            SetCursor(LoadCursorW(nullptr, cursor));
            return TRUE;
        }
        break;

    case WM_KEYDOWN: {
        float page = std::max(kLineStep, client_height() - 2 * kLineStep);
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        switch (wp) {
        case VK_UP: glide_by_dips(-kLineStep * 2); return 0;
        case VK_DOWN: glide_by_dips(kLineStep * 2); return 0;
        case VK_PRIOR: glide_by_dips(-page); return 0;
        case VK_NEXT: glide_by_dips(page); return 0;
        case VK_SPACE: glide_by_dips(shift ? -page : page); return 0;
        case VK_HOME: scroll_to(0); return 0;
        case VK_END: scroll_to(view_.content_height()); return 0;
        case VK_ESCAPE:
            view_.clear_selection();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

HMENU App::build_menu() {
    HMENU menu = CreateMenu();

    HMENU file = CreatePopupMenu();
    recent_menu_ = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_NEW_WINDOW, L"&New Window\tCtrl+N");
    AppendMenuW(file, MF_STRING, IDM_OPEN, L"&Open...\tCtrl+O");
    AppendMenuW(file, MF_POPUP, reinterpret_cast<UINT_PTR>(recent_menu_), L"Open &Recent");
    AppendMenuW(file, MF_STRING, IDM_RELOAD, L"Re&load\tF5");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_PAGE_SETUP, L"Page Set&up...");
    AppendMenuW(file, MF_STRING, IDM_PRINT, L"&Print / PDF...\tCtrl+P");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_SET_DEFAULT, L"Make ReadMD the &default for .md files...");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"E&xit\tAlt+F4");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");

    HMENU edit = CreatePopupMenu();
    AppendMenuW(edit, MF_STRING, IDM_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(edit, MF_STRING, IDM_SELECT_ALL, L"Select &All\tCtrl+A");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, IDM_FIND, L"&Find...\tCtrl+F");
    AppendMenuW(edit, MF_STRING, IDM_FIND_NEXT, L"Find &Next\tF3");
    AppendMenuW(edit, MF_STRING, IDM_FIND_PREV, L"Find &Previous\tShift+F3");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");

    HMENU view = CreatePopupMenu();
    theme_menu_ = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_TOC, L"&Table of Contents\tCtrl+Shift+O");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, IDM_ZOOM_IN, L"Zoom &In\tCtrl++");
    AppendMenuW(view, MF_STRING, IDM_ZOOM_OUT, L"Zoom &Out\tCtrl+-");
    AppendMenuW(view, MF_STRING, IDM_ZOOM_RESET, L"&Reset Zoom\tCtrl+0");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(theme_menu_, MF_STRING, IDM_THEME_SYSTEM, L"Follow &System");
    AppendMenuW(theme_menu_, MF_STRING, IDM_THEME_LIGHT, L"&Light");
    AppendMenuW(theme_menu_, MF_STRING, IDM_THEME_DARK, L"&Dark");
    AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(theme_menu_), L"T&heme");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"&View");

    HMENU go = CreatePopupMenu();
    AppendMenuW(go, MF_STRING, IDM_BACK, L"&Back\tAlt+Left");
    AppendMenuW(go, MF_STRING, IDM_FORWARD, L"&Forward\tAlt+Right");
    AppendMenuW(go, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(go, MF_STRING, IDM_NEXT_HEADING, L"&Next Heading\tCtrl+Down");
    AppendMenuW(go, MF_STRING, IDM_PREV_HEADING, L"&Previous Heading\tCtrl+Up");
    AppendMenuW(go, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(go, MF_STRING, IDM_TOP, L"&Top\tHome");
    AppendMenuW(go, MF_STRING, IDM_BOTTOM, L"B&ottom\tEnd");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(go), L"&Go");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_SHORTCUTS, L"&Keyboard Shortcuts\tF1");
    AppendMenuW(help, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(help, MF_STRING, IDM_FEEDBACK, L"Send &Feedback...");
    AppendMenuW(help, MF_STRING, IDM_PROBLEM, L"Report a &Problem...");
    AppendMenuW(help, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&About ReadMD");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");
    return menu;
}

bool App::init(HINSTANCE instance, int show) {
    bool ok = SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf())) &&
              SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                            reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()))) &&
              view_.init(d2d_.Get(), dwrite_.Get()) && toc_.init(dwrite_.Get());
    if (ok)
        dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                  DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"", badge_format_.GetAddressOf());
    if (!ok) {
        MessageBoxW(nullptr, L"Direct2D/DirectWrite is not available on this system.", kAppName,
                    MB_OK | MB_ICONERROR);
        return false;
    }
    settings_ = load_settings();
    zoom_ = static_cast<float>(settings_.zoom) / 100.0f;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));  // resource 1 in readmd.rc
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) return false;

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'O', IDM_OPEN},
        {FCONTROL | FVIRTKEY, 'N', IDM_NEW_WINDOW},
        {FCONTROL | FVIRTKEY, 'P', IDM_PRINT},
        {FVIRTKEY, VK_F5, IDM_RELOAD},
        {FCONTROL | FVIRTKEY, 'R', IDM_RELOAD},
        {FCONTROL | FVIRTKEY, 'C', IDM_COPY},
        {FCONTROL | FVIRTKEY, VK_INSERT, IDM_COPY},
        {FCONTROL | FVIRTKEY, 'A', IDM_SELECT_ALL},
        {FCONTROL | FVIRTKEY, 'F', IDM_FIND},
        {FVIRTKEY, VK_F3, IDM_FIND_NEXT},
        {FSHIFT | FVIRTKEY, VK_F3, IDM_FIND_PREV},
        {FCONTROL | FSHIFT | FVIRTKEY, 'O', IDM_TOC},
        {FCONTROL | FVIRTKEY, VK_OEM_PLUS, IDM_ZOOM_IN},
        {FCONTROL | FSHIFT | FVIRTKEY, VK_OEM_PLUS, IDM_ZOOM_IN},
        {FCONTROL | FVIRTKEY, VK_ADD, IDM_ZOOM_IN},
        {FCONTROL | FVIRTKEY, VK_OEM_MINUS, IDM_ZOOM_OUT},
        {FCONTROL | FVIRTKEY, VK_SUBTRACT, IDM_ZOOM_OUT},
        {FCONTROL | FVIRTKEY, '0', IDM_ZOOM_RESET},
        {FCONTROL | FVIRTKEY, VK_NUMPAD0, IDM_ZOOM_RESET},
        {FALT | FVIRTKEY, VK_LEFT, IDM_BACK},
        {FVIRTKEY, VK_BACK, IDM_BACK},
        {FVIRTKEY, VK_BROWSER_BACK, IDM_BACK},
        {FALT | FVIRTKEY, VK_RIGHT, IDM_FORWARD},
        {FVIRTKEY, VK_BROWSER_FORWARD, IDM_FORWARD},
        {FCONTROL | FVIRTKEY, VK_DOWN, IDM_NEXT_HEADING},
        {FCONTROL | FVIRTKEY, VK_UP, IDM_PREV_HEADING},
        {FCONTROL | FVIRTKEY, VK_HOME, IDM_TOP},
        {FCONTROL | FVIRTKEY, VK_END, IDM_BOTTOM},
        {FVIRTKEY, VK_F1, IDM_SHORTCUTS},
    };
    find_msg_ = RegisterWindowMessageW(FINDMSGSTRINGW);
    settings_msg_ = RegisterWindowMessageW(L"ReadMD.SettingsChanged");
    accel_ = CreateAcceleratorTableW(accels, static_cast<int>(sizeof(accels) / sizeof(accels[0])));

    // Initial size scales with the system DPI; WM_DPICHANGED adjusts it
    // when the window moves to a monitor with another scale.
    UINT dpi = system_dpi();
    int w = MulDiv(1000, static_cast<int>(dpi), 96), h = MulDiv(760, static_cast<int>(dpi), 96);

    hwnd_ = CreateWindowExW(WS_EX_ACCEPTFILES, kWindowClass, kAppName, WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                            CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, build_menu(), instance, this);
    if (!hwnd_) return false;
    fit_to_work_area();
    apply_theme();
    ShowWindow(hwnd_, show);
    UpdateWindow(hwnd_);
    // Posted, so it is asked after the window and any file have opened.
    PostMessageW(hwnd_, kWmOfferCrashReport, 0, 0);
    return true;
}

// The message loop also waits for changes in the open file's folder.
int App::run() {
    for (;;) {
        HANDLE watch = watch_.h;
        DWORD count = watch != INVALID_HANDLE_VALUE ? 1 : 0;
        DWORD r = MsgWaitForMultipleObjectsEx(count, count ? &watch : nullptr, INFINITE, QS_ALLINPUT,
                                              MWMO_INPUTAVAILABLE);
        if (count && r == WAIT_OBJECT_0) {
            if (!FindNextChangeNotification(watch)) watch_.reset();
            SetTimer(hwnd_, kReloadTimer, kReloadDelayMs, nullptr);  // restarts on each change
            continue;
        }
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                if (accel_) DestroyAcceleratorTable(accel_);
                return static_cast<int>(msg.wParam);
            }
            if (find_dlg_ && IsDialogMessageW(find_dlg_, &msg)) continue;
            if (!TranslateAcceleratorW(hwnd_, accel_, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    install_crash_handler();
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int rc = 1;
    {
        App app;
        if (app.init(instance, show)) {
            int argc = 0;
            LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
            if (argv) {
                // For the smoke test: crash on purpose, to check the report.
                if (argc > 1 && lstrcmpW(argv[1], L"--crash-test") == 0) {
                    volatile int* nothing = nullptr;
                    *nothing = 0;
                }
                if (argc > 1 && app.open_file(argv[1], OpenMode::User) && argc > 2 && argv[2][0] == L'#')
                    app.show_anchor(narrow(argv[2] + 1));
                LocalFree(argv);
            }
            rc = app.run();
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return rc;
}
