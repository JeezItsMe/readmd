// ReadMD for Windows: Win32 + Direct2D/DirectWrite.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The window, menus, scrolling, mouse and keyboard. Layout and drawing of
// the document live in view.cpp. Only Direct2D 1.0, DirectWrite 1.0 and
// WIC 1 are used, so it runs on Windows 7 SP1.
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

#include "readmd/document.h"
#include "view.h"

using namespace readmd_win;

namespace {

constexpr wchar_t kAppName[] = L"ReadMD";
constexpr wchar_t kWindowClass[] = L"ReadMD.MainWindow";

enum CommandId : UINT {
    IDM_OPEN = 100,
    IDM_EXIT,
    IDM_COPY,
    IDM_SELECT_ALL,
    IDM_FIND,
    IDM_FIND_NEXT,
    IDM_FIND_PREV,
    IDM_OPEN_LINK,
    IDM_COPY_LINK,
    IDM_ABOUT,
};

constexpr float kLineStep = 20.0f;  // one "line" for arrows and the wheel

// RAII for a Win32 file handle.
struct FileHandle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit FileHandle(HANDLE handle) : h(handle) {}
    ~FileHandle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
};

bool read_whole_file(const std::wstring& path, std::string& out, DWORD& error) {
    FileHandle f(CreateFileW(path.c_str(), GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (f.h == INVALID_HANDLE_VALUE) { error = GetLastError(); return false; }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(f.h, &size)) { error = GetLastError(); return false; }
    if (size.QuadPart > 512LL * 1024 * 1024) { error = ERROR_FILE_TOO_LARGE; return false; }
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

std::wstring full_path(const std::wstring& p) {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(p.c_str(), static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])), buf, nullptr);
    return (n > 0 && n < sizeof(buf) / sizeof(buf[0])) ? std::wstring(buf, n) : p;
}

std::wstring dir_of(const std::wstring& path) {
    std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : path.substr(0, slash);
}

bool is_markdown_path(const std::wstring& path) {
    std::size_t dot = path.find_last_of(L'.');
    std::size_t slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return false;
    std::wstring ext = path.substr(dot);
    for (wchar_t& c : ext) c = static_cast<wchar_t>(towlower(c));
    return ext == L".md" || ext == L".markdown" || ext == L".mdown" || ext == L".mkd" || ext == L".mkdn" ||
           ext == L".txt";
}

class App {
public:
    bool init(HINSTANCE instance, int show);
    int run();
    void open_file(const std::wstring& path);

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    bool create_render_target();
    void discard_render_target();
    void paint();
    void show_open_dialog();
    void scroll_to(float y);
    void scroll_by(float dy) { scroll_to(scroll_ + dy); }
    void update_scrollbar();
    float view_height() const;
    float view_width() const;
    D2D1_POINT_2F to_doc(LPARAM lp) const;  // client pixels -> document DIPs
    void copy_selection();
    void copy_text(const std::wstring& text);
    void show_context_menu(LPARAM lp);
    void show_find_dialog();
    void on_find_message(const FINDREPLACEW& fr);
    void find_again(bool forward);
    void scroll_into_view(TextPos p);
    void activate_link(const std::string& href);
    void scroll_to_anchor(const std::string& fragment);
    void relayout_if_needed();

    HWND hwnd_ = nullptr;
    HACCEL accel_ = nullptr;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<ID2D1HwndRenderTarget> rt_;
    DocumentView view_;

    std::wstring path_;
    float scroll_ = 0.0f;
    int wheel_remainder_ = 0;

    bool mouse_down_ = false;
    bool selecting_ = false;
    POINT down_pt_ = {};

    // Find (the standard Windows Find dialog, modeless).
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
    if (FAILED(d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
                                            D2D1::HwndRenderTargetProperties(hwnd_, size),
                                            rt_.GetAddressOf())))
        return false;
    view_.set_render_target(rt_.Get());
    return true;
}

