// ReadMD-Setup.exe: installs, upgrades and removes ReadMD.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// One 32-bit program that carries both builds of ReadMD.exe and writes the one
// that fits this Windows. A copy of itself is left as Uninstall.exe.
//
// Switches: /S silent, /allusers, /desktop, /noassoc, /uninstall
// Exit codes: 0 done, 1 failed or cancelled, 2 ReadMD is still running.
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <string>

#include "../src/assoc.h"
#include "../src/version.h"

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kName[] = L"ReadMD";
constexpr wchar_t kTitle[] = L"ReadMD Setup";
constexpr wchar_t kVersion[] = L"" READMD_VERSION;
constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ReadMD";
constexpr int kDone = 0, kFailed = 1, kInUse = 2;
constexpr int kX64Resource = 101, kX86Resource = 102, kLicenseResource = 103;

// Set when the administrator prompt was answered No, so the window can say why.
bool admin_refused = false;

struct Options {
    bool quiet = false;
    bool all_users = false;
    bool desktop = false;
    bool associate = true;
    bool uninstall = false;
    std::wstring stage2_dir;  // set on the temporary copy that removes the files
    DWORD stage2_parent = 0;
};

Options parse_options() {
    Options o;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return o;
    for (int i = 1; i < argc; ++i) {
        const wchar_t* a = argv[i];
        if (!_wcsicmp(a, L"/S")) o.quiet = true;
        else if (!_wcsicmp(a, L"/allusers")) o.all_users = true;
        else if (!_wcsicmp(a, L"/desktop")) o.desktop = true;
        else if (!_wcsicmp(a, L"/noassoc")) o.associate = false;
        else if (!_wcsicmp(a, L"/uninstall")) o.uninstall = true;
        else if (!_wcsicmp(a, L"/stage2") && i + 2 < argc) {
            o.stage2_dir = argv[++i];
            o.stage2_parent = static_cast<DWORD>(_wtoi(argv[++i]));
        }
    }
    LocalFree(argv);
    return o;
}

void say(const Options& o, const wchar_t* text, UINT icon) {
    if (!o.quiet) MessageBoxW(nullptr, text, kTitle, MB_OK | icon);
}

std::wstring own_path() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, ARRAYSIZE(buf));
    return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : std::wstring();
}

std::wstring special_folder(int csidl) {
    wchar_t buf[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf))) return L"";
    return buf;
}

std::wstring environment(const wchar_t* name) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
    return (n > 0 && n < ARRAYSIZE(buf)) ? std::wstring(buf, n) : std::wstring();
}

std::wstring install_dir(bool all_users) {
    if (all_users) {
        // ProgramW6432 is the 64-bit folder; a 32-bit Windows does not set it.
        std::wstring base = environment(L"ProgramW6432");
        if (base.empty()) base = environment(L"ProgramFiles");
        return base.empty() ? L"" : base + L"\\" + kName;
    }
    std::wstring base = special_folder(CSIDL_LOCAL_APPDATA);
    if (base.empty()) return L"";
    CreateDirectoryW((base + L"\\Programs").c_str(), nullptr);
    return base + L"\\Programs\\" + kName;
}

std::wstring shortcut_path(bool all_users, bool desktop) {
    int folder = desktop ? (all_users ? CSIDL_COMMON_DESKTOPDIRECTORY : CSIDL_DESKTOPDIRECTORY)
                         : (all_users ? CSIDL_COMMON_PROGRAMS : CSIDL_PROGRAMS);
    std::wstring base = special_folder(folder);
    return base.empty() ? L"" : base + L"\\" + kName + L".lnk";
}

bool make_shortcut(const std::wstring& link, const std::wstring& target) {
    ComPtr<IShellLinkW> shell;
    if (link.empty() || FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(shell.GetAddressOf()))))
        return false;
    shell->SetPath(target.c_str());
    shell->SetDescription(L"A free, lightweight Markdown reader.");
    ComPtr<IPersistFile> file;
    return SUCCEEDED(shell.As(&file)) && SUCCEEDED(file->Save(link.c_str(), TRUE));
}

