// ReadMD for Windows: Win32 + Direct2D/DirectWrite.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Milestone 1: open a file (menu, Ctrl+O or command line), parse it with
// the core, draw headings and paragraphs, scroll. Only Direct2D 1.0 and
// DirectWrite 1.0 interfaces are used, so it runs on Windows 7 SP1.
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "readmd/document.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kAppName[] = L"ReadMD";
constexpr wchar_t kWindowClass[] = L"ReadMD.MainWindow";

enum CommandId : UINT {
    IDM_OPEN = 100,
    IDM_EXIT,
    IDM_ABOUT,
};

// Layout constants, in DIPs (1/96 inch).
constexpr float kMaxContentWidth = 860.0f;
constexpr float kSideMargin = 32.0f;
constexpr float kTopMargin = 28.0f;
constexpr float kBottomMargin = 48.0f;
constexpr float kIndentStep = 24.0f;
constexpr float kParagraphGap = 12.0f;
constexpr float kCodePadding = 12.0f;
constexpr float kLineStep = 20.0f;  // one "line" for arrows and the wheel

constexpr float kHeadingSizes[6] = {30.0f, 24.0f, 20.0f, 17.0f, 16.0f, 15.0f};
constexpr float kBodySize = 16.0f;
constexpr float kCodeSize = 14.0f;

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    // Invalid UTF-8 bytes become U+FFFD (no MB_ERR_INVALID_CHARS).
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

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

struct LaidOutBlock {
    readmd::BlockKind kind = readmd::BlockKind::Paragraph;
    int level = 0;
    ComPtr<IDWriteTextLayout> layout;
    float x = 0, y = 0;            // text origin
    float width = 0, height = 0;   // text box
};

class App {
public:
    bool init(HINSTANCE instance, int show);
    int run();
    void open_file(const std::wstring& path);

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    bool create_device_independent();
    bool create_render_target();
    void discard_render_target();
    void layout_document();
    void paint();
    void show_open_dialog();
    void scroll_to(float y);
    void scroll_by(float dy) { scroll_to(scroll_ + dy); }
    void update_scrollbar();
    float view_height() const;
    float view_width() const;

    HWND hwnd_ = nullptr;
    HACCEL accel_ = nullptr;

    ComPtr<ID2D1Factory> d2d_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteTextFormat> body_format_;
    ComPtr<IDWriteTextFormat> code_format_;
    ComPtr<IDWriteTextFormat> heading_formats_[6];

    ComPtr<ID2D1HwndRenderTarget> rt_;
    ComPtr<ID2D1SolidColorBrush> text_brush_;
    ComPtr<ID2D1SolidColorBrush> muted_brush_;
    ComPtr<ID2D1SolidColorBrush> code_bg_brush_;
    ComPtr<ID2D1SolidColorBrush> rule_brush_;

    readmd::Document doc_;
    bool has_doc_ = false;
    std::wstring path_;
    std::vector<LaidOutBlock> laid_out_;
    ComPtr<IDWriteTextLayout> hint_layout_;
    float laid_out_width_ = -1.0f;
    float content_height_ = 0.0f;
    float scroll_ = 0.0f;
    int wheel_remainder_ = 0;
};

bool App::create_device_independent() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) return false;

    auto make = [&](const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight,
                    ComPtr<IDWriteTextFormat>& out) {
        HRESULT hr = dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                               DWRITE_FONT_STRETCH_NORMAL, size, L"",
                                               out.GetAddressOf());
        if (SUCCEEDED(hr)) out->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        return SUCCEEDED(hr);
    };
    if (!make(L"Segoe UI", kBodySize, DWRITE_FONT_WEIGHT_NORMAL, body_format_)) return false;
    if (!make(L"Consolas", kCodeSize, DWRITE_FONT_WEIGHT_NORMAL, code_format_)) return false;
    for (int i = 0; i < 6; ++i) {
        DWRITE_FONT_WEIGHT w = i < 2 ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_BOLD;
        if (!make(L"Segoe UI", kHeadingSizes[i], w, heading_formats_[i])) return false;
    }
    return true;
}

