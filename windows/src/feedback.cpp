// Crash reports, problem reports and feedback. The user writes a comment, sees
// the details that go with it (which cannot be changed), and chooses how it
// goes: sent anonymously to the report server, or by email. Nothing leaves the
// PC unless they press a button.
//
// A report holds versions, the DPI and theme, the exception code and the
// call stack as "module+offset". It never holds memory contents, so no
// document text, file names, folder paths or user name can get into it.
#include "feedback.h"

#include <shellapi.h>
#include <winhttp.h>

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <string>
#include <vector>

#include "version.h"

namespace readmd_win {
namespace {

constexpr wchar_t kAddress[] = L"hello@readmd.org";
constexpr wchar_t kVersion[] = L"" READMD_VERSION;
constexpr wchar_t kServer[] = L"report.readmd.org";  // server/report/worker.js
constexpr int kMaxTyped = 3000;  // characters; with the details it fits the server's limit
constexpr std::size_t kKeepReports = 5;
constexpr std::size_t kMaxMailUrl = 2000;  // longer mailto: links get cut off
constexpr DWORD kRuntimeFailure = 0xE0000001;

// Dialog 100 in readmd.rc.
constexpr int kDialog = 100, kIntro = 101, kText = 102, kCopy = 103, kDelete = 104, kEmail = 105;
constexpr int kComment = 106, kCommentLabel = 107;

// Everything the crash handler needs is prepared beforehand: a crashed
// process may not be able to allocate memory.
wchar_t g_folder[MAX_PATH];
char g_about[200];
char g_context[80];
char g_report[4096];

// --- What this copy of ReadMD runs on ----------------------------------------

void describe_system(char* out) {  // at least 200 bytes
    OSVERSIONINFOW os = {};
    os.dwOSVersionInfoSize = sizeof(os);
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto get = reinterpret_cast<RtlGetVersionFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
    if (get) get(&os);
    BOOL wow64 = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow64);
    wsprintfA(out, "ReadMD %s, %s\r\nWindows %lu.%lu.%lu%s\r\n", READMD_VERSION,
              sizeof(void*) == 8 ? "x64" : "x86", os.dwMajorVersion, os.dwMinorVersion, os.dwBuildNumber,
              wow64 ? " (64-bit)" : "");
}

// --- Writing a report while crashing -----------------------------------------

// Appends "ReadMD.exe+0x1234" for an address: the module's name without its
// folder, and the offset inside it.
void append_frame(char*& end, const char* limit, const void* address) {
    if (limit - end < 160) return;
    static wchar_t path[MAX_PATH];
    char name[64] = "?";
    HMODULE module = nullptr;
    ULONG_PTR offset = reinterpret_cast<ULONG_PTR>(address);
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module)) {
        DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
        DWORD start = n;
        while (start > 0 && path[start - 1] != L'\\') --start;
        DWORD i = 0;
        for (; start + i < n && i < sizeof(name) - 1; ++i)
            name[i] = path[start + i] < 128 ? static_cast<char>(path[start + i]) : '?';
        name[i] = '\0';
        offset -= reinterpret_cast<ULONG_PTR>(module);
    }
    end += wsprintfA(end, "  %s+0x%IX\r\n", name, offset);
}

void write_report(DWORD code, const void* address) {
    if (!g_folder[0]) return;
    char* end = g_report;
    const char* limit = g_report + sizeof(g_report);
    end += wsprintfA(end, "%s%sException 0x%08lX at\r\n", g_about, g_context, code);
    append_frame(end, limit, address);
    end += wsprintfA(end, "Call stack\r\n");
    void* frames[32];
    USHORT count = CaptureStackBackTrace(0, 32, frames, nullptr);
    for (USHORT i = 0; i < count; ++i) append_frame(end, limit, frames[i]);

    SYSTEMTIME t;
    GetSystemTime(&t);
    static wchar_t file[MAX_PATH + 64];
    // ".new" until the user has been asked about it.
    wsprintfW(file, L"%s\\crash-%04u%02u%02u-%02u%02u%02u-%lu.new.txt", g_folder, t.wYear, t.wMonth, t.wDay,
              t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId());
    HANDLE h = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, g_report, static_cast<DWORD>(end - g_report), &written, nullptr);
    CloseHandle(h);
}