bool elevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION e = {};
    DWORD size = 0;
    bool yes = GetTokenInformation(token, TokenElevation, &e, sizeof(e), &size) && e.TokenIsElevated;
    CloseHandle(token);
    return yes;
}

// Runs this exe again as administrator and waits. Used for all-users installs.
int run_elevated(const std::wstring& args) {
    const std::wstring exe = own_path();
    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = exe.c_str();
    info.lpParameters = args.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info) || !info.hProcess) {
        admin_refused = GetLastError() == ERROR_CANCELLED;  // the user said no
        return kFailed;
    }
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = kFailed;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    return static_cast<int>(code);
}

// Writes the ReadMD.exe that fits this Windows.
int write_program(const std::wstring& target) {
    SYSTEM_INFO si = {};
    GetNativeSystemInfo(&si);
    int id = si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? kX64Resource : kX86Resource;
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL loaded = res ? LoadResource(nullptr, res) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data) return kFailed;
    const DWORD size = SizeofResource(nullptr, res);

    const std::wstring temp = target + L".new";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return kFailed;
    DWORD written = 0;
    const bool ok = WriteFile(f, data, size, &written, nullptr) && written == size;
    CloseHandle(f);
    if (!ok) {
        DeleteFileW(temp.c_str());
        return kFailed;
    }
    // Fails while the old ReadMD.exe is running.
    if (!MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(temp.c_str());
        return kInUse;
    }
    return kDone;
}

// The licences of ReadMD and of the code inside it, which must travel with it.
bool write_licenses(const std::wstring& target) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kLicenseResource), RT_RCDATA);
    HGLOBAL loaded = res ? LoadResource(nullptr, res) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data) return false;
    const DWORD size = SizeofResource(nullptr, res);
    HANDLE f = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(f, data, size, &written, nullptr) && written == size;
    CloseHandle(f);
    return ok;
}

// The Add or remove programs entry.
bool write_uninstall_entry(bool all_users, const std::wstring& dir) {
    HKEY h = nullptr;
    if (RegCreateKeyExW(all_users ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, 0,
                        KEY_SET_VALUE | (all_users ? KEY_WOW64_64KEY : 0), nullptr, &h, nullptr) != ERROR_SUCCESS)
        return false;
    bool ok = true;
    auto text = [&](const wchar_t* name, const std::wstring& value) {
        ok = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS && ok;
    };
    auto number = [&](const wchar_t* name, DWORD value) {
        ok = RegSetValueExW(h, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) ==
                 ERROR_SUCCESS && ok;
    };
    const std::wstring remove = L"\"" + dir + L"\\Uninstall.exe\" /uninstall";
    text(L"DisplayName", kName);
    text(L"DisplayVersion", kVersion);
    text(L"Publisher", L"Rays Studio");
    text(L"DisplayIcon", dir + L"\\ReadMD.exe,0");
    text(L"InstallLocation", dir);
    text(L"URLInfoAbout", L"https://readmd.org");
    text(L"UninstallString", remove);
    text(L"QuietUninstallString", remove + L" /S");
    number(L"NoModify", 1);
    number(L"NoRepair", 1);
    WIN32_FILE_ATTRIBUTE_DATA a = {}, b = {};
    GetFileAttributesExW((dir + L"\\ReadMD.exe").c_str(), GetFileExInfoStandard, &a);
    GetFileAttributesExW((dir + L"\\Uninstall.exe").c_str(), GetFileExInfoStandard, &b);
    number(L"EstimatedSize", (a.nFileSizeLow + b.nFileSizeLow) / 1024);  // KB
    RegCloseKey(h);
    return ok;
}

