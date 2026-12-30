// ReadMD for Windows: Page setup and Print.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The dialogs are Windows' own. Pages are drawn with GDI onto the printer, so
// text stays text (sharp, and searchable in a PDF) and this works on Windows 7,
// whose Direct2D cannot print.
#include "print.h"

#include <commdlg.h>
#include <dlgs.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

#include "view.h"

namespace readmd_win {

namespace {

constexpr wchar_t kSettings[] = L"Software\\ReadMD";

// The printer and paper chosen, kept while ReadMD runs.
HGLOBAL g_mode = nullptr, g_names = nullptr;

DWORD load(const wchar_t* name, DWORD fallback) {
    DWORD value = 0, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kSettings, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return fallback;
    return value;
}

void save(const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kSettings, name, REG_DWORD, &value, sizeof(value));
}

// Margins in hundredths of a millimetre; 20 mm unless changed.
RECT load_margins() {
    auto one = [](const wchar_t* name) { return static_cast<LONG>(std::min<DWORD>(load(name, 2000), 10000)); };
    return {one(L"MarginLeft"), one(L"MarginTop"), one(L"MarginRight"), one(L"MarginBottom")};
}

// The default printer's settings, with the saved paper and orientation.
void ensure_printer() {
    if (g_mode) return;
    PRINTDLGW pd = {};
    pd.lStructSize = sizeof(pd);
    pd.Flags = PD_RETURNDEFAULT;
    if (!PrintDlgW(&pd)) return;  // no printer installed
    g_mode = pd.hDevMode;
    g_names = pd.hDevNames;
    if (!g_mode) return;
    if (auto* mode = static_cast<DEVMODEW*>(GlobalLock(g_mode))) {
        const DWORD paper = load(L"PaperSize", 0), orientation = load(L"Orientation", 0);
        if (paper) {
            mode->dmPaperSize = static_cast<short>(paper);
            mode->dmFields |= DM_PAPERSIZE;
        }
        if (orientation == DMORIENT_PORTRAIT || orientation == DMORIENT_LANDSCAPE) {
            mode->dmOrientation = static_cast<short>(orientation);
            mode->dmFields |= DM_ORIENTATION;
        }
        GlobalUnlock(g_mode);
    }
}

void tell(HWND owner, const wchar_t* text) { MessageBoxW(owner, text, L"ReadMD", MB_OK | MB_ICONINFORMATION); }

COLORREF rgb(int color) {
    const UINT32 c = theme_color(static_cast<Color>(color), false);
    return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
}

// The "Page numbers" box, added to the Print window next to Copies. The
// dialog doesn't pass its window to the callback in every case, so the box is
// placed beside the Collate tick box, wherever that is.
class NumbersBox final : public IPrintDialogCallback {
public:
    explicit NumbersBox(bool on) : on(on) {}
    bool on;  // what the box says

    // Lives on the stack.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IPrintDialogCallback)) {
            *out = static_cast<IPrintDialogCallback*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE InitDone() override { return add(); }
    HRESULT STDMETHODCALLTYPE SelectionChange() override { return add(); }
    HRESULT STDMETHODCALLTYPE HandleMessage(HWND, UINT, WPARAM, LPARAM, LRESULT*) override {
        // Never add the box from here: messages arrive while the page is still
        // being built, and creating the box sends more of them.
        return S_FALSE;
    }

private:
    bool added_ = false;
    WNDPROC button_ = nullptr;

