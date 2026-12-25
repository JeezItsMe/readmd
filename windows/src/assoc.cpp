// ReadMD for Windows: Markdown file types.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#include "assoc.h"

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <string>

namespace readmd_win {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kProgId[] = L"ReadMD.Markdown";
constexpr wchar_t kAppRegName[] = L"ReadMD";
const wchar_t* const kExtensions[] = {L".md", L".markdown", L".mdown", L".mkd", L".mkdn"};

// The registry hive, and the access flag that keeps a 32-bit installer in the
// same (64-bit) view as the app for all-users installs.
struct Hive {
    HKEY root;
    REGSAM view;
};

Hive hive(bool all_users) {
    return all_users ? Hive{HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY} : Hive{HKEY_CURRENT_USER, 0};
}

// Writes a string value, creating the key. name null = (Default).
bool set_value(Hive hv, const std::wstring& key, const wchar_t* name, const std::wstring& value) {
    HKEY h = nullptr;
    if (RegCreateKeyExW(hv.root, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE | hv.view, nullptr, &h, nullptr) !=
        ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}

void delete_value(Hive hv, const std::wstring& key, const wchar_t* name) {
    HKEY h = nullptr;
    if (RegOpenKeyExW(hv.root, key.c_str(), 0, KEY_SET_VALUE | hv.view, &h) != ERROR_SUCCESS) return;
    RegDeleteValueW(h, name);
    RegCloseKey(h);
}

// Deletes a key and everything under it.
void delete_tree(Hive hv, const std::wstring& parent, const wchar_t* child) {
    HKEY h = nullptr;
    if (RegOpenKeyExW(hv.root, parent.c_str(), 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | KEY_SET_VALUE | hv.view,
                      &h) != ERROR_SUCCESS)
        return;
    RegDeleteTreeW(h, child);
    RegCloseKey(h);
}

std::wstring exe_path() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    return (n > 0 && n < sizeof(buf) / sizeof(buf[0])) ? std::wstring(buf, n) : std::wstring();
}

// The id Windows knows the Microsoft Store package by, or empty for the
// plain .exe. Looked up at run time: Windows 7 doesn't have the function.
std::wstring app_user_model_id() {
    using Fn = LONG(WINAPI*)(UINT32*, PWSTR);
    auto get = reinterpret_cast<Fn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentApplicationUserModelId"));
    wchar_t id[256];
    UINT32 length = ARRAYSIZE(id);
    return (get && get(&length, id) == ERROR_SUCCESS) ? std::wstring(id) : std::wstring();
}

}  // namespace

bool is_packaged() { return !app_user_model_id().empty(); }

bool register_file_types(const std::wstring& exe_file, bool all_users) {
    const Hive hv = hive(all_users);
    const std::wstring exe = exe_file.empty() ? exe_path() : exe_file;
    if (exe.empty()) return false;
    const std::wstring quoted = L"\"" + exe + L"\"";
    const std::wstring open = quoted + L" \"%1\"";
    const std::wstring file_icon = quoted + L",-2";  // resource ID 2 in readmd.rc
    const std::wstring classes = L"Software\\Classes\\";
    const std::wstring progid = classes + kProgId;
    const std::wstring app = classes + L"Applications\\ReadMD.exe";
    const std::wstring caps = L"Software\\ReadMD\\Capabilities";

    bool ok = set_value(hv, progid, nullptr, L"Markdown Document") &&
              set_value(hv, progid + L"\\DefaultIcon", nullptr, file_icon) &&
              set_value(hv, progid + L"\\shell\\open\\command", nullptr, open) &&
              // Used when someone picks ReadMD.exe by hand in "Open with".
              set_value(hv, app, L"FriendlyAppName", L"ReadMD") &&
              set_value(hv, app + L"\\DefaultIcon", nullptr, file_icon) &&
              set_value(hv, app + L"\\shell\\open\\command", nullptr, open) &&
              set_value(hv, caps, L"ApplicationName", L"ReadMD") &&
              set_value(hv, caps, L"ApplicationDescription", L"A free, lightweight Markdown reader.") &&
              set_value(hv, caps, L"ApplicationIcon", quoted + L",0");
    for (const wchar_t* ext : kExtensions) {
        ok = ok && set_value(hv, app + L"\\SupportedTypes", ext, L"") &&
             set_value(hv, caps + L"\\FileAssociations", ext, kProgId) &&
             set_value(hv, classes + ext + L"\\OpenWithProgids", kProgId, L"");
    }
    ok = ok && set_value(hv, L"Software\\RegisteredApplications", kAppRegName, caps);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);  // refresh icons
    return ok;
}