void App::discard_render_target() {
    view_.set_render_target(nullptr);
    rt_.Reset();
}

float App::view_width() const {
    if (rt_) return rt_->GetSize().width;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return static_cast<float>(rc.right - rc.left);
}

float App::view_height() const {
    if (rt_) return rt_->GetSize().height;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return static_cast<float>(rc.bottom - rc.top);
}

D2D1_POINT_2F App::to_doc(LPARAM lp) const {
    FLOAT dpi_x = 96, dpi_y = 96;
    if (rt_) rt_->GetDpi(&dpi_x, &dpi_y);
    return D2D1::Point2F(static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / dpi_x,
                         static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / dpi_y + std::floor(scroll_));
}

void App::relayout_if_needed() {
    if (!view_.needs_layout(view_width())) return;
    view_.layout(view_width());
    update_scrollbar();
}

void App::paint() {
    if (!create_render_target()) return;
    relayout_if_needed();
    rt_->BeginDraw();
    view_.paint(rt_.Get(), scroll_, view_height());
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
    si.nPage = static_cast<UINT>(std::max(0.0f, view_height()));
    si.nPos = static_cast<int>(scroll_);
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void App::scroll_to(float y) {
    float max_scroll = std::max(0.0f, view_.content_height() - view_height());
    y = std::min(std::max(0.0f, y), max_scroll);
    if (y == scroll_) return;
    scroll_ = y;
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::open_file(const std::wstring& path_in) {
    std::wstring path = full_path(path_in);
    std::string bytes;
    DWORD err = 0;
    if (!read_whole_file(path, bytes, err)) {
        wchar_t* sys = nullptr;
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, err, 0, reinterpret_cast<wchar_t*>(&sys), 0, nullptr);
        std::wstring msg = L"Could not open\n" + path + L"\n\n" + (sys ? sys : L"");
        if (sys) LocalFree(sys);
        MessageBoxW(hwnd_, msg.c_str(), kAppName, MB_OK | MB_ICONERROR);
        return;
    }
    readmd::Document doc;
    if (!readmd::parse_markdown(bytes.data(), bytes.size(), doc)) {
        MessageBoxW(hwnd_, L"Could not read this file as Markdown.", kAppName, MB_OK | MB_ICONERROR);
        return;
    }
    path_ = path;
    view_.set_document(std::move(doc), dir_of(path_));

    std::size_t slash = path_.find_last_of(L"\\/");
    std::wstring title = path_.substr(slash == std::wstring::npos ? 0 : slash + 1) + L" - " + kAppName;
    SetWindowTextW(hwnd_, title.c_str());

    scroll_ = 0;
    if (rt_) relayout_if_needed();
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::show_open_dialog() {
    wchar_t file[32768] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"Markdown files (*.md;*.markdown;*.mdown;*.mkd)\0*.md;*.markdown;*.mdown;*.mkd\0"
                      L"Text files (*.txt)\0*.txt\0"
                      L"All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(file) / sizeof(file[0]));
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) open_file(file);
}

void App::copy_selection() { copy_text(view_.selected_text()); }

void App::scroll_into_view(TextPos p) {
    float top = 0, bottom = 0;
    if (!view_.position_extent(p, &top, &bottom)) return;
    float vh = view_height();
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
    int start_item = view_.item_at_or_below(scroll_);
    if (view_.find(find_text_, forward, (find_flags_ & FR_MATCHCASE) != 0, (find_flags_ & FR_WHOLEWORD) != 0,
                   start_item)) {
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
        D2D1_POINT_2F p = to_doc(MAKELPARAM(client.x, client.y));
        context_href_.clear();
        view_.link_at(p.x, p.y, &context_href_);
    }

    HMENU menu = CreatePopupMenu();
    if (!context_href_.empty()) {
        AppendMenuW(menu, MF_STRING, IDM_OPEN_LINK, L"&Open link");
        AppendMenuW(menu, MF_STRING, IDM_COPY_LINK, L"Copy link &address");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING | (view_.has_selection() ? 0 : MF_GRAYED), IDM_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_SELECT_ALL,
                L"Select &All\tCtrl+A");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_FIND, L"&Find...\tCtrl+F");
    AppendMenuW(menu, MF_STRING | (view_.has_document() ? 0 : MF_GRAYED), IDM_FIND_NEXT, L"Find &Next\tF3");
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
    float y = view_.heading_y(percent_decode(fragment));
    if (y >= 0) scroll_to(y - 12);
}