    // Always S_FALSE: the dialog carries on as usual.
    HRESULT add() {
        if (!added_) EnumThreadWindows(GetCurrentThreadId(), in_window, reinterpret_cast<LPARAM>(this));
        return S_FALSE;
    }
    static BOOL CALLBACK in_window(HWND window, LPARAM self) {
        EnumChildWindows(window, at_child, self);
        return !reinterpret_cast<NumbersBox*>(self)->added_;
    }
    static BOOL CALLBACK at_child(HWND child, LPARAM param) {
        auto* self = reinterpret_cast<NumbersBox*>(param);
        wchar_t kind[16] = {};
        GetClassNameW(child, kind, 16);
        if (GetDlgCtrlID(child) != chx1 || _wcsicmp(kind, L"Button") != 0) return TRUE;

        const HWND page = GetParent(child);
        RECT at = {}, unit = {0, 0, 80, 22};
        GetWindowRect(child, &at);
        MapWindowPoints(nullptr, page, reinterpret_cast<POINT*>(&at), 2);
        MapDialogRect(page, &unit);
        self->added_ = true;  // before creating, so it can only happen once
        const HWND box = CreateWindowExW(0, L"BUTTON", L"Page &numbers",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, at.left,
                                         at.top + unit.bottom, unit.right, at.bottom - at.top, page, nullptr, nullptr,
                                         nullptr);
        if (!box) return FALSE;
        SendMessageW(box, WM_SETFONT, SendMessageW(child, WM_GETFONT, 0, 0), FALSE);
        SendMessageW(box, BM_SETCHECK, self->on ? BST_CHECKED : BST_UNCHECKED, 0);
        SetWindowPos(box, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetWindowLongPtrW(box, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->button_ = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(box, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(box_proc)));
        // The collate picture reaches down over the box; stop it painting there.
        if (const HWND picture = GetDlgItem(page, ico1))
            SetWindowLongPtrW(picture, GWL_STYLE, GetWindowLongPtrW(picture, GWL_STYLE) | WS_CLIPSIBLINGS);
        return FALSE;
    }
    // The box is gone by the time the dialog returns, so note every change.
    static LRESULT CALLBACK box_proc(HWND box, UINT message, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<NumbersBox*>(GetWindowLongPtrW(box, GWLP_USERDATA));
        const LRESULT result = CallWindowProcW(self->button_, box, message, wp, lp);
        if (message == BM_CLICK || message == BM_SETCHECK || message == WM_LBUTTONUP || message == WM_KEYUP)
            self->on = CallWindowProcW(self->button_, box, BM_GETCHECK, 0, 0) == BST_CHECKED;
        return result;
    }
};

// True for Microsoft Print to PDF, which asks for a file with an empty name box.
bool asks_for_pdf(HGLOBAL names) {
    if (!names) return false;
    const auto* n = static_cast<const DEVNAMES*>(GlobalLock(names));
    if (!n) return false;
    const auto* text = reinterpret_cast<const wchar_t*>(n);
    const bool pdf = wcscmp(text + n->wOutputOffset, L"PORTPROMPT:") == 0 && wcsstr(text + n->wDeviceOffset, L"PDF");
    GlobalUnlock(names);
    return pdf;
}

// Asks where to save the PDF, offering the document's name. Empty if closed.
std::wstring ask_pdf_path(HWND owner, const std::wstring& title) {
    const std::wstring::size_type dot = title.find_last_of(L'.');
    const std::wstring name = (dot == std::wstring::npos || dot == 0 ? title : title.substr(0, dot)) + L".pdf";
    wchar_t path[32768] = {};
    wcsncpy_s(path, name.c_str(), _TRUNCATE);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = owner;
    of.lpstrFilter = L"PDF (*.pdf)\0*.pdf\0";
    of.lpstrFile = path;
    of.nMaxFile = static_cast<DWORD>(sizeof(path) / sizeof(path[0]));
    of.lpstrDefExt = L"pdf";
    of.lpstrTitle = L"Save as PDF";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    return GetSaveFileNameW(&of) ? std::wstring(path) : std::wstring();
}

// The page number, at the bottom right.
void print_number(HDC dc, int page, const RECT& area, int dpy) {
    const HFONT font = CreateFontW(-MulDiv(9, dpy, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
                                   L"Segoe UI");
    const std::wstring text = std::to_wstring(page);
    const HGDIOBJ old = SelectObject(dc, font);
    SetTextAlign(dc, TA_RIGHT | TA_TOP | TA_NOUPDATECP);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, rgb(kMuted));
    TextOutW(dc, area.right, area.bottom + MulDiv(4, dpy, 72), text.c_str(), static_cast<int>(text.size()));
    SelectObject(dc, old);
    DeleteObject(font);
}

// Printing more pages than this asks first. Above the second number it also warns:
// Windows' PDF printer holds about 1 MB for each page and leaves pages out when
// its memory runs out.
constexpr int kAskAbove = 50, kWarnAbove = 3000;

// The small window shown while pages are prepared and printed. ReadMD's own
// window is disabled meanwhile, and messages are handled between pages, so
// Windows doesn't see a program that has stopped answering.
class Progress {
public:
    explicit Progress(HWND owner) : owner_(owner) {
        EnableWindow(owner_, FALSE);
        window_ = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(110), owner_, proc,
                                     reinterpret_cast<LPARAM>(&cancelled_));
        if (window_) ShowWindow(window_, SW_SHOW);
    }
    ~Progress() { close(); }
    void close() {
        if (!window_) return;
        EnableWindow(owner_, TRUE);  // first, so the focus comes back to it
        DestroyWindow(window_);
        window_ = nullptr;
    }
    // Shows the text and handles waiting input. False once Cancel was pressed.
    bool step(const std::wstring& text) {
        if (window_) SetDlgItemTextW(window_, 101, text.c_str());
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {  // Windows is closing us: hand it on
                PostQuitMessage(static_cast<int>(msg.wParam));
                return false;
            }
            if (window_ && IsDialogMessageW(window_, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return !cancelled_;
    }

private:
    static INT_PTR CALLBACK proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_INITDIALOG) {
            SetWindowLongPtrW(window, DWLP_USER, lp);
            return TRUE;
        }
        if (message != WM_COMMAND || LOWORD(wp) != IDCANCEL) return FALSE;
        *reinterpret_cast<bool*>(GetWindowLongPtrW(window, DWLP_USER)) = true;
        return TRUE;
    }
    HWND owner_, window_ = nullptr;
    bool cancelled_ = false;
};
}  // namespace