// Where an existing install says it lives, or empty.
std::wstring installed_dir(bool all_users) {
    HKEY h = nullptr;
    if (RegOpenKeyExW(all_users ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, kUninstallKey, 0,
                      KEY_QUERY_VALUE | (all_users ? KEY_WOW64_64KEY : 0), &h) != ERROR_SUCCESS)
        return L"";
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    const bool ok = RegQueryValueExW(h, L"InstallLocation", nullptr, &type, reinterpret_cast<BYTE*>(buf), &size) ==
                        ERROR_SUCCESS && type == REG_SZ;
    RegCloseKey(h);
    return ok ? std::wstring(buf) : std::wstring();
}

int install(const Options& o) {
    if (o.all_users && !elevated()) {
        std::wstring args = L"/S /allusers";
        if (o.desktop) args += L" /desktop";
        if (!o.associate) args += L" /noassoc";
        return run_elevated(args);
    }
    const std::wstring dir = install_dir(o.all_users);
    if (dir.empty()) return kFailed;
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return kFailed;

    const std::wstring program = dir + L"\\ReadMD.exe";
    const int written = write_program(program);
    if (written != kDone) return written;
    const std::wstring uninstaller = dir + L"\\Uninstall.exe";
    if (_wcsicmp(own_path().c_str(), uninstaller.c_str()) != 0 &&
        !CopyFileW(own_path().c_str(), uninstaller.c_str(), FALSE))
        return kFailed;

    bool ok = write_uninstall_entry(o.all_users, dir);
    ok = write_licenses(dir + L"\\LICENSES.txt") && ok;
    ok = make_shortcut(shortcut_path(o.all_users, false), program) && ok;
    if (o.desktop) ok = make_shortcut(shortcut_path(o.all_users, true), program) && ok;
    if (o.associate) ok = readmd_win::register_file_types(program, o.all_users) && ok;
    return ok ? kDone : kFailed;
}

// Second half of an uninstall, run from a copy in the temporary folder so that
// Uninstall.exe itself can be deleted.
int remove_files(const Options& o) {
    if (HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, o.stage2_parent)) {
        WaitForSingleObject(parent, 30000);
        CloseHandle(parent);
    }
    const std::wstring& dir = o.stage2_dir;
    // Only remove a folder that an install entry points to.
    if (_wcsicmp(installed_dir(o.all_users).c_str(), dir.c_str()) != 0) return kFailed;

    const std::wstring program = dir + L"\\ReadMD.exe";
    if (!DeleteFileW(program.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) {
        say(o, L"ReadMD is still open. Close it, then remove ReadMD again.", MB_ICONWARNING);
        return kInUse;
    }
    DeleteFileW((dir + L"\\Uninstall.exe").c_str());
    DeleteFileW((dir + L"\\LICENSES.txt").c_str());
    DeleteFileW(shortcut_path(o.all_users, false).c_str());
    DeleteFileW(shortcut_path(o.all_users, true).c_str());
    readmd_win::unregister_file_types(o.all_users);
    RegDeleteKeyExW(o.all_users ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, kUninstallKey,
                    o.all_users ? KEY_WOW64_64KEY : 0, 0);
    RemoveDirectoryW(dir.c_str());  // only if nothing else is in it
    say(o, L"ReadMD was removed.", MB_ICONINFORMATION);
    return kDone;
}

