// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <cwchar>
namespace lp {
App app;
[[maybe_unused]] static bool forward(HWND h, const vector<Request>& paths) {
    wstring packet;
    for (auto& r : paths) {
        packet += wchar_t(L'1' + int(r.encoding));
        packet += r.path;
        packet.push_back(L'\n');
    }
    if (packet.size() > 512 * 1024)
        return false;
    COPYDATASTRUCT cs{copyTag, DWORD((packet.size() + 1) * sizeof(wchar_t)), packet.data()};
    DWORD_PTR accepted = 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    AllowSetForegroundWindow(pid);
    return SendMessageTimeoutW(h, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cs), SMTO_ABORTIFHUNG | SMTO_BLOCK,
                               4500, &accepted) &&
           accepted;
}
static bool receive(App& a, const COPYDATASTRUCT* data) {
    if (!data || data->dwData != copyTag || data->cbData < 2 || data->cbData > 1048580 || data->cbData % 2 ||
        !data->lpData || a.closing)
        return false;
    auto p = static_cast<const wchar_t*>(data->lpData);
    if (p[data->cbData / 2 - 1] != 0)
        return false;
    wstring_view packet(p, data->cbData / 2 - 1);
    vector<Request> paths;
    if (packet.empty())
        paths.push_back({});
    while (!packet.empty()) {
        size_t n = packet.find(L'\n');
        if (n == wstring_view::npos || n < 2 || n > 32768 || packet[0] < L'0' ||
            packet[0] > L'0' + int(EncodingCount))
            return false;
        auto file = packet.substr(1, n - 1);
        if (file.find(L'\0') != wstring_view::npos || file.find(L'\r') != wstring_view::npos)
            return false;
        paths.push_back({wstring(file), Encoding(packet[0] - L'1')});
        packet.remove_prefix(n + 1);
    }
    a.queue.insert(a.queue.end(), paths.begin(), paths.end());
    PostMessageW(a.win, msgOpen, 0, 0);
    return true;
}
bool App::start(int show, vector<Request> requests) {
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&cc);
    if (!Scintilla_RegisterClasses(instance))
        return false;
    Ini startupState;
    vector<wstring> legacyFiles;
    if (readState(startupState, separate ? nullptr : &legacyFiles)) {
        if (!legacyFiles.empty())
            updateState({});
        readConfig(&startupState);
    }
    dpi = GetDpiForSystem();
    WNDCLASSEXW cls{sizeof(cls)};
    cls.style = CS_DBLCLKS;
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    int iconSize = std::min(64, px(32));
    cls.hIcon = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(IDI_LITEPAD), IMAGE_ICON, iconSize, iconSize, LR_SHARED));
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.lpszClassName = windowClass.c_str();
    if (!RegisterClassExW(&cls))
        return false;
    RECT r = cfg.bounds;
    if (r.right - r.left < px(460) || r.bottom - r.top < px(290) ||
        !MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = std::min(px(1040), int(work.right - work.left) * 9 / 10),
            h = std::min(px(710), int(work.bottom - work.top) * 9 / 10);
        int x = work.left + (work.right - work.left - w) / 2, y = work.top + (work.bottom - work.top - h) / 2;
        r = {x, y, x + w, y + h};
    }
    win = CreateWindowExW(WS_EX_ACCEPTFILES, windowClass.c_str(), L"LitePad",
                          WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, r.right - r.left,
                          r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    if (!win)
        return false;
    dpi = GetDpiForWindow(win);
    edit = CreateWindowExW(WS_EX_ACCEPTFILES, L"Scintilla", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | WS_CLIPSIBLINGS, 0, 0,
                           1, 1, win, reinterpret_cast<HMENU>(10001), instance, nullptr);
    if (!edit) {
        DestroyWindow(win);
        return false;
    }

    direct = reinterpret_cast<SciFnDirect>(SendMessageW(edit, SCI_GETDIRECTFUNCTION, 0, 0));
    directEditor = SendMessageW(edit, SCI_GETDIRECTPOINTER, 0, 0);
    initEditor();
    fonts();
    theme();
    systemFrame();
    ready = true;
    if (show != SW_HIDE)
        ShowWindow(win, cfg.maximized ? SW_SHOWMAXIMIZED : show);
    restoreSession(startupState);
    for (auto& request : requests)
        open(request, false, false, &startupState);
    if (tabs.empty())
        blank();
    initializing = false;
    if (!requests.empty())
        mark();
    if (!queue.empty())
        PostMessageW(win, msgOpen, 0, 0);
    SetTimer(win, TPeriodic, 30000, nullptr);
    if (show != SW_HIDE) {
        SetFocus(edit);
        UpdateWindow(win);
        if (!separate)
            SetTimer(win, TShellIcons, 1250, nullptr);
    }
    return true;
}
LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE)
        app.win = h;
    if (app.win != h)
        return DefWindowProcW(h, msg, w, l);
    try {
        return app.handle(msg, w, l);
    } catch (const std::bad_alloc&) {
        app.notify(L"内存不足，请先保存文件。");
        return 0;
    }
}
LRESULT App::handle(UINT m, WPARAM w, LPARAM l) {
    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (m == WM_MEASUREITEM || m == WM_DRAWITEM || m == WM_MENUCHAR) {
        LRESULT result{};
        if (menuMessage(m, w, l, result))
            return result;
    }
    switch (m) {
    case WM_NCCALCSIZE:
        if (!cfg.native && w) {
            auto params = reinterpret_cast<NCCALCSIZE_PARAMS*>(l);
            if (IsZoomed(win)) {
                MONITORINFO mi{sizeof(mi)};
                if (GetMonitorInfoW(MonitorFromRect(&params->rgrc[0], MONITOR_DEFAULTTONEAREST), &mi))
                    params->rgrc[0] = mi.rcWork;
            }
            return 0;
        }
        break;
    case WM_NCHITTEST:
        if (!cfg.native && ready)
            return caption(p);
        break;
    case WM_GETMINMAXINFO: {
        auto info = reinterpret_cast<MINMAXINFO*>(l);
        info->ptMinTrackSize = {px(480), px(285)};
        return 0;
    }
    case WM_NCMOUSEMOVE:
        if (!cfg.native) {
            if (captionHot != int(w)) {
                captionHot = int(w);
                hover = 0;
                invalidate();
            }
            TRACKMOUSEEVENT tr{sizeof(tr), TME_NONCLIENT | TME_LEAVE, win, 0};
            TrackMouseEvent(&tr);
        }
        break;
    case WM_NCMOUSELEAVE:
        captionHot = 0;
        invalidate();
        break;
    case WM_NCLBUTTONDOWN:
        if (!cfg.native && (w == HTMINBUTTON || w == HTMAXBUTTON || w == HTCLOSE)) {
            pressed = -int(w);
            SetCapture(win);
            return 0;
        }
        break;
    case WM_NCLBUTTONDBLCLK:
        if (!cfg.native && w == HTCAPTION) {
            command(NewTab);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        drag = -1;
        pressed = 0;
        invalidate();
        break;
    case WM_MOUSEMOVE: {
        auto id = hit(p);
        if (hover != id || captionHot) {
            hover = id;
            toolHint(id);
            captionHot = 0;
            invalidate();
        }
        TRACKMOUSEEVENT tr{sizeof(tr), TME_LEAVE, win, 0};
        TrackMouseEvent(&tr);
        if (drag >= 0 && id >= TabBase && id < TabCloseBase && id - TabBase != drag &&
            abs(p.x - dragOrigin.x) > px(8)) {
            int next = id - TabBase;
            if (next < int(tabs.size()) && drag < int(tabs.size())) {
                std::swap(tabs[drag], tabs[next]);
                active = drag = next;
                dragOrigin = p;
                mark();
                invalidate();
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        toolHint(0);
        hover = 0;
        invalidate();
        return 0;
    case WM_LBUTTONDOWN: {
        toolHint(0);
        int id = hit(p);
        if (busy) {
            if (id == CancelLoad)
                command(id);
            return 0;
        }
        if (id >= TabBase && id < TabCloseBase) {
            command(id);
            drag = active;
            dragOrigin = p;
            SetCapture(win);
            return 0;
        }
        if (id >= MenuFile && id <= MenuSettings) {
            command(id);
            return 0;
        }
        if (id) {
            pressed = id;
            SetCapture(win);
            invalidate();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int was = pressed;
        drag = -1;
        pressed = 0;
        if (GetCapture() == win)
            ReleaseCapture();
        if (was < 0) {
            POINT pt = p;
            ClientToScreen(win, &pt);
            if (caption(pt) == -was)
                PostMessageW(win, WM_SYSCOMMAND,
                             -was == HTCLOSE       ? SC_CLOSE
                             : -was == HTMINBUTTON ? SC_MINIMIZE
                             : IsZoomed(win)       ? SC_RESTORE
                                                   : SC_MAXIMIZE,
                             0);
        } else if (was && was == hit(p) && toolEnabled(was))
            command(was);
        invalidate();
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        if (p.y < px(44) && !hit(p))
            command(NewTab);
        return 0;
    case WM_MBUTTONUP: {
        int id = hit(p);
        if (id >= TabBase)
            command(id >= TabCloseBase ? id : TabCloseBase + id - TabBase);
        return 0;
    }
    case WM_RBUTTONUP: {
        int id = hit(p);
        if (id >= TabBase && !busy) {
            attach(id - (id >= TabCloseBase ? TabCloseBase : TabBase));
            popup(DocMenu, p);
        } else if (p.y >= px(44) && p.y < top && !busy) {
            popup(ToolbarMenu, p);
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
        ScreenToClient(win, &p);
        if (p.y < px(44)) {
            command(GET_WHEEL_DELTA_WPARAM(w) > 0 ? PrevTab : NextTab);
            return 0;
        }
        break;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) {
            layout();
            invalidate();
            if (ready && !initializing)
                configChanged = true;
        }
        return 0;
    case WM_MOVE:
        if (ready && !initializing)
            configChanged = true;
        break;
    case WM_DPICHANGED: {
        dpi = HIWORD(w);
        auto r = reinterpret_cast<RECT*>(l);
        SetWindowPos(win, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (ready) {
            fonts();
            if (search.win)
                arrangeSearch(search.win, search.expanded);
            layout();
            style();
            invalidate();
        }
        return 0;
    }
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
        if (ready && cfg.theme == 0)
            PostMessageW(win, msgRefresh, 0, 0);
        break;
    case msgRefresh:
        if (ready)
            theme();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(win, &ps);
        paint(dc);
        EndPaint(win, &ps);
        return 0;
    }
    case WM_SETFOCUS:
        if (edit && !busy)
            SetFocus(edit);
        return 0;
    case WM_ACTIVATE:
        if (cfg.toolbar)
            invalidate();
        if (LOWORD(w) != WA_INACTIVE && ready && !initializing)
            SetTimer(win, TExternal, 200, nullptr);
        break;
    case WM_NOTIFY: {
        auto n = reinterpret_cast<SCNotification*>(l);
        if (n && n->nmhdr.hwndFrom == edit)
            onEditor(*n);
        return 0;
    }
    case WM_COPYDATA:
        return receive(*this, reinterpret_cast<COPYDATASTRUCT*>(l));
    case WM_DROPFILES: {
        auto drop = reinterpret_cast<HDROP>(w);
        UINT n = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < n; ++i) {
            wstring s(DragQueryFileW(drop, i, nullptr, 0) + 1, 0);
            s.resize(DragQueryFileW(drop, i, s.data(), UINT(s.size())));
            if (!s.empty())
                queue.push_back({s});
        }
        DragFinish(drop);
        PostMessageW(win, msgOpen, 0, 0);
        return 0;
    }
    case msgOpen: {
        if (busy || initializing || closing)
            return 0;
        if (!IsWindowEnabled(win)) {
            SetTimer(win, TExternal, 450, nullptr);
            return 0;
        }
        auto requests = std::move(queue);
        queue.clear();
        if (IsIconic(win))
            ShowWindow(win, SW_RESTORE);
        SetForegroundWindow(win);
        for (auto& request : requests) {
            if (request.path.empty())
                blank();
            else
                open(request);
        }
        return 0;
    }
    case WM_TIMER:
        if (busy || closing || initializing)
            return 0;
        if (w != TPeriodic)
            KillTimer(win, w);
        if (w == TLinks)
            scanLinks();
        if (w == TShellIcons)
            refreshShellIcons(false);
        if (w == TStats)
            stats();
        if (w == TNotice) {
            notice.clear();
            layout();
            invalidate();
        }
        if (w == TExternal) {
            if (!queue.empty())
                PostMessageW(win, msgOpen, 0, 0);
            external();
        }
        if ((w == TDraft || w == TPeriodic) && sessionChanged && !snapshot() && !sessionFailure) {
            sessionFailure = true;
            notify(L"草稿无法写入程序目录，请及时保存文档。");
        }
        if (w == TPeriodic && configChanged && !separate)
            saveConfig();
        return 0;
    case WM_QUERYENDSESSION:
        return quit(true);
    case WM_CLOSE:
        if (ready && IsWindowEnabled(win))
            quit();
        return 0;
    case WM_DESTROY:
        ready = false;
        switching = true;
        KillTimer(win, TPeriodic);
        for (auto& d : tabs)
            if (d->doc)
                sci(SCI_RELEASEDOCUMENT, 0, d->doc);
        tabs.clear();
        active = -1;
        for (auto f : {font, strong, small, icons, listDigits})
            if (f)
                DeleteObject(f);
        if (brush)
            DeleteObject(brush);
        if (icon)
            DestroyIcon(icon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(win, m, w, l);
}
#ifndef LITEPAD_TEST
static int launch(HINSTANCE instance, int show) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;
    if (argc == 4 && wstring_view(argv[1]) == L"--elevated-save")
        return saveHelper(argv[2], argv[3]);
    if (argc == 2 && wstring_view(argv[1]) == L"--refresh-icons") {
        LocalFree(argv);
        return int(refreshShellIcons(true));
    }
    if (argc == 2 && wstring_view(argv[1]).starts_with(L"--") && lower(argv[1]) != L"--new-window" &&
        !isFile(argv[1])) {
        LocalFree(argv);
        return ERROR_INVALID_PARAMETER;
    }
    app.instance = instance;
    app.admin = elevated();
    app.setupPaths();
    auto paths = parseArgs(argc, argv, app.separate);
    LocalFree(argv);
    app.windowClass = app.admin ? L"LitePad.Main.Elevated" : L"LitePad.Main.Normal";
    auto sid = std::hash<wstring>{}(lower(app.base));
    app.windowClass += L"." + to_wstring(sid);
    auto name = L"Local\\" + app.windowClass;
    Handle mutex(app.separate ? nullptr : CreateMutexW(nullptr, FALSE, name.c_str()));
    bool running = mutex && GetLastError() == ERROR_ALREADY_EXISTS;
    if (running) {
        HWND h = nullptr;
        for (int i = 0; i < 80 && !h; ++i) {
            h = FindWindowW(app.windowClass.c_str(), nullptr);
            if (!h)
                Sleep(20);
        }
        if (h && forward(h, paths))
            return 0;
        app.separate = true;
    }
    if (app.separate)
        app.windowClass += L"." + to_wstring(GetCurrentProcessId());
    // The editor accepts file drops directly. Shell actions initialize OLE on demand.
    if (!app.start(show, std::move(paths))) {
        MessageBoxW(nullptr, L"无法启动 LitePad 编辑控件。", L"LitePad", MB_ICONERROR);
        return 1;
    }
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (app.shortcut(msg))
            continue;
        if (app.search.win && IsDialogMessageW(app.search.win, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Scintilla_ReleaseResources();

    return int(msg.wParam);
}
#endif
} // namespace lp
#ifndef LITEPAD_TEST
int WINAPI wWinMain(HINSTANCE h, HINSTANCE, LPWSTR, int show) {
    return lp::launch(h, show);
}
#endif