void show_page_setup(HWND owner) {
    ensure_printer();
    wchar_t measure[2] = L"0";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_IMEASURE, measure, 2);
    const bool inches = measure[0] == L'1';
    // The dialog counts in thousandths of an inch or hundredths of a mm.
    auto shown = [&](LONG mm) { return inches ? MulDiv(mm, 1000, 2540) : mm; };
    auto kept = [&](LONG v) { return static_cast<DWORD>(inches ? MulDiv(v, 2540, 1000) : v); };

    const RECT m = load_margins();
    PAGESETUPDLGW ps = {};
    ps.lStructSize = sizeof(ps);
    ps.hwndOwner = owner;
    ps.hDevMode = g_mode;
    ps.hDevNames = g_names;
    ps.Flags = PSD_MARGINS | (inches ? PSD_INTHOUSANDTHSOFINCHES : PSD_INHUNDREDTHSOFMILLIMETERS);
    ps.rtMargin = {shown(m.left), shown(m.top), shown(m.right), shown(m.bottom)};
    const BOOL ok = PageSetupDlgW(&ps);
    g_mode = ps.hDevMode;
    g_names = ps.hDevNames;
    if (!ok) {
        if (CommDlgExtendedError()) tell(owner, L"Windows couldn't open Page Setup. Is a printer installed?");
        return;
    }
    save(L"MarginLeft", kept(ps.rtMargin.left));
    save(L"MarginTop", kept(ps.rtMargin.top));
    save(L"MarginRight", kept(ps.rtMargin.right));
    save(L"MarginBottom", kept(ps.rtMargin.bottom));
    if (g_mode) {
        if (auto* mode = static_cast<DEVMODEW*>(GlobalLock(g_mode))) {
            if (mode->dmFields & DM_PAPERSIZE) save(L"PaperSize", static_cast<DWORD>(mode->dmPaperSize));
            if (mode->dmFields & DM_ORIENTATION) save(L"Orientation", static_cast<DWORD>(mode->dmOrientation));
            GlobalUnlock(g_mode);
        }
    }
}