int uninstall(Options o) {
    std::wstring dir = own_path();
    dir = dir.substr(0, dir.find_last_of(L'\\'));
    if (!_wcsicmp(installed_dir(true).c_str(), dir.c_str())) o.all_users = true;
    else if (!_wcsicmp(installed_dir(false).c_str(), dir.c_str())) o.all_users = false;
    else {
        say(o, L"This copy does not belong to an installed ReadMD.", MB_ICONERROR);
        return kFailed;
    }
    if (!o.quiet && MessageBoxW(nullptr, L"Remove ReadMD from this PC?", kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES)
        return kFailed;

    wchar_t temp[MAX_PATH];
    if (!GetTempPathW(ARRAYSIZE(temp), temp)) return kFailed;
    // A new folder of its own, so no planted DLL sits next to the copy.
    const std::wstring own_temp = std::wstring(temp) + L"ReadMD-remove-" + std::to_wstring(GetCurrentProcessId()) +
                                  L"-" + std::to_wstring(GetTickCount());
    if (!CreateDirectoryW(own_temp.c_str(), nullptr)) return kFailed;
    const std::wstring copy = own_temp + L"\\ReadMD-Uninstall.exe";
    if (!CopyFileW(own_path().c_str(), copy.c_str(), TRUE)) return kFailed;

    std::wstring args = L"\"" + copy + L"\" /uninstall /stage2 \"" + dir + L"\" " +
                        std::to_wstring(GetCurrentProcessId());
    if (o.quiet) args += L" /S";
    if (o.all_users) args += L" /allusers";

    if (o.all_users && !elevated()) {
        const std::wstring params = args.substr(copy.size() + 3);
        SHELLEXECUTEINFOW info = {};
        info.cbSize = sizeof(info);
        info.lpVerb = L"runas";
        info.lpFile = copy.c_str();
        info.lpParameters = params.c_str();
        info.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&info) ? kDone : kFailed;
    }
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(copy.c_str(), &args[0], nullptr, nullptr, FALSE, 0, nullptr, temp, &si, &pi)) return kFailed;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return kDone;
}

// ---- The setup window ------------------------------------------------------

constexpr int kIdInstall = IDOK, kIdCancel = IDCANCEL;
constexpr int kIdAssoc = 100, kIdDesktop = 101, kIdAll = 102;

struct Window {
    Options options;
    int dpi = 96;
    int result = kFailed;
    int px(int v) const { return MulDiv(v, dpi, 96); }
};

HWND child(HWND parent, const Window& w, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y,
           int width, int height, int id, HFONT font) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, w.px(x), w.px(y), w.px(width), w.px(height),
                             parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                             nullptr);
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return h;
}