LONG WINAPI on_crash(EXCEPTION_POINTERS* info) {
    static LONG once = 0;
    if (InterlockedExchange(&once, 1) == 0)
        write_report(info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;  // Windows then closes the app as usual
}

// abort() and the C runtime's own checks skip the filter above, so they are
// turned into exceptions.
void fail() { RaiseException(kRuntimeFailure, EXCEPTION_NONCONTINUABLE, 0, nullptr); }
void on_abort(int) { fail(); }
void on_invalid_parameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) { fail(); }

// --- Saved reports -----------------------------------------------------------

// File names in the report folder, oldest first (they start with the time).
std::vector<std::wstring> saved_reports() {
    std::vector<std::wstring> names;
    if (!g_folder[0]) return names;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((std::wstring(g_folder) + L"\\crash-*.txt").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return names;
    do names.push_back(data.cFileName);
    while (FindNextFileW(find, &data));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

std::wstring report_path(const std::wstring& name) { return std::wstring(g_folder) + L"\\" + name; }

std::wstring read_report(const std::wstring& name) {
    HANDLE h = CreateFileW(report_path(name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0,
                           nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::wstring();
    char bytes[sizeof(g_report)];
    DWORD n = 0;
    ReadFile(h, bytes, sizeof(bytes), &n, nullptr);
    CloseHandle(h);
    return std::wstring(bytes, bytes + n);  // reports are ASCII
}

// --- The email and the window that shows it ----------------------------------

struct Mail {
    const wchar_t* title;
    const wchar_t* intro;
    std::wstring subject;
    const wchar_t* question;  // the label over the comment box, and its heading in what is sent
    std::wstring details;     // versions, and the crash report if there is one
    const wchar_t* close;
    bool can_delete;
    const wchar_t* kind;  // "crash", "problem" or "feedback"
};

std::string utf8(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring percent_encode(const std::wstring& text) {
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring out;
    for (unsigned char c : utf8(text)) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out += static_cast<wchar_t>(c);
        } else {
            out += L'%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}

void copy_to_clipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(memory)) {
            CopyMemory(p, text.c_str(), bytes);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}

enum class Sent { yes, no, unknown };  // unknown: it left, but no answer came back

// Posts the text to the report server over HTTPS.
Sent send_to_server(const wchar_t* kind, const std::wstring& text) {
    HINTERNET session = WinHttpOpen((std::wstring(L"ReadMD/") + kVersion).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return Sent::no;
    WinHttpSetTimeouts(session, 5000, 5000, 10000, 30000);  // the server emails before it answers
    // Windows 7 and 8 leave TLS 1.2 off for WinHTTP. Where it cannot be turned on, the default stays.
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

    Sent sent = Sent::no;
    std::wstring path = std::wstring(L"/v1/report?kind=") + kind + L"&version=" + kVersion;
    std::string body = utf8(text);
    HINTERNET connection = WinHttpConnect(session, kServer, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                   : nullptr;
    if (request) {
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects));
        DWORD size = static_cast<DWORD>(body.size());
        DWORD status = 0, status_size = sizeof(status);
        if (WinHttpSendRequest(request, L"Content-Type: text/plain; charset=utf-8", static_cast<DWORD>(-1), &body[0], size,
                               size, 0)) {
            if (WinHttpReceiveResponse(request, nullptr) &&
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX))
                sent = status == 200 ? Sent::yes : Sent::no;
            else
                sent = Sent::unknown;
        }
        WinHttpCloseHandle(request);
    }
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return sent;
}

std::wstring comment_text(HWND dialog) {
    HWND edit = GetDlgItem(dialog, kComment);
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(edit, &text[0], static_cast<int>(text.size()))));
    return text;
}

// Sending can take many seconds, so it runs beside the window, which stays usable.
constexpr UINT kSendDone = WM_APP + 1;

struct Job {
    HWND dialog;
    const wchar_t* kind;
    std::wstring text;
};

DWORD WINAPI send_thread(void* param) {
    Job* job = static_cast<Job*>(param);
    const Sent result = send_to_server(job->kind, job->text);
    PostMessageW(job->dialog, kSendDone, static_cast<WPARAM>(result), 0);  // fails if the window was closed
    delete job;
    return 0;
}

// Greys out the ways of sending while one is under way, so nothing goes twice.
void set_sending(HWND dialog, bool sending) {
    if (sending) SendMessageW(dialog, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(GetDlgItem(dialog, IDCANCEL)), TRUE);
    SetDlgItemTextW(dialog, IDOK, sending ? L"Sending..." : L"&Send");
    for (int id : {IDOK, kEmail, kDelete}) EnableWindow(GetDlgItem(dialog, id), !sending);
}

// What goes out: the question, the user's comment, then the details.
std::wstring whole_text(HWND dialog, const Mail& mail) {
    return std::wstring(mail.question) + L"\r\n" + comment_text(dialog) + L"\r\n\r\n" + mail.details;
}

// Opens the user's email program with the address, subject and text filled in.
bool open_email(HWND owner, const Mail& mail, std::wstring body) {
    std::wstring url = std::wstring(L"mailto:") + kAddress + L"?subject=" + percent_encode(mail.subject) + L"&body=";
    std::wstring encoded = percent_encode(body);
    while (!body.empty() && url.size() + encoded.size() > kMaxMailUrl) {
        body.resize(body.size() * 9 / 10);
        encoded = percent_encode(body);
    }
    url += encoded;
    HINSTANCE r = ShellExecuteW(owner, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(r) > 32;
}

INT_PTR CALLBACK mail_dialog(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        const Mail& mail = *reinterpret_cast<const Mail*>(lp);
        SetWindowTextW(dialog, mail.title);
        SetDlgItemTextW(dialog, kIntro, mail.intro);
        SetDlgItemTextW(dialog, kCommentLabel, mail.question);
        SetDlgItemTextW(dialog, kText, mail.details.c_str());
        SetDlgItemTextW(dialog, IDCANCEL, mail.close);
        if (!mail.can_delete) ShowWindow(GetDlgItem(dialog, kDelete), SW_HIDE);
        SendDlgItemMessageW(dialog, kComment, EM_SETLIMITTEXT, kMaxTyped, 0);
        SetFocus(GetDlgItem(dialog, kComment));
        return FALSE;  // the focus is already set
    }
    if (msg != WM_COMMAND && msg != kSendDone) return FALSE;
    const Mail& mail = *reinterpret_cast<const Mail*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (msg == kSendDone) {
        set_sending(dialog, false);
        const Sent result = static_cast<Sent>(wp);
        if (result == Sent::yes) {
            MessageBoxW(dialog, L"Sent. Thank you.", mail.title, MB_OK | MB_ICONINFORMATION);
            EndDialog(dialog, IDOK);
        } else {
            MessageBoxW(dialog,
                        result == Sent::unknown
                            ? L"No answer came back, so it may or may not have arrived. Sending again could send it twice."
                            : L"It could not be sent. Check your internet connection, or use Open email or Copy.",
                        mail.title, MB_OK | MB_ICONWARNING);
        }
        return TRUE;
    }
    switch (LOWORD(wp)) {
    case IDOK: {
        // Feedback with nothing written would tell us nothing.
        if (lstrcmpW(mail.kind, L"feedback") == 0 && comment_text(dialog).find_first_not_of(L" \r\n\t") == std::wstring::npos) {
            MessageBoxW(dialog, L"Write your comment first.", mail.title, MB_OK | MB_ICONINFORMATION);
            return TRUE;
        }
        if (!IsWindowEnabled(GetDlgItem(dialog, IDOK))) return TRUE;  // already on its way
        set_sending(dialog, true);
        Job* job = new Job{dialog, mail.kind, whole_text(dialog, mail)};
        if (HANDLE thread = CreateThread(nullptr, 0, send_thread, job, 0, nullptr)) {
            CloseHandle(thread);
        } else {
            delete job;
            PostMessageW(dialog, kSendDone, static_cast<WPARAM>(Sent::no), 0);
        }
        return TRUE;
    }
    case kEmail:
        if (open_email(dialog, mail, whole_text(dialog, mail)))
            EndDialog(dialog, IDOK);
        else
            MessageBoxW(dialog,
                        (std::wstring(L"No email program answered. Use Copy, then send the text to ") + kAddress + L".")
                            .c_str(),
                        mail.title, MB_OK | MB_ICONINFORMATION);
        return TRUE;
    case kCopy:
        copy_to_clipboard(dialog, std::wstring(L"To: ") + kAddress + L"\r\nSubject: " + mail.subject + L"\r\n\r\n" +
                                      whole_text(dialog, mail));
        SetDlgItemTextW(dialog, kCopy, L"Copied");
        return TRUE;
    case kDelete:
        for (const std::wstring& name : saved_reports()) DeleteFileW(report_path(name).c_str());
        EndDialog(dialog, kDelete);
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

void show(HWND owner, const Mail& mail) {
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kDialog), owner, mail_dialog,
                    reinterpret_cast<LPARAM>(&mail));
}

std::wstring system_text() {
    char about[200];
    describe_system(about);
    return std::wstring(about, about + lstrlenA(about));
}

std::wstring subject(const wchar_t* what) { return std::wstring(L"ReadMD ") + kVersion + L" " + what; }

}  // namespace

void install_crash_handler() {
    describe_system(g_about);
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n && n < MAX_PATH - 40) {
        wsprintfW(g_folder, L"%s\\ReadMD", base);
        CreateDirectoryW(g_folder, nullptr);
        lstrcatW(g_folder, L"\\Crashes");
        CreateDirectoryW(g_folder, nullptr);
    }
    ULONG reserve = 64 * 1024;  // room to report a stack overflow
    SetThreadStackGuarantee(&reserve);
    SetUnhandledExceptionFilter(on_crash);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, on_abort);
    _set_purecall_handler(fail);
    _set_invalid_parameter_handler(on_invalid_parameter);
}