void print_document(HWND owner, const DocumentView& view, ID2D1Factory* d2d, IDWriteFactory* dwrite,
                    const std::wstring& title) {
    static bool busy = false;
    if (busy || !view.has_document()) return;
    ensure_printer();

    NumbersBox numbers(load(L"PageNumbers", 1) != 0);
    PRINTPAGERANGE range = {1, 1};
    PRINTDLGEXW pd = {};
    pd.lStructSize = sizeof(pd);
    pd.hwndOwner = owner;
    pd.hDevMode = g_mode;
    pd.hDevNames = g_names;
    pd.Flags = PD_RETURNDC | PD_USEDEVMODECOPIESANDCOLLATE | PD_NOSELECTION | PD_NOCURRENTPAGE;
    pd.nMaxPageRanges = 1;
    pd.lpPageRanges = &range;
    pd.nMinPage = 1;
    pd.nMaxPage = 0xFFFF;  // counted once the paper is known
    pd.nCopies = 1;
    pd.nStartPage = START_PAGE_GENERAL;
    pd.lpCallback = static_cast<IPrintDialogCallback*>(&numbers);
    const HRESULT shown = PrintDlgExW(&pd);
    g_mode = pd.hDevMode;
    g_names = pd.hDevNames;
    if (FAILED(shown)) {
        tell(owner, L"Windows couldn't open Print. Is a printer installed?");
        return;
    }
    if (pd.dwResultAction != PD_RESULT_CANCEL) save(L"PageNumbers", numbers.on ? 1u : 0u);
    if (pd.dwResultAction != PD_RESULT_PRINT) {
        if (pd.hDC) DeleteDC(pd.hDC);
        return;
    }
    if (!pd.hDC) return;
    const HDC dc = pd.hDC;
    busy = true;
    const HCURSOR before = SetCursor(LoadCursorW(nullptr, IDC_WAIT));

    // Printer pixels. 96 DIPs are one inch on paper.
    const int dpx = GetDeviceCaps(dc, LOGPIXELSX), dpy = GetDeviceCaps(dc, LOGPIXELSY);
    const int off_x = GetDeviceCaps(dc, PHYSICALOFFSETX), off_y = GetDeviceCaps(dc, PHYSICALOFFSETY);
    const RECT m = load_margins();
    RECT area;
    area.left = std::max(0, MulDiv(m.left, dpx, 2540) - off_x);
    area.top = std::max(0, MulDiv(m.top, dpy, 2540) - off_y);
    area.right = std::min<LONG>(GetDeviceCaps(dc, HORZRES),
                                GetDeviceCaps(dc, PHYSICALWIDTH) - MulDiv(m.right, dpx, 2540) - off_x);
    area.bottom = std::min<LONG>(GetDeviceCaps(dc, VERTRES),
                                 GetDeviceCaps(dc, PHYSICALHEIGHT) - MulDiv(m.bottom, dpy, 2540) - off_y);
    // A page number sits just under the text, inside the printable area.
    const int number_line = MulDiv(16, dpy, 72);
    if (numbers.on) area.bottom = std::min<LONG>(area.bottom, GetDeviceCaps(dc, VERTRES) - number_line);

    // A second view of the document: light, with every section open.
    ComPtr<ID2D1DCRenderTarget> brushes_target;  // only to make the view's brushes
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    DocumentView paper;
    if (area.right - area.left < dpx || area.bottom - area.top < dpy) {
        tell(owner, L"The margins leave too little room on this paper. Change them in Page Setup.");
    } else if (dpx > 0 && dpy > 0 && paper.init(d2d, dwrite) &&
               SUCCEEDED(d2d->CreateDCRenderTarget(&props, brushes_target.GetAddressOf()))) {
        paper.set_render_target(brushes_target.Get());
        view.copy_for_print(paper);
        const float sx = dpx / 96.0f, sy = dpy / 96.0f;
        const float width = (area.right - area.left) / sx;
        Progress progress(owner);
        bool wanted = progress.step(L"Preparing pages...");
        std::vector<double> breaks;
        if (wanted)
            breaks = paper.paginate(width, (area.bottom - area.top) / sy, [&](int done) {
                return wanted = progress.step(L"Preparing pages: " + std::to_wstring(done));
            });
        const int pages = static_cast<int>(breaks.size()) - 1;
        int from = 1, to = pages;
        if (pd.Flags & PD_PAGENUMS) {
            from = std::max<int>(1, range.nFromPage);
            to = std::min<int>(pages, range.nToPage);
        }
        const int copies = std::max<int>(1, pd.nCopies);
        const long long total = static_cast<long long>(std::max(0, to - from + 1)) * copies;
        if (wanted && total > kAskAbove) {
            progress.close();
            std::wstring ask = L"This will print " + std::to_wstring(total) + L" pages. Print them?";
            UINT style = MB_YESNO | MB_ICONQUESTION;
            if (total > kWarnAbove) {
                ask += L"\n\nA PDF this long can come out with pages missing if the PC runs short of memory. "
                       L"Printing it in parts, with a page range, is safer.";
                style = MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2;
            }
            wanted = MessageBoxW(owner, ask.c_str(), L"ReadMD", style) == IDYES;
        }
        std::wstring pdf;
        if (wanted && from <= to && !(pd.Flags & PD_PRINTTOFILE) && asks_for_pdf(g_names)) {
            progress.close();
            pdf = ask_pdf_path(owner, title);
            wanted = !pdf.empty();
        }
        if (!wanted) {
            // Cancelled: nothing has gone to the printer.
        } else if (from > to) {
            tell(owner, L"The document has no such pages.");
        } else {
            DOCINFOW info = {};
            info.cbSize = sizeof(info);
            info.lpszDocName = title.c_str();
            if (!pdf.empty()) info.lpszOutput = pdf.c_str();
            if (StartDocW(dc, &info) > 0) {
                Progress sending(owner);
                long long sent = 0;
                bool good = true;
                for (int copy = 0; good && wanted && copy < copies; ++copy) {
                    for (int p = from; good && p <= to; ++p) {
                        wanted = sending.step(L"Printing page " + std::to_wstring(++sent) + L" of " +
                                              std::to_wstring(total));
                        if (!wanted) break;                        if (StartPage(dc) <= 0) {
                            good = false;
                            break;
                        }
                        paper.print_page(dc, area, sx, sy, breaks[static_cast<std::size_t>(p) - 1],
                                         breaks[static_cast<std::size_t>(p)]);
                        if (numbers.on) print_number(dc, p, area, dpy);
                        good = EndPage(dc) > 0;
                    }
                }
                sending.close();
                if (!wanted) {
                    AbortDoc(dc);
                } else if (good) {
                    EndDoc(dc);
                } else {
                    AbortDoc(dc);
                    tell(owner, L"Printing stopped. Check the printer.");
                }
            } else if (GetLastError() != ERROR_CANCELLED) {  // e.g. "Save as" was closed
                tell(owner, L"The printer didn't accept the document.");
            }
        }
    }
    paper.set_render_target(nullptr);
    DeleteDC(dc);
    SetCursor(before);
    busy = false;
}

