// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
namespace lp {
void App::searchInfo(wstring s) {
    search.feedback = std::move(s);
    if (search.win)
        SetDlgItemTextW(search.win, 1010, search.feedback.c_str());
    else if (!search.feedback.empty())
        notify(search.feedback);
}
bool App::find(bool back, bool replaceOne, bool all) {
    auto d = current();
    if (!d || busy)
        return false;
    auto& f = search;
    if (f.query.empty()) {
        searchInfo(L"请输入查找内容。");
        return false;
    }
    if (d->readonly && (all || replaceOne)) {
        searchInfo(L"当前文件为只读。");
        return false;
    }
    string term = utf8(f.query), sub = utf8(f.replace);
    int flags = (f.match ? SCFIND_MATCHCASE : 0) | (f.whole ? SCFIND_WHOLEWORD : 0) |
                (f.regex ? SCFIND_REGEXP | SCFIND_CXX11REGEX : 0);
    sci(SCI_SETSTATUS, SC_STATUS_OK);
    sci(SCI_SETSEARCHFLAGS, flags);
    bool invalid = false;
    auto locate = [&](sptr_t start, sptr_t end) -> bool {
        auto cursor = start;
        for (;;) {
            sci(SCI_SETTARGETRANGE, cursor, end);
            if (str(SCI_SEARCHINTARGET, term.size(), term.c_str()) < 0) {
                invalid = sci(SCI_GETSTATUS) == SC_STATUS_WARN_REGEX;
                sci(SCI_SETSTATUS, SC_STATUS_OK);
                return false;
            }
            auto first = sci(SCI_GETTARGETSTART), last = sci(SCI_GETTARGETEND);
            if (!f.regex || !f.whole || sci(SCI_ISRANGEWORD, first, last))
                return true;
            auto next = start > end ? sci(SCI_POSITIONBEFORE, last) : sci(SCI_POSITIONAFTER, first);
            if (next == cursor || (start > end ? next < end : next > end))
                return false;
            cursor = next;
        }
    };
    auto fail = [&]() {
        searchInfo(invalid ? L"正则表达式无效，请检查括号和转义符。" : L"未找到匹配项。");
        return false;
    };
    auto substitute = [&]() {
        return str(f.regex ? SCI_REPLACETARGETRE : SCI_REPLACETARGET, sub.size(), sub.c_str());
    };
    if (all) {
        sptr_t count = 0, p = 0;
        sci(SCI_BEGINUNDOACTION);
        while (p <= length() && locate(p, length())) {
            auto a = sci(SCI_GETTARGETSTART), b = sci(SCI_GETTARGETEND);
            bool atEnd = b == length();
            auto n = substitute();
            if (n < 0)
                break;
            ++count;
            p = a + n;
            if (a == b) {
                if (atEnd || p >= length())
                    break;
                p = sci(SCI_POSITIONAFTER, p);
            }
        }
        sci(SCI_ENDUNDOACTION);
        f.lastEmpty = -1;
        if (!count)
            return fail();
        searchInfo(L"已替换 " + to_wstring(count) + L" 处。");
        return true;
    }
    auto a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
    bool changed = false;
    if (replaceOne && (a != b || a == f.lastEmpty) && locate(a, length()) && sci(SCI_GETTARGETSTART) == a &&
        sci(SCI_GETTARGETEND) == b) {
        auto n = substitute();
        if (n < 0)
            return fail();
        changed = true;
        bool empty = a == b;
        a = b = a + n;
        sci(SCI_SETSEL, a, b);
        f.lastEmpty = empty ? a : -1;
    }
    auto pos = back ? a : b;
    bool skip = a == b && f.lastEmpty == pos;
    auto from = skip ? sci(back ? SCI_POSITIONBEFORE : SCI_POSITIONAFTER, pos) : pos;
    bool ok = (!skip || from != pos) && locate(from, back ? 0 : length());
    bool wrapped = false;
    if (!ok && !invalid && f.wrap) {
        ok = locate(back ? length() : 0, pos);
        wrapped = ok;
    }
    if (!ok) {
        if (changed) {
            searchInfo(L"已替换 1 处，未找到下一项。");
            return true;
        }
        return fail();
    }
    a = sci(SCI_GETTARGETSTART);
    b = sci(SCI_GETTARGETEND);
    f.lastEmpty = a == b ? a : -1;
    sci(SCI_ENSUREVISIBLE, sci(SCI_LINEFROMPOSITION, a));
    sci(SCI_SETSEL, a, b);
    sci(SCI_SCROLLCARET);
    searchInfo(wrapped ? (back ? L"已从文末继续查找。" : L"已从文首继续查找。")
                       : (changed ? L"已替换 1 处。" : L""));
    return true;
}
static wstring value(HWND h, int id) {
    HWND box = GetDlgItem(h, id);
    wstring s(size_t(GetWindowTextLengthW(box)) + 1, 0);
    s.resize(GetWindowTextW(box, s.data(), int(s.size())));
    return s;
}
static void capture(HWND h) {
    auto& state = app.search;
    auto q = value(h, 1001);
    if (q != state.query)
        state.lastEmpty = -1;
    state.query = q;
    state.replace = value(h, 1002);
    state.match = IsDlgButtonChecked(h, 1003) == BST_CHECKED;
    state.whole = IsDlgButtonChecked(h, 1004) == BST_CHECKED;
    state.regex = IsDlgButtonChecked(h, 1005) == BST_CHECKED;
    state.wrap = IsDlgButtonChecked(h, 1006) == BST_CHECKED;
}
static void history(vector<wstring>& items, const wstring& v) {
    if (v.empty())
        return;
    std::erase(items, v);
    items.insert(items.begin(), v);
    if (items.size() > 14)
        items.pop_back();
}

static INT_PTR dialogColor(HWND h, UINT m, WPARAM w) {
    if (m == WM_INITDIALOG) {
        app.dialogTheme(h);
        return TRUE;
    }
    if ((m == WM_CTLCOLORDLG || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX) &&
        app.cfg.adapt) {
        auto dc = reinterpret_cast<HDC>(w);
        SetBkColor(dc, app.colors.bg);
        SetTextColor(dc, app.colors.text);
        return reinterpret_cast<INT_PTR>(app.brush);
    }
    return FALSE;
}
void App::dialogTheme(HWND h) {
    BOOL b = dark && cfg.adapt;
    DwmSetWindowAttribute(h, 20, &b, sizeof(b));
    SetWindowTheme(h, b ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    EnumChildWindows(
        h,
        [](HWND child, LPARAM dark) -> BOOL {
            SetWindowTheme(child, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
            return TRUE;
        },
        b);
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
INT_PTR CALLBACK findProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto& s = app.search;
    if (m == WM_INITDIALOG) {
        s.win = h;
        panelInit(h);
        arrangeSearch(h, true, true);
        SendDlgItemMessageW(h, 1001, EM_SETLIMITTEXT, 1048576, 0);
        SendDlgItemMessageW(h, 1002, EM_SETLIMITTEXT, 1048576, 0);

        SetDlgItemTextW(h, 1001, s.query.c_str());
        SetDlgItemTextW(h, 1002, s.replace.c_str());
        CheckDlgButton(h, 1003, s.match);
        CheckDlgButton(h, 1004, s.whole);
        CheckDlgButton(h, 1005, s.regex);
        CheckDlgButton(h, 1006, s.wrap);
        return TRUE;
    }
    INT_PTR answer{};
    if (panelEvent(h, m, w, l, answer))
        return answer;

    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        capture(h);
        DestroyWindow(h);
        SetFocus(app.edit);
        return TRUE;
    }
    if (m == WM_NCDESTROY) {
        s.win = nullptr;
        return FALSE;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(w);
        if (id == 1011) {
            arrangeSearch(h, !s.expanded);
            return TRUE;
        }
        if (id == 1012 || id == 1013) {
            auto& past = id == 1012 ? s.past : s.replacements;
            auto menu = CreatePopupMenu();
            if (past.empty())
                AppendMenuW(menu, MF_GRAYED, 0, L"暂无历史记录");
            int key = 1;
            for (auto item : past) {
                for (size_t p = 0; (p = item.find(L'&', p)) != wstring::npos; p += 2)
                    item.insert(p, 1, L'&');
                std::replace(item.begin(), item.end(), L'\t', L' ');
                AppendMenuW(menu, MF_STRING, key++, item.substr(0, 150).c_str());
            }
            RECT r{};
            auto box = GetDlgItem(h, id == 1012 ? 1001 : 1002);
            GetWindowRect(box, &r);
            int picked = app.track(menu, {r.left - app.px(10), r.bottom + app.px(8)}, h);
            if (picked > 0 && picked <= int(past.size()))
                SetWindowTextW(box, past[picked - 1].c_str());
            SetFocus(box);
            return TRUE;
        }
        if (id == IDOK || (id >= 1007 && id <= 1009)) {
            capture(h);
            history(s.past, s.query);
            if (id >= 1008)
                history(s.replacements, s.replace);
            app.find(id == 1007, id == 1008, id == 1009);
            return TRUE;
        }
        if (id == 1001 && HIWORD(w) == EN_CHANGE) {
            app.searchInfo(L"");
            return TRUE;
        }
    }
    return dialogColor(h, m, w);
}
void App::showFind(bool expanded) {
    auto a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
    if (search.win)
        capture(search.win);
    if (b > a && b - a <= 8192 && sci(SCI_LINEFROMPOSITION, a) == sci(SCI_LINEFROMPOSITION, b))
        search.query = wide(text(a, b));
    if (!search.win)
        CreateDialogParamW(instance, MAKEINTRESOURCEW(101), win, findProc, 0);
    if (!search.win)
        return;
    auto h = search.win;
    arrangeSearch(h, expanded);
    SetDlgItemTextW(h, 1001, search.query.c_str());
    searchInfo(L"");
    ShowWindow(h, SW_SHOW);
    SetForegroundWindow(h);
    SetFocus(GetDlgItem(h, 1001));
    SendDlgItemMessageW(h, 1001, EM_SETSEL, 0, -1);
}
static INT_PTR CALLBACK numberProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) {
        SetWindowLongPtrW(h, DWLP_USER, l);
        app.dialogTheme(h);
        if (l == 102) {
            auto label = L"行号（1 – " + to_wstring(app.sci(SCI_GETLINECOUNT)) + L"）";
            SetDlgItemTextW(h, 1100, label.c_str());
            SetDlgItemInt(h, 1101, UINT(app.sci(SCI_LINEFROMPOSITION, app.sci(SCI_GETCURRENTPOS)) + 1), FALSE);
        } else {
            SetDlgItemInt(h, 1101, app.cfg.limits.mb, FALSE);
            SetDlgItemInt(h, 1102, app.cfg.limits.line, FALSE);
        }
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) {
        EndDialog(h, 0);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDOK) {
        auto a = GetDlgItemInt(h, 1101, nullptr, FALSE);
        if (GetWindowLongPtrW(h, DWLP_USER) == 102) {
            if (!a || a > app.sci(SCI_GETLINECOUNT)) {
                app.ask(L"行号超出文档范围。", MB_OK | MB_ICONINFORMATION, h);
                return TRUE;
            }
            app.sci(SCI_ENSUREVISIBLE, a - 1);
            app.sci(SCI_GOTOLINE, a - 1);
            app.sci(SCI_SCROLLCARET);
        } else {
            auto b = GetDlgItemInt(h, 1102, nullptr, FALSE);
            if (!a || a > 1024 || b < 1000 || b > 10000000) {
                app.ask(L"文件大小范围为 1–1024 MB，单行长度范围为 1000–10000000 字节。", MB_OK, h);
                return TRUE;
            }
            app.cfg.limits.mb = int(a);
            app.cfg.limits.line = int(b);
            app.configChanged = true;
            app.notify(L"新阈值将在下次打开文件时生效。");
        }
        EndDialog(h, 1);
        return TRUE;
    }
    return dialogColor(h, m, w);
}
void App::gotoLine() {
    DialogBoxParamW(instance, MAKEINTRESOURCEW(102), win, numberProc, 102);
}
void App::preferences() {
    DialogBoxParamW(instance, MAKEINTRESOURCEW(103), win, numberProc, 103);
}
} // namespace lp