bool App::create_render_target() {
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rc.right - rc.left),
                                   static_cast<UINT32>(rc.bottom - rc.top));
    if (FAILED(d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
                                            D2D1::HwndRenderTargetProperties(hwnd_, size),
                                            rt_.GetAddressOf()))) return false;
    rt_->CreateSolidColorBrush(D2D1::ColorF(0x1F2328), text_brush_.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0x656D76), muted_brush_.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0xF3F4F6), code_bg_brush_.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0xD8DEE4), rule_brush_.GetAddressOf());
    return true;
}

void App::discard_render_target() {
    text_brush_.Reset();
    muted_brush_.Reset();
    code_bg_brush_.Reset();
    rule_brush_.Reset();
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

void App::layout_document() {
    float width = view_width();
    laid_out_width_ = width;
    laid_out_.clear();
    hint_layout_.Reset();

    float content_w = std::min(kMaxContentWidth, std::max(120.0f, width - 2 * kSideMargin));
    float left = std::max(kSideMargin, (width - content_w) / 2);

    if (!has_doc_) {
        const wchar_t hint[] = L"Open a Markdown file with File → Open (Ctrl+O).";
        dwrite_->CreateTextLayout(hint, static_cast<UINT32>(wcslen(hint)), body_format_.Get(),
                                  content_w, 1000.0f, hint_layout_.GetAddressOf());
        if (hint_layout_) hint_layout_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        content_height_ = 0;
        return;
    }

    float y = kTopMargin;
    bool first = true;
    laid_out_.reserve(doc_.blocks.size());
    for (const readmd::Block& b : doc_.blocks) {
        LaidOutBlock out;
        out.kind = b.kind;
        out.level = b.level;
        float indent = kIndentStep * static_cast<float>(std::min(b.indent, 8));
        float x = left + indent;
        float w = std::max(60.0f, content_w - indent);

        IDWriteTextFormat* format = body_format_.Get();
        float gap_before = 0, gap_after = kParagraphGap;
        if (b.kind == readmd::BlockKind::Heading) {
            int lvl = std::min(std::max(b.level, 1), 6);
            format = heading_formats_[lvl - 1].Get();
            gap_before = first ? 0.0f : (lvl <= 2 ? 24.0f : 18.0f);
            gap_after = lvl <= 2 ? 14.0f : 8.0f;
        } else if (b.kind == readmd::BlockKind::Code) {
            format = code_format_.Get();
            x += kCodePadding;
            w = std::max(40.0f, w - 2 * kCodePadding);
            gap_before = 2.0f;
            gap_after = kParagraphGap + 4.0f;
        }

        std::wstring text = utf8_to_wide(b.text);
        if (text.empty() && b.kind != readmd::BlockKind::Code) continue;
        if (FAILED(dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format,
                                             w, 1.0e6f, out.layout.GetAddressOf()))) continue;
        DWRITE_TEXT_METRICS m = {};
        out.layout->GetMetrics(&m);

        y += gap_before;
        if (b.kind == readmd::BlockKind::Code) y += kCodePadding;
        out.x = x;
        out.y = y;
        out.width = w;
        out.height = m.height;
        y += m.height;
        if (b.kind == readmd::BlockKind::Code) y += kCodePadding;
        if (b.kind == readmd::BlockKind::Heading && b.level <= 2) y += 8.0f;  // room for the rule
        y += gap_after;
        laid_out_.push_back(std::move(out));
        first = false;
    }
    content_height_ = y + kBottomMargin;
}