// ---- The parts of DocumentView that are only for paper ----

void DocumentView::copy_for_print(DocumentView& out) const {
    out.doc_ = doc_;
    out.base_dir_ = base_dir_;
    out.has_doc_ = has_doc_;
    out.images_.clear();
    out.image_index_.clear();
    out.anchor_ = out.focus_ = TextPos();
    out.doc_.fold_open.assign(out.doc_.fold_open.size(), true);
    for (readmd::Block& b : out.doc_.blocks)
        if (b.fold_head) b.content.text.replace(0, 3, "\xE2\x96\xBE");
    out.reset_units();
}

std::vector<double> DocumentView::paginate(float width, double page_height, const std::function<bool(int)>& more) {
    layout(width + 2 * 32.0f);  // the screen layout's side margins, not printed
    const int n = static_cast<int>(units_.size());
    std::vector<double> breaks(1, 0.0);
    if (n == 0) {
        breaks.push_back(page_height);
        return breaks;
    }
    double top = 0;
    for (;;) {
        const int first = unit_at(top);
        std::vector<std::pair<double, double>> whole;  // spans a page must not cut
        int k = first;
        for (; k < n && top_of(k) < top + page_height; ++k) {
            const Laid& l = ensure(k);
            const double y = top_of(k);
            // A table row stays whole: a cell's text plus its padding. A
            // little under the 6 DIPs, so a page can end between two rows.
            const bool table = doc_.blocks[units_[static_cast<std::size_t>(k)].block].kind == readmd::BlockKind::Table;
            for (const TextItem& it : l.items) {
                if (!it.layout) continue;
                if (table) {
                    DWRITE_TEXT_METRICS tm = {};
                    it.layout->GetMetrics(&tm);
                    whole.emplace_back(y + it.y - 5.5, y + it.y + tm.height + 5.5);
                }
                UINT32 count = 0;
                it.layout->GetLineMetrics(nullptr, 0, &count);
                std::vector<DWRITE_LINE_METRICS> lines(count);
                if (!count || FAILED(it.layout->GetLineMetrics(lines.data(), count, &count))) continue;
                double line_top = y + it.y;
                for (const DWRITE_LINE_METRICS& line : lines) {
                    whole.emplace_back(line_top, line_top + line.height);
                    line_top += line.height;
                }
            }
            for (const ImageBox& box : l.images) whole.emplace_back(y + box.r.top, y + box.r.bottom);
        }
        // The screen's margin under the last line (48 DIPs) never needs a page.
        if (k >= n && top_of(n) - 48 <= top + page_height) {
            breaks.push_back(top_of(n));
            return breaks;
        }

        double cut = top + page_height;
        for (bool moved = true; moved;) {
            moved = false;
            for (const auto& s : whole)
                if (s.first + 0.01 < cut && cut < s.second - 0.01) {
                    cut = s.first;
                    moved = true;
                }
        }
        // A heading goes with what follows it, not alone at the foot of a page.
        for (const HeadingInfo& h : headings_) {
            if (h.unit < first || h.unit >= k) continue;
            const double at = top_of(h.unit);
            if (at > top + page_height / 2 && at < cut && at + heights_[static_cast<std::size_t>(h.unit)] + 40 > cut)
                cut = at;
        }
        if (cut < top + page_height / 4) cut = top + page_height;  // taller than a page: cut it
        breaks.push_back(cut);
        top = cut;
        trim_cache(first, k);
        if (!more(static_cast<int>(breaks.size()) - 1)) return breaks;
    }
}

