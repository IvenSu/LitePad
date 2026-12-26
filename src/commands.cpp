// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
namespace lp {
static wstring escapeMenu(wstring s) {
    for (size_t p = 0; (p = s.find(L'&', p)) != wstring::npos; p += 2)
        s.insert(p, 1, L'&');
    return s;
}
HMENU App::menu(int id) {
    HMENU h = CreatePopupMenu();
    auto d = current();
    auto item = [&](int key, const wstring& name, bool checked = false, bool enabled = true) {
        AppendMenuW(h, MF_STRING | (checked ? MF_CHECKED : 0) | (enabled ? 0 : MF_GRAYED), key, name.c_str());
    };
    auto child = [&](const wchar_t* name, HMENU popup) {
        AppendMenuW(h, MF_POPUP, reinterpret_cast<UINT_PTR>(popup), name);
    };
    auto line = [&] { AppendMenuW(h, MF_SEPARATOR, 0, nullptr); };
    auto toolItem = [&](HMENU target, const Tool& tool) {
        const UINT availability = toolEnabled(tool.id) ? 0 : MF_GRAYED;
        if (tool.id == NoteHeading)
            AppendMenuW(target, MF_POPUP | availability, reinterpret_cast<UINT_PTR>(menu(NoteHeading)),
                        tool.label);
        else
            AppendMenuW(target, MF_STRING | availability | (noteToolActive(tool.id) ? MF_CHECKED : 0), tool.id,
                        tool.label);
    };
    bool file = d && !d->path.empty(), writable = d && !d->readonly;
    switch (id) {
    case MenuFile: {
        item(NewTab, L"新建标签页(&N)\tCtrl+N");
        item(NewWindow, L"新建窗口\tCtrl+Shift+N");
        item(Open, L"打开(&O)…\tCtrl+O");
        if (!cfg.history.empty()) {
            auto recent = CreatePopupMenu();
            int i = RecentBase;
            for (auto& p : cfg.history) {
                wstring name = p.size() > 88 ? L"…" + p.substr(p.size() - 87) : p;
                AppendMenuW(recent, MF_STRING, i++, escapeMenu(name).c_str());
            }
            AppendMenuW(recent, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(recent, 0, ClearRecent, L"清空记录");
            child(L"最近打开", recent);
        }
        line();
        item(Save, L"保存(&S)\tCtrl+S", false, writable);
        item(SaveAs, L"另存为(&A)…\tCtrl+Shift+S", false, writable);
        item(SaveAll, L"全部保存", false, !tabs.empty());
        item(Reopen, L"从磁盘重新加载", false, file);
        line();
        item(Close, L"关闭标签页(&W)\tCtrl+W");
        item(Quit, L"退出(&X)\tAlt+F4");
        break;
    }
    case MenuEdit: {
        bool selected = sci(SCI_GETSELECTIONSTART) != sci(SCI_GETSELECTIONEND);
        item(Undo, L"撤销(&U)\tCtrl+Z", false, writable && sci(SCI_CANUNDO));
        item(Redo, L"重做(&R)\tCtrl+Y", false, writable && sci(SCI_CANREDO));
        line();
        item(Cut, L"剪切(&T)\tCtrl+X", false, selected && writable);
        item(Copy, L"复制(&C)\tCtrl+C", false, selected);
        item(Paste, L"粘贴(&P)\tCtrl+V", false, writable && sci(SCI_CANPASTE));
        item(DeleteText, L"删除\tDel", false, writable && selected);
        item(SelectAll, L"全选(&A)\tCtrl+A");
        line();
        item(Find, L"查找(&F)…\tCtrl+F");
        item(FindNext, L"查找下一个\tF3");
        item(FindPrev, L"查找上一个\tShift+F3");
        item(Replace, L"替换(&H)…\tCtrl+H");
        item(GoTo, L"转到行(&G)…\tCtrl+G");
        line();
        item(InsertTime, L"插入时间和日期\tF5", false, writable);
        auto format = CreatePopupMenu();
        for (const auto& tool : tools)
            if (tool.id >= NoteBold && tool.id <= NoteBullet)
                toolItem(format, tool);
        child(L"段落和文字样式", format);
        item(Font, L"字体和行距…");
        break;
    }
    case NoteHeading: {
        const int level = noteHeadingLevel();
        const bool enabled = canFormatNote();
        item(NoteHeading1, L"一级标题", level == 1, enabled);
        item(NoteHeading2, L"二级标题", level == 2, enabled);
        item(NoteHeading3, L"三级标题", level == 3, enabled);
        line();
        item(NoteBody, L"恢复正文", level == 0, enabled);
        break;
    }
    case ToolbarMore:
    case ToolbarMenu:
        if (id == ToolbarMenu) {
            item(ShowToolbar, L"显示工具栏", cfg.toolbar);
            line();
        }
        for (int i = 0; i < int(std::size(tools)); ++i) {
            if (id == ToolbarMenu)
                item(ToolbarBase + i, tools[i].label, cfg.tools & (1 << i));
            else if (cfg.tools & (1 << i))
                toolItem(h, tools[i]);
        }
        line();
        if (id == ToolbarMenu)
            item(ToolbarReset, L"恢复默认按钮");
        else
            child(L"自定义工具栏", menu(ToolbarMenu));
        break;
    case MenuView:
        child(L"工具栏", menu(ToolbarMenu));
        item(WordWrap, L"自动换行\tAlt+Z", cfg.wrap && d && !d->large, d && !d->large);
        item(LineNumbers, L"显示行号", cfg.numbers);
        item(Status, L"显示状态栏", cfg.status);
        item(LinkEnable, L"识别链接并允许 Ctrl + 单击", cfg.links);
        line();
        item(ZoomIn, L"放大\tCtrl++");
        item(ZoomOut, L"缩小\tCtrl+-");
        item(ZoomReset, L"重置缩放\tCtrl+0");
        line();
        child(L"换行符", menu(EolMenu));
        child(L"文件编码", menu(EncodingMenu));
        break;
    case MenuSettings: {
        HMENU themes = CreatePopupMenu();
        int i = 0;
        for (auto name : {L"跟随系统", L"浅色", L"深色"}) {
            AppendMenuW(themes, cfg.theme == i ? MF_CHECKED : 0, ThemeSystem + i, name);
            ++i;
        }
        AppendMenuW(themes, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(themes, cfg.adapt ? MF_CHECKED : 0, AdaptDark, L"适配深色控件");
        AppendMenuW(themes, cfg.directWrite ? MF_CHECKED : 0, EnhancedText, L"增强文字渲染（DirectWrite）");
        child(L"外观", themes);
        item(NativeFrame, L"使用系统标题栏", cfg.native);
        item(Font, L"字体和行距…");
        child(L"工具栏", menu(ToolbarMenu));
        auto indent = CreatePopupMenu();
        i = 0;
        for (int n : {2, 4, 8}) {
            AppendMenuW(indent, cfg.tab == n ? MF_CHECKED : 0, Tab2 + i++,
                        (L"制表宽度  " + to_wstring(n)).c_str());
        }
        AppendMenuW(indent, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(indent, cfg.spaces ? MF_CHECKED : 0, UseSpaces, L"Tab 转为空格");
        AppendMenuW(indent, cfg.indent ? MF_CHECKED : 0, Indent, L"回车自动缩进");
        child(L"缩进", indent);
        line();
        HMENU startup = CreatePopupMenu();
        auto mode = [&](int key, int val, const wchar_t* text) {
            AppendMenuW(startup,
                        (cfg.restore == val && !separate ? MF_CHECKED : 0) | (separate ? MF_GRAYED : 0), key,
                        text);
        };
        mode(Restore, 1, L"恢复上次会话和草稿");
        mode(RestoreDrafts, 2, L"仅恢复未保存的草稿");
        mode(RestoreBlank, 0, L"打开空白页");
        child(L"启动时", startup);
        item(ExitLast, L"关闭最后一个标签时退出", cfg.exitLast);
        item(RememberRecent, L"记录最近打开的文件", cfg.recent);
        item(AnsiFallback, L"编码回退使用系统 ANSI", cfg.limits.fallbackAnsi);
        item(Threshold, L"大文件保护…");
        line();
        auto sys = CreatePopupMenu();
        bool reg = registered();
        AppendMenuW(sys, 0, reg ? UnregisterApp : RegisterApp,
                    reg ? L"取消“打开方式”注册…" : L"注册到“打开方式”…");
        AppendMenuW(sys, 0, DefaultApps, L"选择 Windows 默认应用…");
        child(L"Windows 集成", sys);
        item(About, L"关于 LitePad");
        break;
    }
    case MenuLanguage:
    case LangMenu:
        for (int i = 0; i < LangCount; ++i) {
            if (i == Json || i == C || i == Html || i == Sql)
                line();
            item(LangBase + i, languages[i].name, d && int(d->lang) == i);
        }
        break;
    case EolMenu:
        for (int i = 0; i < 3; ++i)
            item(EolBase + i, endNames[i], d && !d->fmt.mixed && d->fmt.eol == i, writable);
        break;
    case EncodingMenu: {
        auto load = CreatePopupMenu(), convert = CreatePopupMenu();
        for (int i = 0; i < EncodingCount; ++i) {
            if (i != UTF8BOM)
                AppendMenuW(load, file ? 0 : MF_GRAYED, ReloadBase + i, encNames[i]);
            AppendMenuW(convert, (writable ? 0 : MF_GRAYED) | (d && i == int(d->fmt.enc) ? MF_CHECKED : 0),
                        EncBase + i, encNames[i]);
        }
        child(L"以指定编码重新加载", load);
        child(L"转换编码并保存", convert);
        break;
    }
    case DocMenu:
        item(Save, L"保存\tCtrl+S", false, writable);
        item(SaveAs, L"另存为…", false, writable);
        item(CopyPath, L"复制完整路径", false, file);
        item(OpenFolder, L"打开所在文件夹", false, file);
        line();
        item(Close, L"关闭\tCtrl+W");
        item(CloseOthers, L"关闭其他标签页", false, tabs.size() > 1);
        item(CloseRight, L"关闭右侧标签页", false, active + 1 < int(tabs.size()));
        break;
    case TabList:
        for (int i = 0; i < int(tabs.size()); ++i)
            item(TabBase + i, escapeMenu(tabs[i]->title()), i == active);
        break;
    }
    return h;
}
void App::popup(int id, POINT pt, bool screen) {
    if (busy || !current())
        return;
    if (!screen)
        ClientToScreen(win, &pt);
    auto h = menu(id);
    pressed = id;
    invalidate();
    toolHint(0);
    int key = track(h, pt, win);

    pressed = 0;
    hover = 0;
    invalidate();
    if (key)
        command(key);
}
void App::command(int id) {
    if (busy) {
        if (id == CancelLoad && progress)
            progress->cancel = true;
        return;
    }
    if (id >= TabCloseBase) {
        closeTab(id - TabCloseBase);
        return;
    }
    if (id >= TabBase) {
        attach(id - TabBase);
        SetTimer(win, TExternal, 100, nullptr);
        return;
    }
    if (id >= RecentBase && id < RecentBase + int(cfg.history.size())) {
        open({cfg.history[id - RecentBase]});
        return;
    }
    auto d = current();
    if (!d)
        return;
    if (id >= LangBase && id < LangBase + int(LangCount)) {
        setLanguage(Lang(id - LangBase));
        return;
    }
    if (id >= EncBase && id < EncBase + int(EncodingCount)) {
        save(false, Encoding(id - EncBase));
        return;
    }
    if (id >= ReloadBase && id < ReloadBase + int(EncodingCount)) {
        open({d->path, Encoding(id - ReloadBase)}, true);
        return;
    }
    if (id >= EolBase && id < EolBase + 3 && !d->readonly) {
        d->fmt.eol = id - EolBase;
        sci(SCI_SETEOLMODE, d->fmt.eol);
        sci(SCI_BEGINUNDOACTION);
        sci(SCI_CONVERTEOLS, d->fmt.eol);
        sci(SCI_ENDUNDOACTION);
        d->fmt.mixed = false;
        mark();
        invalidate();
        return;
    }
    if ((id >= MenuFile && id <= MenuSettings) || id == EncodingMenu || id == LangMenu || id == EolMenu ||
        id == TabList || id == ToolbarMore || id == NoteHeading) {
        for (auto cell : hits)
            if (cell.cmd == id) {
                popup(id, {cell.rect.left, cell.rect.bottom});
                break;
            }
        return;
    }
    if (id >= ToolbarBase && id < ToolbarBase + int(std::size(tools))) {
        cfg.tools ^= 1 << (id - ToolbarBase);
        if (cfg.tools)
            cfg.toolbar = true;
        else
            cfg.toolbar = false;
    } else
        switch (id) {
        case ShowToolbar:
            cfg.toolbar = !cfg.toolbar;
            if (cfg.toolbar && !cfg.tools)
                cfg.tools = allTools;
            break;
        case ToolbarReset:
            cfg.toolbar = true;
            cfg.tools = allTools;
            break;
        case EnhancedText:
            cfg.directWrite = !cfg.directWrite;
            rendering();
            break;
        case NewTab:
            blank();
            return;
        case NewWindow: {
            ShellScope shell;
            ShellExecuteW(win, L"open", exePath().c_str(), L"--new-window", nullptr, SW_SHOWNORMAL);
            return;
        }
        case Open:
            openDialog();
            return;
        case Save:
            save();
            return;
        case SaveAs:
            save(true);
            return;
        case SaveAll: {
            int saved = active;
            for (int i = 0; i < int(tabs.size()); ++i)
                if (tabs[i]->changed()) {
                    attach(i);
                    if (!save())
                        return;
                }
            attach(saved);
            return;
        }
        case Reopen:
            if (!d->path.empty())
                open({d->path}, true);
            return;
        case Close:
            closeTab(active);
            return;
        case Quit:
            PostMessageW(win, WM_CLOSE, 0, 0);
            return;
        case NextTab:
        case PrevTab:
            command(TabBase + (active + (id == NextTab ? 1 : int(tabs.size()) - 1)) % int(tabs.size()));
            return;
        case CloseOthers:
        case CloseRight: {
            int stop = id == CloseOthers ? 0 : active + 1;
            for (int i = int(tabs.size()) - 1; i >= stop; --i)
                if (tabs[i].get() != d && !closeTab(i))
                    break;
            return;
        }
        case Undo:
            sci(SCI_UNDO);
            return;
        case Redo:
            sci(SCI_REDO);
            return;
        case Cut:
            sci(SCI_CUT);
            return;
        case Copy:
            sci(SCI_COPY);
            return;
        case Paste:
            sci(SCI_PASTE);
            return;
        case DeleteText:
            sci(SCI_CLEAR);
            return;
        case SelectAll:
            sci(SCI_SELECTALL);
            return;
        case InsertTime: {
            if (d->readonly)
                return;
            SYSTEMTIME now{};
            GetLocalTime(&now);
            wchar_t v[80]{};
            swprintf_s(v, L"%02d:%02d %04d/%02d/%02d", now.wHour, now.wMinute, now.wYear, now.wMonth, now.wDay);
            str(SCI_REPLACESEL, 0, utf8(v).c_str());
            return;
        }
        case Find:
        case Replace:
            showFind(id == Replace);
            return;
        case FindNext:
        case FindPrev:
            if (search.query.empty())
                showFind(false);
            else
                find(id == FindPrev);
            return;
        case GoTo:
            gotoLine();
            return;
        case WordWrap:
            if (d->large) {
                notify(L"大文件保护期间暂停自动换行。");
                return;
            }
            cfg.wrap = !cfg.wrap;
            break;
        case LineNumbers:
            cfg.numbers = !cfg.numbers;
            break;
        case Status:
            cfg.status = !cfg.status;
            layout();
            break;
        case ZoomIn:
        case ZoomOut:
        case ZoomReset:
            cfg.zoom = id == ZoomReset
                           ? 0
                           : std::clamp(cfg.zoom + (id == ZoomIn ? 1 : -1), std::max(-10, 5 - cfg.point), 20);
            break;
        case UseSpaces:
            cfg.spaces = !cfg.spaces;
            break;
        case Indent:
            cfg.indent = !cfg.indent;
            break;
        case LinkEnable:
            cfg.links = !cfg.links;
            if (!cfg.links) {
                int old = active;
                for (int i = 0; i < int(tabs.size()); ++i) {
                    attach(i);
                    sci(SCI_SETINDICATORCURRENT, urlIndicator);
                    sci(SCI_INDICATORCLEARRANGE, 0, length());
                }
                attach(old);
            } else
                scanLinks();
            break;
        case Tab2:
        case Tab4:
        case Tab8:
            cfg.tab = 2 << (id - Tab2);
            break;
        case NoteBold:
        case NoteItalic:
        case NoteHeading1:
        case NoteHeading2:
        case NoteHeading3:
        case NoteBody:
        case NoteOrdered:
        case NoteBullet:
            formatNote(id);
            return;
        case Font:
            if (!chooseFont())
                return;
            break;

        case ThemeLight:
        case ThemeDark:
        case ThemeSystem:
            cfg.theme = id - ThemeSystem;
            theme();
            break;
        case AdaptDark:
            cfg.adapt = !cfg.adapt;
            theme();
            break;
        case NativeFrame:
            cfg.native = !cfg.native;
            systemFrame();
            theme();
            break;
        case Restore:
        case RestoreDrafts:
        case RestoreBlank:
            if (separate)
                return;
            if (id == RestoreBlank && cfg.restore &&
                ask(L"关闭后不再自动保留会话。会清除本窗口的草稿副本，退出前逐个提示保存。继续吗？",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                return;
            if (id == RestoreBlank && !clearSession()) {
                notify(L"无法更新 LitePad.ini，请检查程序目录的写入权限。");
                return;
            }
            cfg.restore = id == Restore ? 1 : id == RestoreDrafts ? 2 : 0;

            if (!cfg.restore) {
                for (auto& t : tabs)
                    removeDraft(*t);
            } else
                mark();
            break;
        case ExitLast:
            cfg.exitLast = !cfg.exitLast;
            break;
        case AnsiFallback:
            cfg.limits.fallbackAnsi = !cfg.limits.fallbackAnsi;
            break;
        case RememberRecent:
            cfg.recent = !cfg.recent;
            if (!cfg.recent)
                cfg.history.clear();
            break;
        case ClearRecent:
            cfg.history.clear();
            break;
        case Threshold:
            preferences();
            break;
        case RegisterApp:
        case UnregisterApp:
        case DefaultApps:
            integrate(id);
            return;
        case CopyPath: {
            if (!OpenClipboard(win))
                return;
            size_t bytes = (d->path.size() + 1) * sizeof(wchar_t);
            auto buf = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (buf) {
                if (auto ptr = GlobalLock(buf)) {
                    memcpy(ptr, d->path.c_str(), bytes);
                    GlobalUnlock(buf);
                    EmptyClipboard();
                    if (SetClipboardData(CF_UNICODETEXT, buf))
                        buf = nullptr;
                }
                if (buf)
                    GlobalFree(buf);
            }
            CloseClipboard();
            return;
        }
        case OpenFolder: {
            ShellScope shell;
            ShellExecuteW(win, L"open", L"explorer.exe", (L"/select," + quote(d->path)).c_str(), nullptr,
                          SW_SHOWNORMAL);
            return;
        }
        case About:
            showAbout();
            return;
        default:
            return;
        }
    configChanged = true;
    style();
    invalidate();
    if (!separate && !saveConfig())
        notify(L"程序目录不可写，本次设置仅在当前窗口生效。");
}
bool App::shortcut(MSG& msg) {
    const bool keyDown = msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN;
    const bool keyUp = msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP;
    if (edit && cfg.links && (keyDown || keyUp) &&
        (msg.wParam == VK_CONTROL || msg.wParam == VK_LCONTROL || msg.wParam == VK_RCONTROL))
        SendMessageW(edit, msgLinkCursor, 0, 0);
    if (!keyDown)
        return false;
    bool ctrl = down(VK_CONTROL), shift = down(VK_SHIFT), alt = down(VK_MENU);
    int key = int(msg.wParam), id = 0;
    if (msg.hwnd == edit && msg.message == WM_KEYDOWN && key == VK_RETURN && !ctrl && !shift && !alt &&
        continueNoteLine())
        return true;
    if (search.win && (msg.hwnd == search.win || IsChild(search.win, msg.hwnd))) {
        if (ctrl && key == 'A' && (GetDlgCtrlID(msg.hwnd) == 1001 || GetDlgCtrlID(msg.hwnd) == 1002)) {
            SendMessageW(msg.hwnd, EM_SETSEL, 0, -1);
            return true;
        }
        if (alt && !ctrl) {
            int field = 0;
            switch (key) {
            case 'N':
                field = 1001;
                break;
            case 'P':
                field = 1002;
                break;
            case 'C':
                field = 1003;
                break;
            case 'W':
                field = 1004;
                break;
            case 'R':
                field = 1005;
                break;
            case 'L':
                field = 1006;
                break;
            case 'U':
                field = 1007;
                break;
            case 'D':
                field = IDOK;
                break;
            case 'E':
                field = 1008;
                break;
            case 'A':
                field = 1009;
                break;
            }
            if (field) {
                if (field == 1002 && !search.expanded)
                    arrangeSearch(search.win, true);
                HWND target = GetDlgItem(search.win, field);
                if (!IsWindowVisible(target))
                    return false;
                if (field == 1001 || field == 1002)
                    SetFocus(target);
                else
                    SendMessageW(target, BM_CLICK, 0, 0);
                return true;
            }
        }
        if (key == VK_RETURN && shift) {
            SendMessageW(search.win, WM_COMMAND, 1007, 0);
            return true;
        }
        if (key == VK_F3) {
            SendMessageW(search.win, WM_COMMAND, shift ? 1007 : IDOK, 0);
            return true;
        }
        if (!ctrl || (key != 'F' && key != 'H' && key != 'G'))
            return false;
    }
    if (ctrl && !alt) {
        if (key >= '1' && key <= '9')
            id = TabBase + key - '1';
        else
            switch (key) {
            case 'N':
                id = shift ? NewWindow : NewTab;
                break;
            case 'T':
                id = NewTab;
                break;
            case 'O':
                id = Open;
                break;
            case 'S':
                id = shift ? SaveAs : Save;
                break;
            case 'W':
                id = Close;
                break;
            case VK_TAB:
                id = shift ? PrevTab : NextTab;
                break;
            case 'F':
                id = Find;
                break;
            case 'H':
                id = Replace;
                break;
            case 'G':
                id = GoTo;
                break;
            case VK_ADD:
            case VK_OEM_PLUS:
                id = ZoomIn;
                break;
            case VK_SUBTRACT:
            case VK_OEM_MINUS:
                id = ZoomOut;
                break;
            case '0':
            case VK_NUMPAD0:
                id = ZoomReset;
                break;
            case 'Z':
                id = shift ? Redo : Undo;
                break;
            case 'Y':
                id = Redo;
                break;
            case 'A':
                id = SelectAll;
                break;
            case 'C':
                id = Copy;
                break;
            case 'V':
                id = Paste;
                break;
            case 'X':
                id = Cut;
                break;
            }
    } else if (alt && !ctrl) {
        switch (key) {
        case 'Z':
            id = WordWrap;
            break;
        case 'F':
            id = MenuFile;
            break;
        case 'E':
            id = MenuEdit;
            break;
        case 'V':
            id = MenuView;
            break;
        case 'L':
            id = MenuLanguage;
            break;
        case 'S':
            id = MenuSettings;
            break;
        }
    } else if (!alt && !ctrl) {
        if (key == VK_F3)
            id = shift ? FindPrev : FindNext;
        if (key == VK_F5)
            id = InsertTime;
        if (key == VK_ESCAPE && search.win) {
            SendMessageW(search.win, WM_CLOSE, 0, 0);
            return true;
        }
    }
    if (!id)
        return false;
    command(id);
    return true;
}
} // namespace lp