HFONT make_font(const Window& w, int points, int weight) {
    return CreateFontW(-MulDiv(points, w.dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void build_controls(HWND hwnd, const Window& w) {
    static HFONT normal = make_font(w, 9, FW_NORMAL);
    static HFONT big = make_font(w, 20, FW_SEMIBOLD);
    HWND icon = child(hwnd, w, L"STATIC", L"", SS_ICON | SS_REALSIZEIMAGE, 24, 24, 64, 64, 0, normal);
    HANDLE image = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, w.px(64), w.px(64), 0);
    SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(image), 0);
    child(hwnd, w, L"STATIC", kName, 0, 108, 22, 300, 40, 0, big);
    child(hwnd, w, L"STATIC", L"A free, lightweight Markdown reader.\nVersion " READMD_VERSION, 0, 108, 64, 310, 36, 0, normal);

    child(hwnd, w, L"BUTTON", L"Open .md files with ReadMD", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 118, 390, 22, kIdAssoc,
          normal);
    child(hwnd, w, L"BUTTON", L"Add a desktop shortcut", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 144, 390, 22, kIdDesktop,
          normal);
    child(hwnd, w, L"BUTTON", L"Install for everyone on this PC (asks for an administrator)",
          BS_AUTOCHECKBOX | WS_TABSTOP, 24, 170, 390, 22, kIdAll, normal);
    CheckDlgButton(hwnd, kIdAssoc, w.options.associate ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, kIdDesktop, w.options.desktop ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, kIdAll, w.options.all_users ? BST_CHECKED : BST_UNCHECKED);

    // What installing changes, said before it happens.
    child(hwnd, w, L"STATIC",
          L"Adds ReadMD to the Start menu. Remove it any time, like any other app.\n"
          L"Free software under GPL-3.0. Privacy: readmd.org/privacy",
          0, 24, 204, 400, 36, 0, normal);

    HWND go = child(hwnd, w, L"BUTTON", L"Install", BS_DEFPUSHBUTTON | WS_TABSTOP, 222, 252, 94, 30, kIdInstall,
                    normal);
    child(hwnd, w, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, 324, 252, 94, 30, kIdCancel, normal);
    SetFocus(go);
}

void on_install(HWND hwnd, Window& w) {
    w.options.associate = IsDlgButtonChecked(hwnd, kIdAssoc) == BST_CHECKED;
    w.options.desktop = IsDlgButtonChecked(hwnd, kIdDesktop) == BST_CHECKED;
    w.options.all_users = IsDlgButtonChecked(hwnd, kIdAll) == BST_CHECKED;
    EnableWindow(hwnd, FALSE);
    admin_refused = false;
    const int result = install(w.options);
    EnableWindow(hwnd, TRUE);
    SetForegroundWindow(hwnd);
    if (result == kInUse) {
        MessageBoxW(hwnd, L"ReadMD is open. Close it and press Install again.", kTitle, MB_OK | MB_ICONWARNING);
        return;
    }
    if (result != kDone && admin_refused) {
        MessageBoxW(hwnd,
                    L"Installing for everyone needs an administrator's approval, so nothing was installed.\n\n"
                    L"To install ReadMD just for you, untick \"Install for everyone on this PC\" and press "
                    L"Install again.",
                    kTitle, MB_OK | MB_ICONWARNING);
        return;
    }
    if (result != kDone) {
        MessageBoxW(hwnd, L"ReadMD could not be installed.", kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    w.result = kDone;
    std::wstring done = L"ReadMD is installed.";
    if (w.options.associate && !readmd_win::is_default_markdown_app())
        done += L"\n\nIf .md files do not open with it yet, open one and choose ReadMD, then \"Always\".";
    done += L"\n\nOpen ReadMD now?";
    if (MessageBoxW(hwnd, done.c_str(), kTitle, MB_YESNO | MB_ICONINFORMATION) == IDYES) {
        const std::wstring program = install_dir(w.options.all_users) + L"\\ReadMD.exe";
        ShellExecuteW(nullptr, L"open", program.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    DestroyWindow(hwnd);
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Window* w = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        break;
    case WM_CREATE:
        build_controls(hwnd, *w);
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        SetBkColor(reinterpret_cast<HDC>(wp), RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    case WM_COMMAND:
        if (LOWORD(wp) == kIdInstall) on_install(hwnd, *w);
        else if (LOWORD(wp) == kIdCancel) DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int show_window(HINSTANCE instance, const Options& options) {
    Window w;
    w.options = options;
    HDC screen = GetDC(nullptr);
    w.dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    wc.lpszClassName = L"ReadMDSetup";
    if (!RegisterClassExW(&wc)) return kFailed;

    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = {0, 0, w.px(442), w.px(302)};
    AdjustWindowRect(&r, style, FALSE);
    const int width = r.right - r.left, height = r.bottom - r.top;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, kTitle, style, (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
                                (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr, nullptr,
                                instance, &w);
    if (!hwnd) return kFailed;
    ShowWindow(hwnd, SW_SHOWNORMAL);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return w.result;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // Never load DLLs from the folder the installer was downloaded to.
    using SetDirectoriesFn = BOOL(WINAPI*)(DWORD);
    if (auto set_directories = reinterpret_cast<SetDirectoriesFn>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetDefaultDllDirectories"))))
        set_directories(0x00000800);  // LOAD_LIBRARY_SEARCH_SYSTEM32

    const Options o = parse_options();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return kFailed;
    int result;
    if (!o.stage2_dir.empty()) result = remove_files(o);
    else if (o.uninstall) result = uninstall(o);
    else if (o.quiet) result = install(o);
    else result = show_window(instance, o);
    CoUninitialize();
    return result;
}