namespace {

// True for the colour emoji font.
bool is_colour_font(IDWriteFontFace* face) {
    const void* data = nullptr;
    UINT32 size = 0;
    void* context = nullptr;
    BOOL found = FALSE;
    if (FAILED(face->TryGetFontTable(DWRITE_MAKE_OPENTYPE_TAG('C', 'O', 'L', 'R'), &data, &size, &context, &found)))
        return false;
    if (found) face->ReleaseFontTable(context);
    return found != FALSE;
}

// Turns a glyph's outline into a GDI path.
class PathSink final : public IDWriteGeometrySink {
public:
    PathSink(HDC dc, float x0, float y0, float sx, float sy) : dc_(dc), x0_(x0), y0_(y0), sx_(sx), sy_(sy) {}

    // These objects live on the stack.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(ID2D1SimplifiedGeometrySink)) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE mode) override {
        SetPolyFillMode(dc_, mode == D2D1_FILL_MODE_WINDING ? WINDING : ALTERNATE);
    }
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F start, D2D1_FIGURE_BEGIN) override {
        const POINT p = at(start);
        MoveToEx(dc_, p.x, p.y, nullptr);
    }
    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* points, UINT32 count) override {
        for (UINT32 i = 0; i < count; ++i) {
            const POINT p = at(points[i]);
            LineTo(dc_, p.x, p.y);
        }
    }
    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* curves, UINT32 count) override {
        for (UINT32 i = 0; i < count; ++i) {
            const POINT p[3] = {at(curves[i].point1), at(curves[i].point2), at(curves[i].point3)};
            PolyBezierTo(dc_, p, 3);
        }
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END) override { CloseFigure(dc_); }
    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }

private:
    POINT at(D2D1_POINT_2F p) const {
        return {static_cast<LONG>(std::lround(x0_ + p.x * sx_)), static_cast<LONG>(std::lround(y0_ + p.y * sy_))};
    }
    HDC dc_;
    float x0_, y0_, sx_, sy_;
};

// Draws DirectWrite text on a GDI printer. Coordinates arrive in page DIPs.
class GdiText final : public IDWriteTextRenderer {
public:
    GdiText(HDC dc, IDWriteGdiInterop* gdi, float x0, float y0, float sx, float sy)
        : dc_(dc), gdi_(gdi), x0_(x0), y0_(y0), sx_(sx), sy_(sy) {}
    COLORREF color = 0;  // of text with no style colour of its own
    // Device rows of the page. A line whose baseline is outside belongs to
    // the page before or after; clipping alone leaves slivers of it.
    int first_row = 0, last_row = 0x7FFFFFFF;

    int x(float dip) const { return static_cast<int>(std::lround(x0_ + dip * sx_)); }
    int y(float dip) const { return static_cast<int>(std::lround(y0_ + dip * sy_)); }