void App::paint() {
    if (!create_render_target()) return;
    if (laid_out_width_ != view_width()) {
        layout_document();
        update_scrollbar();
    }

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(D2D1::ColorF::White));

    float vh = view_height();
    if (!has_doc_) {
        if (hint_layout_) {
            DWRITE_TEXT_METRICS m = {};
            hint_layout_->GetMetrics(&m);
            float w = std::min(kMaxContentWidth, std::max(120.0f, view_width() - 2 * kSideMargin));
            float x = std::max(kSideMargin, (view_width() - w) / 2);
            rt_->DrawTextLayout(D2D1::Point2F(x, (vh - m.height) / 2), hint_layout_.Get(),
                                muted_brush_.Get());
        }
    } else {
        rt_->SetTransform(D2D1::Matrix3x2F::Translation(0, -std::floor(scroll_)));
        float top = scroll_, bottom = scroll_ + vh;
        for (const LaidOutBlock& b : laid_out_) {
            float box_top = b.y - kCodePadding, box_bottom = b.y + b.height + kCodePadding + 8.0f;
            if (box_bottom < top) continue;
            if (box_top > bottom) break;
            if (b.kind == readmd::BlockKind::Code) {
                D2D1_ROUNDED_RECT r = {D2D1::RectF(b.x - kCodePadding, b.y - kCodePadding,
                                                   b.x + b.width + kCodePadding,
                                                   b.y + b.height + kCodePadding), 6.0f, 6.0f};
                rt_->FillRoundedRectangle(r, code_bg_brush_.Get());
            }
            rt_->DrawTextLayout(D2D1::Point2F(b.x, b.y), b.layout.Get(), text_brush_.Get());
            if (b.kind == readmd::BlockKind::Heading && b.level <= 2) {
                float ly = b.y + b.height + 6.0f;
                rt_->DrawLine(D2D1::Point2F(b.x, ly), D2D1::Point2F(b.x + b.width, ly),
                              rule_brush_.Get(), 1.0f);
            }
        }
    }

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
    si.nMax = has_doc_ ? static_cast<int>(std::ceil(content_height_)) - 1 : 0;
    si.nPage = static_cast<UINT>(std::max(0.0f, view_height()));
    si.nPos = static_cast<int>(scroll_);
    SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void App::scroll_to(float y) {
    float max_scroll = std::max(0.0f, content_height_ - view_height());
    y = std::min(std::max(0.0f, y), max_scroll);
    if (y == scroll_) return;
    scroll_ = y;
    update_scrollbar();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::open_file(const std::wstring& path) {
    std::string bytes;
    DWORD err = 0;
    if (!read_whole_file(path, bytes, err)) {
        wchar_t* sys = nullptr;
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                           FORMAT_MESSAGE_IGNORE_INSERTS,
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
    doc_ = std::move(doc);
    has_doc_ = true;
    path_ = path;

    const wchar_t* name = path_.c_str();
    for (const wchar_t* p = name; *p; ++p)
        if (*p == L'\\' || *p == L'/') name = p + 1;
    std::wstring title = std::wstring(name) + L" - " + kAppName;
    SetWindowTextW(hwnd_, title.c_str());

    scroll_ = 0;
    layout_document();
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
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDM_OPEN: show_open_dialog(); return 0;
        case IDM_EXIT: DestroyWindow(hwnd_); return 0;
        case IDM_ABOUT:
            MessageBoxW(hwnd_, L"ReadMD\nA free, lightweight Markdown reader.\nhttps://readmd.org",
                        L"About ReadMD", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        break;

    case WM_SIZE:
        if (rt_) rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        else create_render_target();  // so sizes below are in DIPs
        layout_document();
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
        case SB_BOTTOM: scroll_to(content_height_); break;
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
        case VK_END: scroll_to(content_height_); return 0;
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
    if (!create_device_independent()) {
        MessageBoxW(nullptr, L"Direct2D/DirectWrite is not available on this system.", kAppName,
                    MB_OK | MB_ICONERROR);
        return false;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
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
    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&About ReadMD");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");

    ACCEL accels[] = {{FCONTROL | FVIRTKEY, 'O', IDM_OPEN}};
    accel_ = CreateAcceleratorTableW(accels, 1);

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