void set_crash_context(unsigned dpi, bool dark) {
    wsprintfA(g_context, "%u DPI, %s theme\r\n", dpi, dark ? "dark" : "light");
}

void offer_crash_report(HWND owner) {
    std::vector<std::wstring> names = saved_reports();
    while (names.size() > kKeepReports) {
        DeleteFileW(report_path(names.front()).c_str());
        names.erase(names.begin());
    }
    std::wstring newest;
    for (const std::wstring& name : names) {
        std::size_t mark = name.rfind(L".new.txt");
        if (mark == std::wstring::npos) continue;
        // Marked as asked before asking, so a second window stays quiet.
        std::wstring seen = name.substr(0, mark) + L".txt";
        if (MoveFileW(report_path(name).c_str(), report_path(seen).c_str())) newest = seen;
    }
    if (newest.empty()) return;
    show(owner, {L"ReadMD crash report",
                 L"ReadMD closed unexpectedly last time. Send passes this report to us, to help fix it. Send is "
                 L"anonymous: no name, email address or ID goes with it, and no document text or file names.",
                 subject(L"crash report"), L"What were you doing when it closed? (optional)", read_report(newest),
                 L"Don't send", false, L"crash"});
}

void send_feedback(HWND owner) {
    show(owner, {L"Send Feedback",
                 L"Send passes your comment to us, with the details below. Send is anonymous: no name, email "
                 L"address or ID goes with it. If you want a reply, use Open email instead.",
                 subject(L"feedback"), L"Your comment or suggestion:", system_text(), L"Close", false, L"feedback"});
}

void report_problem(HWND owner) {
    std::vector<std::wstring> names = saved_reports();
    show(owner, {L"Report a Problem",
                 L"Send passes your description to us, with the details below. Send is anonymous: no name, email "
                 L"address or ID goes with it. If you want a reply, use Open email instead.",
                 subject(L"problem report"), L"What went wrong?",
                 names.empty() ? system_text() : read_report(names.back()), L"Close", !names.empty(), L"problem"});
}

}  // namespace readmd_win