    // These objects live on the stack.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWritePixelSnapping) || id == __uuidof(IDWriteTextRenderer)) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* off) override {
        *off = TRUE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override {
        *m = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* p) override {
        *p = 1;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT left, FLOAT baseline, DWRITE_MEASURING_MODE,
                                           const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*,
                                           IUnknown* effect) override {
        if (!run->glyphCount || y(baseline) < first_row || y(baseline) > last_row) return S_OK;
        // Emoji are drawn as shapes: as text, Windows' PDF printer keeps the
        // large emoji font once for every page and runs out of memory.
        if (is_colour_font(run->fontFace)) {
            outline(left, baseline, run, color_of(effect));
            return S_OK;
        }        LOGFONTW font = {};
        if (FAILED(gdi_->ConvertFontFaceToLOGFONT(run->fontFace, &font))) return S_OK;
        font.lfHeight = -static_cast<LONG>(std::lround(run->fontEmSize * sy_));
        font.lfWidth = 0;
        const HFONT handle = CreateFontIndirectW(&font);
        if (!handle) return S_OK;

        // Where each glyph starts, so rounding never adds up along the line.
        const bool rtl = (run->bidiLevel & 1) != 0;
        std::vector<POINT> at(run->glyphCount);
        float pen = left;
        for (UINT32 i = 0; i < run->glyphCount; ++i) {
            const float advance = run->glyphAdvances ? run->glyphAdvances[i] : 0.0f;
            const DWRITE_GLYPH_OFFSET off = run->glyphOffsets ? run->glyphOffsets[i] : DWRITE_GLYPH_OFFSET();
            if (rtl) pen -= advance;
            at[i] = {x(rtl ? pen - off.advanceOffset : pen + off.advanceOffset), y(baseline - off.ascenderOffset)};
            if (!rtl) pen += advance;
        }
        std::vector<int> steps(run->glyphCount * 2, 0);  // x, y to the next glyph
        for (UINT32 i = 0; i + 1 < run->glyphCount; ++i) {
            steps[i * 2] = at[i + 1].x - at[i].x;
            steps[i * 2 + 1] = at[i].y - at[i + 1].y;  // ETO_PDY counts upwards
        }

        const HGDIOBJ old = SelectObject(dc_, handle);
        SetTextAlign(dc_, TA_LEFT | TA_BASELINE | TA_NOUPDATECP);
        SetBkMode(dc_, TRANSPARENT);
        SetTextColor(dc_, color_of(effect));
        ExtTextOutW(dc_, at[0].x, at[0].y, ETO_GLYPH_INDEX | ETO_PDY, nullptr,
                    reinterpret_cast<LPCWSTR>(run->glyphIndices), run->glyphCount, steps.data());
        SelectObject(dc_, old);
        DeleteObject(handle);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT left, FLOAT baseline, const DWRITE_UNDERLINE* u,
                                            IUnknown* effect) override {
        bar(left, baseline + u->offset, u->width, u->thickness, color_of(effect));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT left, FLOAT baseline, const DWRITE_STRIKETHROUGH* s,
                                                IUnknown* effect) override {
        bar(left, baseline + s->offset, s->width, s->thickness, color_of(effect));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context, FLOAT left, FLOAT top, IDWriteInlineObject* object,
                                               BOOL sideways, BOOL rtl, IUnknown* effect) override {
        return object->Draw(context, this, left, top, sideways, rtl, effect);
    }

    void fill(int left, int top, int right, int bottom, COLORREF c) {
        const RECT r = {left, top, std::max(right, left + 1), std::max(bottom, top + 1)};
        SetBkColor(dc_, c);
        ExtTextOutW(dc_, 0, 0, ETO_OPAQUE, &r, nullptr, 0, nullptr);
    }

private:
    void outline(float left, float baseline, const DWRITE_GLYPH_RUN* run, COLORREF c) {
        PathSink sink(dc_, x0_ + left * sx_, y0_ + baseline * sy_, sx_, sy_);
        if (!BeginPath(dc_)) return;
        run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances, run->glyphOffsets,
                                          run->glyphCount, run->isSideways, (run->bidiLevel & 1) != 0, &sink);
        EndPath(dc_);
        const HGDIOBJ brush = CreateSolidBrush(c);
        const HGDIOBJ old = SelectObject(dc_, brush);
        FillPath(dc_);
        SelectObject(dc_, old);
        DeleteObject(brush);
    }
    void bar(float left, float top, float width, float height, COLORREF c) {
        fill(x(left), y(top), x(left + width), y(top + height), c);
    }
    COLORREF color_of(IUnknown* effect) const {
        ComPtr<ID2D1SolidColorBrush> brush;
        if (!effect || FAILED(effect->QueryInterface(IID_PPV_ARGS(brush.GetAddressOf())))) return color;
        const D2D1_COLOR_F c = brush->GetColor();
        return RGB(static_cast<int>(c.r * 255 + 0.5f), static_cast<int>(c.g * 255 + 0.5f),
                   static_cast<int>(c.b * 255 + 0.5f));
    }

    HDC dc_;
    IDWriteGdiInterop* gdi_;
    float x0_, y0_, sx_, sy_;
};

// A picture on white paper, scaled into the box.
void print_picture(HDC dc, IWICBitmapSource* source, const RECT& box) {
    UINT w = 0, h = 0;
    if (FAILED(source->GetSize(&w, &h)) || !w || !h || static_cast<unsigned long long>(w) * h > 64000000ull) return;
    std::vector<BYTE> pixels(static_cast<std::size_t>(w) * h * 4);
    if (FAILED(source->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data()))) return;
    for (std::size_t i = 0; i < pixels.size(); i += 4) {  // premultiplied alpha over white
        const int rest = 255 - pixels[i + 3];
        for (int c = 0; c < 3; ++c) pixels[i + c] = static_cast<BYTE>(std::min(255, pixels[i + c] + rest));
    }
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = static_cast<LONG>(w);
    info.bmiHeader.biHeight = -static_cast<LONG>(h);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, box.left, box.top, box.right - box.left, box.bottom - box.top, 0, 0, static_cast<int>(w),
                  static_cast<int>(h), pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
}

}  // namespace

