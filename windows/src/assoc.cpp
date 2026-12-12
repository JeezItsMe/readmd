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

// Writes a string value under HKCU, creating the key. name null = (Default).
bool set_value(const std::wstring& key, const wchar_t* name, const std::wstring& value) {
    HKEY h = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) !=
        ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                            static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(h);
    return r == ERROR_SUCCESS;
}

void delete_value(const std::wstring& key, const wchar_t* name) {
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS) return;
    RegDeleteValueW(h, name);
    RegCloseKey(h);
}

std::wstring exe_path() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    return (n > 0 && n < sizeof(buf) / sizeof(buf[0])) ? std::wstring(buf, n) : std::wstring();
}

}  // namespace

bool register_file_types() {
    const std::wstring exe = exe_path();
    if (exe.empty()) return false;
    const std::wstring quoted = L"\"" + exe + L"\"";
    const std::wstring open = quoted + L" \"%1\"";
    const std::wstring file_icon = quoted + L",-2";  // resource ID 2 in readmd.rc
    const std::wstring classes = L"Software\\Classes\\";
    const std::wstring progid = classes + kProgId;
    const std::wstring app = classes + L"Applications\\ReadMD.exe";
    const std::wstring caps = L"Software\\ReadMD\\Capabilities";

    bool ok = set_value(progid, nullptr, L"Markdown Document") &&
              set_value(progid + L"\\DefaultIcon", nullptr, file_icon) &&
              set_value(progid + L"\\shell\\open\\command", nullptr, open) &&
              // Used when someone picks ReadMD.exe by hand in "Open with".
              set_value(app, L"FriendlyAppName", L"ReadMD") &&
              set_value(app + L"\\DefaultIcon", nullptr, file_icon) &&
              set_value(app + L"\\shell\\open\\command", nullptr, open) &&
              set_value(caps, L"ApplicationName", L"ReadMD") &&
              set_value(caps, L"ApplicationDescription", L"A free, lightweight Markdown reader.") &&
              set_value(caps, L"ApplicationIcon", quoted + L",0");
    for (const wchar_t* ext : kExtensions) {
        ok = ok && set_value(app + L"\\SupportedTypes", ext, L"") &&
             set_value(caps + L"\\FileAssociations", ext, kProgId) &&
             set_value(classes + ext + L"\\OpenWithProgids", kProgId, L"");
    }
    ok = ok && set_value(L"Software\\RegisteredApplications", kAppRegName, caps);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);  // refresh icons
    return ok;
}

void unregister_file_types() {
    const std::wstring classes = L"Software\\Classes\\";
    RegDeleteTreeW(HKEY_CURRENT_USER, (classes + kProgId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (classes + L"Applications\\ReadMD.exe").c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\ReadMD\\Capabilities");
    for (const wchar_t* ext : kExtensions) delete_value(classes + ext + L"\\OpenWithProgids", kProgId);
    delete_value(L"Software\\RegisteredApplications", kAppRegName);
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

bool show_default_apps(HWND owner) {
    if (default_apps_in_settings()) {
        // Windows 11 opens ReadMD's own page; Windows 10 the Default apps page.
        HINSTANCE r = ShellExecuteW(owner, L"open", L"ms-settings:defaultapps?registeredAppUser=ReadMD", nullptr,
                                    nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<INT_PTR>(r) > 32;
    }
    // Windows 7 and 8: the classic "Set associations for a program" dialog.
    ComPtr<IApplicationAssociationRegistrationUI> ui;
    return SUCCEEDED(CoCreateInstance(CLSID_ApplicationAssociationRegistrationUI, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(ui.GetAddressOf()))) &&
           SUCCEEDED(ui->LaunchAdvancedAssociationUI(kAppRegName));
}

}  // namespace readmd_win