// Web and mail links open in the default browser or mail app. Relative
// links to Markdown files open in ReadMD. Nothing else is launched.
void App::activate_link(const std::string& href) {
    if (href.empty()) return;
    if (href[0] == '#') {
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
    open_file(path);
    if (!fragment.empty()) {
        relayout_if_needed();
        scroll_to_anchor(fragment);
    }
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
    switch (msg) {
    case WM_CONTEXTMENU:
        show_context_menu(lp);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDM_OPEN: show_open_dialog(); return 0;
        case IDM_EXIT: DestroyWindow(hwnd_); return 0;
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
        case IDM_ABOUT:
            MessageBoxW(hwnd_, L"ReadMD\nA free, lightweight Markdown reader.\nhttps://readmd.org",
                        L"About ReadMD", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        break;

    case WM_INITMENUPOPUP: {
        HMENU menu = reinterpret_cast<HMENU>(wp);
        EnableMenuItem(menu, IDM_COPY, MF_BYCOMMAND | (view_.has_selection() ? MF_ENABLED : MF_GRAYED));
        UINT doc = MF_BYCOMMAND | (view_.has_document() ? MF_ENABLED : MF_GRAYED);
        EnableMenuItem(menu, IDM_SELECT_ALL, doc);
        EnableMenuItem(menu, IDM_FIND, doc);
        EnableMenuItem(menu, IDM_FIND_NEXT, doc);
        EnableMenuItem(menu, IDM_FIND_PREV, doc);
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
        float page = std::max(kLineStep, view_height() - 2 * kLineStep);
        switch (LOWORD(wp)) {
        case SB_LINEUP: scroll_by(-kLineStep * 2); break;
        case SB_LINEDOWN: scroll_by(kLineStep * 2); break;
        case SB_PAGEUP: scroll_by(-page); break;
        case SB_PAGEDOWN: scroll_by(page); break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: scroll_to(static_cast<float>(si.nTrackPos)); break;
        case SB_TOP: scroll_to(0); break;
        case SB_BOTTOM: scroll_to(view_.content_height()); break;
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        wheel_remainder_ += GET_WHEEL_DELTA_WPARAM(wp);
        int notches = wheel_remainder_ / WHEEL_DELTA;
        wheel_remainder_ -= notches * WHEEL_DELTA;
        if (notches != 0) {
            if (lines == WHEEL_PAGESCROLL)
                scroll_by(-static_cast<float>(notches) * (view_height() - 2 * kLineStep));
            else
                scroll_by(-static_cast<float>(notches) * static_cast<float>(lines) * kLineStep);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        SetFocus(hwnd_);
        SetCapture(hwnd_);
        mouse_down_ = true;
        selecting_ = false;
        down_pt_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        D2D1_POINT_2F p = to_doc(lp);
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
        D2D1_POINT_2F p = to_doc(lp);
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
            if (y < 0) scroll_by(-kLineStep);
            else if (y > rc.bottom) scroll_by(kLineStep);
            D2D1_POINT_2F p = to_doc(lp);
            view_.set_selection(view_.anchor(), view_.hit_test(p.x, p.y));
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (mouse_down_) {
            mouse_down_ = false;
            ReleaseCapture();
            if (!selecting_) {
                view_.clear_selection();
                InvalidateRect(hwnd_, nullptr, FALSE);
                D2D1_POINT_2F p = to_doc(lp);
                std::string href;
                if (view_.link_at(p.x, p.y, &href)) activate_link(href);
            }
        }
        return 0;

    case WM_CAPTURECHANGED:
        mouse_down_ = false;
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd_, &pt);
            D2D1_POINT_2F p = to_doc(MAKELPARAM(pt.x, pt.y));
            LPCWSTR cursor = IDC_ARROW;
            if (view_.link_at(p.x, p.y, nullptr)) cursor = IDC_HAND;
            else if (view_.over_text(p.x, p.y)) cursor = IDC_IBEAM;
            SetCursor(LoadCursorW(nullptr, cursor));
            return TRUE;
        }
        break;

    case WM_KEYDOWN: {
        float page = std::max(kLineStep, view_height() - 2 * kLineStep);
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        switch (wp) {
        case VK_UP: scroll_by(-kLineStep * 2); return 0;
        case VK_DOWN: scroll_by(kLineStep * 2); return 0;
        case VK_PRIOR: scroll_by(-page); return 0;
        case VK_NEXT: scroll_by(page); return 0;
        case VK_SPACE: scroll_by(shift ? -page : page); return 0;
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

bool App::init(HINSTANCE instance, int show) {
    bool ok = SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf())) &&
              SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                            reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()))) &&
              view_.init(d2d_.Get(), dwrite_.Get());
    if (!ok) {
        MessageBoxW(nullptr, L"Direct2D/DirectWrite is not available on this system.", kAppName,
                    MB_OK | MB_ICONERROR);
        return false;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) return false;

    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_OPEN, L"&Open...\tCtrl+O");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"E&xit");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");
    HMENU edit = CreatePopupMenu();
    AppendMenuW(edit, MF_STRING, IDM_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(edit, MF_STRING, IDM_SELECT_ALL, L"Select &All\tCtrl+A");
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit, MF_STRING, IDM_FIND, L"&Find...\tCtrl+F");
    AppendMenuW(edit, MF_STRING, IDM_FIND_NEXT, L"Find &Next\tF3");
    AppendMenuW(edit, MF_STRING, IDM_FIND_PREV, L"Find &Previous\tShift+F3");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"&Edit");
    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&About ReadMD");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");

    ACCEL accels[] = {
        {FCONTROL | FVIRTKEY, 'O', IDM_OPEN},
        {FCONTROL | FVIRTKEY, 'C', IDM_COPY},
        {FCONTROL | FVIRTKEY, VK_INSERT, IDM_COPY},
        {FCONTROL | FVIRTKEY, 'A', IDM_SELECT_ALL},
        {FCONTROL | FVIRTKEY, 'F', IDM_FIND},
        {FVIRTKEY, VK_F3, IDM_FIND_NEXT},
        {FSHIFT | FVIRTKEY, VK_F3, IDM_FIND_PREV},
    };
    find_msg_ = RegisterWindowMessageW(FINDMSGSTRINGW);
    accel_ = CreateAcceleratorTableW(accels, static_cast<int>(sizeof(accels) / sizeof(accels[0])));

    // Initial size scales with the system DPI (the app is DPI-aware).
    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    int w = MulDiv(1000, dpi, 96), h = MulDiv(760, dpi, 96);

    hwnd_ = CreateWindowExW(0, kWindowClass, kAppName, WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                            CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, menu, instance, this);
    if (!hwnd_) return false;
    ShowWindow(hwnd_, show);
    UpdateWindow(hwnd_);
    return true;
}

int App::run() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (find_dlg_ && IsDialogMessageW(find_dlg_, &msg)) continue;
        if (!TranslateAcceleratorW(hwnd_, accel_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (accel_) DestroyAcceleratorTable(accel_);
    return static_cast<int>(msg.wParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int rc = 1;
    {
        App app;
        if (app.init(instance, show)) {
            int argc = 0;
            LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
            if (argv) {
                if (argc > 1) app.open_file(argv[1]);
                LocalFree(argv);
            }
            rc = app.run();
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return rc;
}