void DocumentView::print_page(HDC dc, const RECT& area, float sx, float sy, double top, double bottom) {
    ComPtr<IDWriteGdiInterop> gdi;
    if (FAILED(dwrite_->GetGdiInterop(gdi.GetAddressOf()))) return;

    const int saved = SaveDC(dc);
    const LONG end = std::min<LONG>(area.bottom, area.top + static_cast<LONG>(std::lround((bottom - top) * sy)));
    IntersectClipRect(dc, area.left, area.top, area.right, end);
    // A wide page holds a narrower column of text, in the middle.
    const float centre = std::max(0.0f, ((area.right - area.left) / sx - content_w_) / 2);
    const float x0 = area.left + (centre - left_) * sx;
    const int n = static_cast<int>(units_.size());
    const int first = n ? unit_at(top) : 0;

    // Backgrounds of every unit first, as on screen.
    for (int pass = 0; pass < 2; ++pass) {
        for (int u = first; u < n && top_of(u) < bottom; ++u) {
            const Laid& l = ensure(u);
            GdiText out(dc, gdi.Get(), x0, area.top + static_cast<float>(top_of(u) - top) * sy, sx, sy);
            out.first_row = area.top;
            out.last_row = end;
            auto box = [&](const D2D1_RECT_F& r) -> RECT {
                return {out.x(r.left), out.y(r.top), out.x(r.right), out.y(r.bottom)};
            };
            if (pass == 0) {
                for (const Fill& f : l.fills) {
                    const RECT r = box(f.r);
                    out.fill(r.left, r.top, r.right, r.bottom, rgb(f.color));
                }
                continue;
            }
            for (const ImageBox& b : l.images) {
                const Image& img = images_[static_cast<std::size_t>(b.image)];
                if (img.source) print_picture(dc, img.source.Get(), box(b.r));
            }
            for (const TextItem& it : l.items) {
                if (!it.layout) continue;
                out.color = rgb(it.muted ? kMuted : kText);
                it.layout->Draw(nullptr, &out, it.x, it.y);
            }
            for (const Marker& mk : l.markers) {
                out.color = rgb(mk.muted ? kMuted : kText);
                mk.layout->Draw(nullptr, &out, mk.x, mk.y);
            }
            for (const Line& line : l.lines) {
                const HPEN pen = CreatePen(PS_SOLID, std::max(1, static_cast<int>(line.width * sx)), rgb(line.color));
                const HGDIOBJ old = SelectObject(dc, pen);
                MoveToEx(dc, out.x(line.a.x), out.y(line.a.y), nullptr);
                LineTo(dc, out.x(line.b.x), out.y(line.b.y));
                SelectObject(dc, old);
                DeleteObject(pen);
            }
            for (const Checkbox& c : l.checks) {
                const RECT r = box(c.r);
                const HPEN pen = CreatePen(PS_SOLID, std::max(1, static_cast<int>(1.5f * sx)),
                                           rgb(c.checked ? kCheckFill : kCheckBorder));
                const HGDIOBJ old_pen = SelectObject(dc, pen);
                const HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
                RoundRect(dc, r.left, r.top, r.right, r.bottom, static_cast<int>(6 * sx), static_cast<int>(6 * sy));
                if (c.checked) {  // a tick; no fill, to save ink
                    const float w = c.r.right - c.r.left, h = c.r.bottom - c.r.top;
                    MoveToEx(dc, out.x(c.r.left + 0.22f * w), out.y(c.r.top + 0.52f * h), nullptr);
                    LineTo(dc, out.x(c.r.left + 0.43f * w), out.y(c.r.top + 0.72f * h));
                    LineTo(dc, out.x(c.r.left + 0.78f * w), out.y(c.r.top + 0.30f * h));
                }
                SelectObject(dc, old_brush);
                SelectObject(dc, old_pen);
                DeleteObject(pen);
            }
        }
    }
    RestoreDC(dc, saved);
    trim_cache(first, first);
}

}  // namespace readmd_win