void unregister_file_types(bool all_users) {
    const Hive hv = hive(all_users);
    const std::wstring classes = L"Software\\Classes\\";
    delete_tree(hv, L"Software\\Classes", kProgId);
    delete_tree(hv, L"Software\\Classes\\Applications", L"ReadMD.exe");
    delete_tree(hv, L"Software\\ReadMD", L"Capabilities");
    for (const wchar_t* ext : kExtensions) delete_value(hv, classes + ext + L"\\OpenWithProgids", kProgId);
    delete_value(hv, L"Software\\RegisteredApplications", kAppRegName);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool is_default_markdown_app() {
    ComPtr<IApplicationAssociationRegistration> reg;
    if (FAILED(CoCreateInstance(CLSID_ApplicationAssociationRegistration, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(reg.GetAddressOf()))))
        return false;
    LPWSTR current = nullptr;
    if (FAILED(reg->QueryCurrentDefault(L".md", AT_FILEEXTENSION, AL_EFFECTIVE, &current)) || !current) return false;
    bool ours = _wcsicmp(current, kProgId) == 0;
    const std::wstring packaged_id = app_user_model_id();
    if (!packaged_id.empty()) {
        // A package's file types get a generated name (AppX...), so compare the
        // app that name belongs to.
        wchar_t owner[256];
        DWORD size = sizeof(owner);
        const std::wstring key = std::wstring(current) + L"\\Application";
        ours = RegGetValueW(HKEY_CLASSES_ROOT, key.c_str(), L"AppUserModelID", RRF_RT_REG_SZ, nullptr, owner,
                            &size) == ERROR_SUCCESS &&
               _wcsicmp(owner, packaged_id.c_str()) == 0;
    }
    CoTaskMemFree(current);
    return ours;
}

bool default_apps_in_settings() {
    OSVERSIONINFOEXW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    v.dwMajorVersion = 10;
    DWORDLONG mask = VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL);
    return VerifyVersionInfoW(&v, VER_MAJORVERSION, mask) != FALSE;
}

bool default_apps_has_app_page() {
    // Windows 11 is version 10.0 too: its builds start at 22000.
    OSVERSIONINFOEXW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    v.dwBuildNumber = 22000;
    DWORDLONG mask = VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL);
    return VerifyVersionInfoW(&v, VER_BUILDNUMBER, mask) != FALSE;
}

bool show_default_apps(HWND owner) {
    if (default_apps_in_settings()) {
        // Windows 11 opens ReadMD's own page; Windows 10 the Default apps page.
        const std::wstring packaged_id = app_user_model_id();
        const std::wstring page = L"ms-settings:defaultapps?" +
                                  (packaged_id.empty() ? std::wstring(L"registeredAppUser=ReadMD")
                                                       : L"registeredAUMID=" + packaged_id);
        HINSTANCE r = ShellExecuteW(owner, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<INT_PTR>(r) > 32;
    }
    // Windows 7 and 8: the classic "Set associations for a program" dialog.
    ComPtr<IApplicationAssociationRegistrationUI> ui;
    return SUCCEEDED(CoCreateInstance(CLSID_ApplicationAssociationRegistrationUI, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(ui.GetAddressOf()))) &&
           SUCCEEDED(ui->LaunchAdvancedAssociationUI(kAppRegName));
}

}  // namespace readmd_win
