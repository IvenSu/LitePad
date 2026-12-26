// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <shlobj.h>
namespace lp {
namespace {
const wstring classes = L"Software\\Classes\\", caps = L"Software\\LitePad\\Capabilities",
              prog = L"LitePad.Text", appKey = classes + L"Applications\\LitePad.exe",
              context = classes + L"*\\shell\\LitePad";
const wstring extensions[] = {L".txt", L".log", L".md",  L".json", L".xml",
                              L".ini", L".cfg", L".yml", L".yaml", L".conf"};
wstring openCommand() {
    return quote(exePath()) + L" \"%1\"";
}
wstring iconLocation() {
    return quote(exePath()) + L",-" + to_wstring(IDI_LITEPAD);
}
LONG readValue(HKEY parent, const wstring& key, const wchar_t* name, wstring& out) {
    HKEY h = nullptr;
    auto e = RegOpenKeyExW(parent, key.c_str(), 0, KEY_QUERY_VALUE, &h);
    out.clear();
    if (e)
        return e;
    DWORD size = 0, type = 0;
    e = RegQueryValueExW(h, name, nullptr, &type, nullptr, &size);
    if (!e && (type != REG_SZ || size > 131072 || size % sizeof(wchar_t)))
        e = ERROR_INVALID_DATA;
    if (!e) {
        out.resize(size / sizeof(wchar_t) + 1);
        e = RegQueryValueExW(h, name, nullptr, nullptr, reinterpret_cast<BYTE*>(out.data()), &size);
        if (e)
            out.clear();
        else
            out.resize(wcslen(out.c_str()));
    }
    RegCloseKey(h);
    return e;
}
LONG setValue(HKEY parent, const wstring& key, const wchar_t* name, const wstring& v, DWORD type = REG_SZ) {
    HKEY h = nullptr;
    auto e = RegCreateKeyExW(parent, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr);
    if (!e) {
        e = RegSetValueExW(h, name, 0, type, reinterpret_cast<const BYTE*>(v.c_str()),
                           type == REG_NONE ? 0 : DWORD(2 * (v.size() + 1)));
        RegCloseKey(h);
    }
    return e;
}
bool ownCommand(const wstring& root) {
    wstring v;
    return !readValue(HKEY_CURRENT_USER, root + L"\\shell\\open\\command", nullptr, v) &&
           !lstrcmpiW(v.c_str(), openCommand().c_str());
}
LONG registerTypes(bool enable) {
    auto hk = HKEY_CURRENT_USER;
    wstring command = openCommand(), icon = iconLocation(), v;
    if (!enable) {
        if (!registered())
            return ERROR_NOT_FOUND;
        if (ownCommand(appKey))
            RegDeleteTreeW(hk, appKey.c_str());
        if (!readValue(hk, context + L"\\command", nullptr, v) && v == command)
            RegDeleteTreeW(hk, context.c_str());
        if (!readValue(hk, L"Software\\RegisteredApplications", L"LitePad", v) && v == caps) {
            RegDeleteKeyValueW(hk, L"Software\\RegisteredApplications", L"LitePad");
            RegDeleteTreeW(hk, caps.c_str());
        }
        for (auto& ext : extensions)
            RegDeleteKeyValueW(hk, (classes + ext + L"\\OpenWithProgids").c_str(), prog.c_str());
        return RegDeleteTreeW(hk, (classes + prog).c_str());
    }
    for (auto& key : {classes + prog + L"\\shell\\open\\command", appKey + L"\\shell\\open\\command",
                      context + L"\\command"}) {
        auto result = readValue(hk, key, nullptr, v);
        if (result != ERROR_FILE_NOT_FOUND && (result || lstrcmpiW(v.c_str(), command.c_str())))
            return ERROR_ALREADY_EXISTS;
    }
    auto result = readValue(hk, L"Software\\RegisteredApplications", L"LitePad", v);
    if (result != ERROR_FILE_NOT_FOUND && (result || v != caps))
        return ERROR_ALREADY_EXISTS;
    LONG e = 0;
    auto put = [&](const wstring& k, const wchar_t* n, const wstring& val, DWORD type = REG_SZ) {
        if (!e)
            e = setValue(hk, k, n, val, type);
    };
    put(classes + prog, nullptr, L"LitePad");
    put(classes + prog + L"\\DefaultIcon", nullptr, icon);
    put(classes + prog + L"\\shell\\open\\command", nullptr, command);
    put(appKey, L"FriendlyAppName", L"LitePad");
    put(appKey + L"\\DefaultIcon", nullptr, icon);
    put(appKey + L"\\shell\\open\\command", nullptr, command);
    put(context, nullptr, L"LitePad");
    put(context, L"MUIVerb", L"LitePad");
    put(context, L"Icon", icon);
    put(context + L"\\command", nullptr, command);
    put(caps, L"ApplicationName", L"LitePad");
    put(caps, L"ApplicationDescription", L"LitePad");
    put(caps, L"ApplicationIcon", icon);
    for (auto& ext : extensions) {
        put(caps + L"\\FileAssociations", ext.c_str(), prog);
        put(classes + ext + L"\\OpenWithProgids", prog.c_str(), L"", REG_NONE);
        put(appKey + L"\\SupportedTypes", ext.c_str(), L"");
    }
    put(L"Software\\RegisteredApplications", L"LitePad", caps);
    return e;
}
wstring tempRoot() {
    wchar_t temp[32768]{};
    auto n = GetTempPathW(32768, temp);
    return n && n < 32768 ? full(temp) : wstring();
}
} // namespace
bool registered() {
    return ownCommand(classes + prog);
}
LONG refreshShellIcons(bool force) {
    auto hk = HKEY_CURRENT_USER;
    const auto wanted = iconLocation();
    const bool ownsType = registered();
    const auto prefix = quote(exePath()) + L",";
    LONG error = ERROR_SUCCESS;
    bool changed = false;
    auto update = [&](const wstring& key, const wchar_t* name) {
        wstring value;
        auto state = readValue(hk, key, name, value);
        if (state == ERROR_FILE_NOT_FOUND || (!state && value != wanted && value.starts_with(prefix))) {
            state = setValue(hk, key, name, wanted);
            changed |= state == ERROR_SUCCESS;
        }
        if (!error && state)
            error = state;
    };
    if (ownsType) {
        update(classes + prog + L"\\DefaultIcon", nullptr);
        if (ownCommand(appKey))
            update(appKey + L"\\DefaultIcon", nullptr);
        wstring value;
        if (!readValue(hk, context + L"\\command", nullptr, value) && value == openCommand())
            update(context, L"Icon");
        if (!readValue(hk, L"Software\\RegisteredApplications", L"LitePad", value) && value == caps)
            update(caps, L"ApplicationIcon");
    }
    UINT delivery = force ? SHCNF_FLUSH : SHCNF_FLUSHNOWAIT;
    if (changed || (force && ownsType))
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | delivery, nullptr, nullptr);
    if (changed || force)
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | delivery, exePath().c_str(), nullptr);
    return error;
}
bool elevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    Handle holder(token);
    TOKEN_ELEVATION info{};
    DWORD n = sizeof(info);
    return GetTokenInformation(token, TokenElevation, &info, n, &n) && info.TokenIsElevated;
}
static bool runElevated(HWND owner, const wstring& args, DWORD& code) {
    ShellScope shell;
    auto exe = exePath();
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.hwnd = owner;
    info.lpVerb = L"runas";
    info.lpFile = exe.c_str();
    info.lpParameters = args.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
        code = GetLastError();
        return false;
    }
    Handle process(info.hProcess);
    if (owner)
        EnableWindow(owner, FALSE);
    while (MsgWaitForMultipleObjects(1, &process.h, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG m{};
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    return GetExitCodeProcess(process.h, &code) && !code;
}
bool App::integrate(int id) {
    ShellScope shell;
    if (id == DefaultApps) {
        ShellExecuteW(win, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    if (id != RegisterApp && id != UnregisterApp)
        return false;
    const bool enable = id == RegisterApp;
    const wchar_t* msg =
        enable ? L"将 LitePad 加入当前用户的“打开方式”和右键菜单？注册后可在 Windows "
                 L"默认应用中选择要关联的文件类型。"
               : L"取消 LitePad 的“打开方式”和右键菜单注册？如果它是默认应用，请先在系统设置中改选其他应用。";
    if (ask(msg, MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
        return false;
    LONG e = registerTypes(enable);
    if (e) {
        ask(e == ERROR_ALREADY_EXISTS ? L"存在指向其他程序的注册项，未覆盖该设置。"
                                      : L"未能更改 Windows 设置。\n" + errorText(e),
            MB_OK | MB_ICONWARNING);
        return false;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    configChanged = true;
    saveConfig();
    if (id == RegisterApp)
        integrate(DefaultApps);
    else
        notify(L"已取消“打开方式”和右键菜单注册。");
    return true;
}
int saveHelper(const wstring& source, const wstring& target) {
    auto path = full(source), dst = full(target), temp = tempRoot(), name = leaf(path);
    if (!elevated() || temp.empty() || lstrcmpiW(folder(path).c_str(), temp.c_str()) ||
        !name.starts_with(L"LTP") || !lower(name).ends_with(L".tmp") || dst.empty() || dst != target ||
        dst.starts_with(L"\\\\") || (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
        return ERROR_INVALID_PARAMETER;
    Handle h(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    BY_HANDLE_FILE_INFORMATION f{};
    if (!h || !GetFileInformationByHandle(h.h, &f) || f.nNumberOfLinks != 1 || f.nFileSizeHigh ||
        f.nFileSizeLow > maxFile ||
        (f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
        return ERROR_INVALID_DATA;
    if (MessageBoxW(nullptr, (L"确认以管理员身份写入以下文件？\n\n" + dst).c_str(), L"LitePad",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        return ERROR_CANCELLED;
    string data(f.nFileSizeLow, 0);
    DWORD n = 0;
    if (!ReadFile(h.h, data.data(), f.nFileSizeLow, &n, nullptr) || n != f.nFileSizeLow)
        return ERROR_READ_FAULT;
    return writeSafe(dst, data);
}
bool saveElevated(HWND owner, const wstring& path, string_view bytes) {
    wchar_t temp[MAX_PATH]{};
    auto dir = tempRoot();
    if (dir.empty() || !GetTempFileNameW(dir.c_str(), L"LTP", 0, temp))
        return false;
    DWORD code = ERROR_CANCELLED;
    bool ok = !writeSafe(temp, bytes) &&
              runElevated(owner, L"--elevated-save " + quote(temp) + L" " + quote(path), code);
    DeleteFileW(temp);
    return ok;
}
} // namespace lp
