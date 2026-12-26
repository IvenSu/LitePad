// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <cwctype>

namespace lp {
namespace {
int u(int v) {
    return app.px(v);
}
RECT box(int x, int y, int w, int h) {
    return {u(x), u(y), u(x + w), u(y + h)};
}
COLORREF panelColor() {
    return app.dark ? color(0x303030) : color(0xf7f8fa);
}
COLORREF edge() {
    return app.dark ? color(0x565656) : color(0xd7dbe0);
}
COLORREF primaryInk() {
    return app.dark ? color(0x102332) : color(0xffffff);
}
struct Panel {
    HFONT heading = nullptr, sample = nullptr;
    HBRUSH bg = nullptr;
    COLORREF tint = CLR_INVALID;
    vector<wstring> families;
    wstring face;
    bool updating = false;
    ~Panel() {
        if (heading)
            DeleteObject(heading);
        if (sample)
            DeleteObject(sample);
        if (bg)
            DeleteObject(bg);
    }
};
Panel* state(HWND h) {
    return reinterpret_cast<Panel*>(GetWindowLongPtrW(h, DWLP_USER));
}
void move(HWND h, int id, int x, int y, int w, int ht) {
    RECT r = box(x, y, w, ht);
    SetWindowPos(GetDlgItem(h, id), nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}
void position(HWND h, int width, int height, bool initial, bool alignRight) {
    RECT host{}, r{};
    GetWindowRect(app.win, &host);
    GetWindowRect(h, &r);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(initial ? app.win : h, MONITOR_DEFAULTTONEAREST), &mi);
    const auto& area = mi.rcWork;
    int w = u(width), ht = u(height);
    int x = initial ? (alignRight ? host.right - u(24) - w : (host.left + host.right - w) / 2) : r.left;
    int y = initial ? (alignRight ? host.top + app.top + u(12) : (host.top + host.bottom - ht) / 2) : r.top;
    x = std::max<int>(area.left, std::min<int>(area.right - w, x));
    y = std::max<int>(area.top, std::min<int>(area.bottom - ht, y));
    SetWindowPos(h, nullptr, x, y, w, ht, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}
void drawButton(HWND h, HDC dc, bool hot) {
    RECT r{};
    GetClientRect(h, &r);
    auto p = GetParent(h);
    bool search = p == app.search.win;
    int id = GetDlgCtrlID(h);
    bool check = (id >= 1003 && id <= 1006) || id == 1206 || id == 1207;
    bool close = id == 1209 || (search && id == IDCANCEL);
    bool dropdown = id == 1012 || id == 1013;
    bool step = id == 1204 || id == 1205 || id == 1211 || id == 1212;
    bool link = id == 1011 || id == 1208 || id == IDC_ABOUT_PROJECT || id == IDC_ABOUT_ISSUES;
    bool primary = id == IDOK;
    auto& c = app.colors;
    auto ink = c.text, base = panelColor();
    bool pushed = SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED;
    if (dropdown || step)
        base = c.bg;
    surface(dc, r, base);
    wchar_t caption[80]{};
    GetWindowTextW(h, caption, 80);
    if (check) {
        bool on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
        int y = (r.bottom - u(17)) / 2;
        RECT b{u(2), y, u(19), y + u(17)};
        surface(dc, b, on ? c.accent : hot ? c.hover : c.bg, u(4), on ? c.accent : hot ? c.text : c.sub);
        if (on)
            labelText(dc, b, L"\uE73E", app.icons, primaryInk(), DT_CENTER);
        RECT t = r;
        t.left = u(27);
        labelText(dc, t, caption, app.font, ink);
    } else if (close || step || dropdown) {
        if (hot || pushed)
            surface(dc, r, c.hover, u(5));
        labelText(dc, r,
                  close                        ? L"\uE711"
                  : dropdown                   ? L"\uE70D"
                  : (id == 1204 || id == 1211) ? L"\uE738"
                                               : L"\uE710",
                  app.icons, dropdown ? c.sub : ink, DT_CENTER);
    } else if (link) {
        if (hot || pushed)
            surface(dc, r, c.hover, u(5));
        if (id == 1011) {
            labelText(dc, {0, 0, u(28), r.bottom}, app.search.expanded ? L"\uE70E" : L"\uE70D", app.icons,
                      c.accent, DT_CENTER);
            RECT t = r;
            t.left = u(28);
            labelText(dc, t, caption, app.font, c.accent);
        } else
            labelText(dc, r, caption, app.font, c.accent, DT_CENTER);
    } else {
        COLORREF fill = primary    ? (pushed ? (app.dark ? color(0x51aed8) : color(0x004f96))
                                      : hot  ? (app.dark ? color(0x94d8ff) : color(0x1975c5))
                                             : c.accent)
                        : pushed   ? c.line
                        : hot      ? c.hover
                        : app.dark ? color(0x414141)
                                   : c.bg;
        surface(dc, r, fill, u(6), primary ? fill : edge());
        if (pushed)
            OffsetRect(&r, 0, 1);
        labelText(dc, r, caption, primary ? app.strong : app.font, primary ? primaryInk() : ink, DT_CENTER);
    }
    if (GetFocus() == h && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        InflateRect(&r, -2, -2);
        DrawFocusRect(dc, &r);
    }
}
LRESULT CALLBACK buttonProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR hot) {
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        auto dc = m == WM_PAINT ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
        drawButton(h, dc, hot != 0);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND)
        return TRUE;
    if (m == WM_MOUSEMOVE && !hot) {
        TRACKMOUSEEVENT tr{sizeof(tr), TME_LEAVE, h, 0};
        TrackMouseEvent(&tr);
        SetWindowSubclass(h, buttonProc, id, 1);
        InvalidateRect(h, nullptr, FALSE);
    } else if (m == WM_MOUSELEAVE) {
        SetWindowSubclass(h, buttonProc, id, 0);
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_NCDESTROY)
        RemoveWindowSubclass(h, buttonProc, id);
    auto ret = DefSubclassProc(h, m, w, l);
    if (m == BM_SETCHECK || m == BM_SETSTATE || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE ||
        m == WM_SETTEXT || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_KEYUP || m == WM_KEYDOWN ||
        m == WM_CAPTURECHANGED)
        InvalidateRect(h, nullptr, FALSE);
    return ret;
}
LRESULT CALLBACK fieldProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    int key = GetDlgCtrlID(h);
    if (m == WM_NCDESTROY)
        RemoveWindowSubclass(h, fieldProc, id);
    if (m == WM_KEYDOWN && w == 'A' && down(VK_CONTROL)) {
        SendMessageW(h, EM_SETSEL, 0, -1);
        return 0;
    }
    if (m == WM_GETDLGCODE && (w == VK_UP || w == VK_DOWN) &&
        (key == 1001 || key == 1002 || key == 1201 || key == 1203 || key == 1210))
        return DLGC_WANTMESSAGE | DefSubclassProc(h, m, w, l);
    if (m == WM_KEYDOWN && (w == VK_DOWN || w == VK_UP) && key != IDC_LICENSE_TEXT) {
        if (key == 1201) {
            auto list = GetDlgItem(GetParent(h), 1202);
            int at = int(SendMessageW(list, LB_GETCURSEL, 0, 0)),
                count = int(SendMessageW(list, LB_GETCOUNT, 0, 0));
            if (count) {
                SendMessageW(list, LB_SETCURSEL, std::clamp(at + (w == VK_DOWN ? 1 : -1), 0, count - 1), 0);
                SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(1202, LBN_SELCHANGE),
                             reinterpret_cast<LPARAM>(list));
            }
        } else if (key == 1203)
            SendMessageW(GetParent(h), WM_COMMAND, w == VK_UP ? 1205 : 1204, 0);
        else if (key == 1210)
            SendMessageW(GetParent(h), WM_COMMAND, w == VK_UP ? 1212 : 1211, 0);
        else
            SendMessageW(GetParent(h), WM_COMMAND, key == 1001 ? 1012 : 1013, 0);
        return 0;
    }
    auto ret = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS)
        InvalidateRect(GetParent(h), nullptr, FALSE);
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && GetWindowTextLengthW(h) == 0 && key != 1203 && key != 1210) {
        auto dc = m == WM_PAINT ? GetDC(h) : reinterpret_cast<HDC>(w);
        RECT r{};
        GetClientRect(h, &r);
        r.left += u(2);
        labelText(dc, r,
                  key == 1001   ? L"查找内容"
                  : key == 1002 ? L"替换为"
                                : L"搜索字体",
                  app.font, app.colors.sub);
        if (m == WM_PAINT)
            ReleaseDC(h, dc);
    }
    return ret;
}
void field(HWND h, HDC dc, int id, RECT r) {
    auto& c = app.colors;
    bool focus = GetFocus() == GetDlgItem(h, id);
    surface(dc, r, c.bg, u(6), edge());
    if (focus)
        surface(dc, {r.left + u(3), r.bottom - u(2), r.right - u(3), r.bottom}, c.accent, u(1));
}
void drawPanel(HWND h, HDC dc) {
    auto panel = state(h);
    if (!panel)
        return;
    auto& c = app.colors;
    RECT r{};
    GetClientRect(h, &r);
    auto bg = panelColor();
    surface(dc, r, bg);
    surface(dc, r, bg, u(8), edge());
    if (GetDlgItem(h, IDC_LICENSE_TEXT)) {
        field(h, dc, IDC_LICENSE_TEXT, box(20, 56, 568, 330));
        return;
    }
    if (GetDlgItem(h, IDC_ABOUT_NAME)) {
        if (app.icon)
            DrawIconEx(dc, u(25), u(20), app.icon, u(34), u(34), 0, nullptr, DI_NORMAL);
        surface(dc, box(24, 74, 454, 1), c.line);
        surface(dc, box(24, 344, 454, 1), c.line);
        return;
    }
    bool search = h == app.search.win;
    labelText(dc, box(19, 10, 21, 34), search ? L"\uE721" : L"\uE8D2", app.icons, c.accent, DT_CENTER);
    labelText(dc, box(48, 9, 340, 35), search ? (app.search.expanded ? L"查找和替换" : L"查找") : L"字体和行距",
              panel->heading, c.text);
    if (search) {
        field(h, dc, 1001, box(20, 54, 292, 36));
        if (app.search.expanded)
            field(h, dc, 1002, box(20, 100, 292, 36));
        const int offset = app.search.expanded ? 46 : 0;
        surface(dc, box(20, 142 + offset, 496, 1), c.line);
    } else {
        labelText(dc, box(20, 49, 250, 25), L"字体系列", app.font, c.text);
        labelText(dc, box(300, 49, 150, 25), L"字号（磅）", app.font, c.text);
        field(h, dc, 1201, box(20, 78, 262, 36));
        field(h, dc, 1203, box(300, 78, 158, 36));
        surface(dc, box(20, 122, 262, 162), c.bg, u(6), edge());
        labelText(dc, box(300, 126, 154, 24), L"附加行距（像素）", app.font, c.text);
        field(h, dc, 1210, box(300, 154, 158, 36));
        labelText(dc, box(300, 199, 150, 23), L"字形", app.font, c.text);
        if (!SendDlgItemMessageW(h, 1202, LB_GETCOUNT, 0, 0))
            labelText(dc, box(20, 152, 262, 90), L"没有匹配的字体", app.font, c.sub, DT_CENTER);
        labelText(dc, box(20, 294, 65, 26), L"预览", app.font, c.text);
        int size = GetDlgItemInt(h, 1203, nullptr, FALSE);
        const auto description =
            panel->face.empty() ? wstring() : panel->face + L"  ·  " + to_wstring(size) + L" pt";
        labelText(dc, box(92, 294, 366, 26), description, app.small, c.sub, DT_RIGHT);
        surface(dc, box(20, 326, 438, 78), c.bg, u(6), edge());
        if (panel->sample) {
            auto old = SelectObject(dc, panel->sample);
            TEXTMETRICW metrics{};
            GetTextMetricsW(dc, &metrics);
            SelectObject(dc, old);
            const int gap = u(GetDlgItemInt(h, 1210, nullptr, FALSE));
            const int carried = 2 * metrics.tmHeight + gap;
            const auto area = box(32, 327, 414, 76);
            if (carried <= area.bottom - area.top) {
                RECT row = area;
                row.top += (area.bottom - area.top - carried) / 2;
                row.bottom = row.top + metrics.tmHeight;
                labelText(dc, row, L"轻记所想  Aa Bb  0123", panel->sample, c.text, DT_CENTER);
                OffsetRect(&row, 0, metrics.tmHeight + gap);
                labelText(dc, row, L"下一行  Text preview", panel->sample, c.text, DT_CENTER);
            } else
                labelText(dc, area, L"轻记所想  Aa Bb  0123", panel->sample, c.text, DT_CENTER);
        } else
            labelText(dc, box(32, 327, 414, 76),
                      panel->face.empty() ? L"请选择字体" : L"字号 6–72 磅，行距 0–24 像素", app.font, c.sub,
                      DT_CENTER);
    }
}
int CALLBACK collectFont(const LOGFONTW* f, const TEXTMETRICW*, DWORD, LPARAM data) {
    if (f->lfFaceName[0] && f->lfFaceName[0] != L'@')
        reinterpret_cast<Panel*>(data)->families.emplace_back(f->lfFaceName);
    return 1;
}
void preview(HWND h) {
    auto p = state(h);
    if (p->sample) {
        DeleteObject(p->sample);
        p->sample = nullptr;
    }
    auto size = GetDlgItemInt(h, 1203, nullptr, FALSE);
    BOOL gapValid = FALSE;
    auto gap = GetDlgItemInt(h, 1210, &gapValid, FALSE);
    if (size >= 6 && size <= 72 && gapValid && gap <= maxLineSpacing && !p->face.empty()) {
        p->sample =
            CreateFontW(-MulDiv(size, app.dpi, 72), 0, 0, 0, IsDlgButtonChecked(h, 1206) ? FW_BOLD : FW_NORMAL,
                        IsDlgButtonChecked(h, 1207), FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, p->face.c_str());
    }
    EnableWindow(GetDlgItem(h, IDOK), p->sample != nullptr);
    InvalidateRect(h, nullptr, FALSE);
}
void filter(HWND h) {
    auto p = state(h);
    wchar_t term[LF_FACESIZE]{};
    GetDlgItemTextW(h, 1201, term, LF_FACESIZE);
    wstring needle = lower(term);
    auto list = GetDlgItem(h, 1202);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    int best = 0;
    for (auto& face : p->families) {
        auto name = lower(face);
        if (!needle.empty() && name.find(needle) == wstring::npos)
            continue;
        auto i = SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face.c_str()));
        if ((needle.empty() && face == p->face) || name == needle)
            best = int(i);
    }
    SendMessageW(list, LB_SETCURSEL, best, 0);
    if (SendMessageW(list, LB_GETCOUNT, 0, 0) > 0) {
        wchar_t text[LF_FACESIZE]{};
        SendMessageW(list, LB_GETTEXT, best, reinterpret_cast<LPARAM>(text));
        p->face = text;
    } else
        p->face.clear();
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
    preview(h);
}
void selectFont(HWND h, bool defaults) {
    auto p = state(h);
    p->updating = true;
    SetDlgItemTextW(h, 1201, L"");
    SetDlgItemInt(h, 1203, defaults ? 12 : app.cfg.point, FALSE);
    SetDlgItemInt(h, 1210, defaults ? defaultLineSpacing : app.cfg.lineSpacing, FALSE);
    CheckDlgButton(h, 1206, !defaults && app.cfg.bold);
    CheckDlgButton(h, 1207, !defaults && app.cfg.italic);
    p->face = defaults ? L"Consolas" : app.cfg.font;
    p->updating = false;
    filter(h);
}
} // namespace
void panelInit(HWND h) {
    auto p = new Panel;
    SetWindowLongPtrW(h, DWLP_USER, reinterpret_cast<LONG_PTR>(p));
    SetWindowLongPtrW(h, GWL_STYLE, GetWindowLongPtrW(h, GWL_STYLE) & ~WS_CAPTION);
    p->heading =
        CreateFontW(-u(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                    CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    app.dialogTheme(h);
    int round = 2;
    DwmSetWindowAttribute(h, 33, &round, sizeof(round));
    MARGINS margin{1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(h, &margin);
    for (auto child = GetWindow(h, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(child);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(id == 1010 ? app.small : app.font), FALSE);
        wchar_t cls[32]{};
        GetClassNameW(child, cls, 32);
        if (!lstrcmpiW(cls, L"Button"))
            SetWindowSubclass(child, buttonProc, 1, 0);
        if (!lstrcmpiW(cls, L"Edit")) {
            SetWindowSubclass(child, fieldProc, 1, 0);
            if (id == IDC_LICENSE_TEXT)
                SetWindowTheme(child, app.dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        }
    }
}
void arrangeSearch(HWND h, bool expanded, bool initial) {
    if (!initial) {
        for (auto child = GetWindow(h, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SendMessageW(child, WM_SETFONT,
                         reinterpret_cast<WPARAM>(GetDlgCtrlID(child) == 1010 ? app.small : app.font), FALSE);
    }
    app.search.expanded = expanded;
    int d = expanded ? 46 : 0;
    bool visible = IsWindowVisible(h);
    if (visible)
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    position(h, 536, 194 + d, initial, true);
    move(h, IDCANCEL, 489, 10, 32, 32);
    for (int j = 0; j < 2; ++j) {
        int y = 54 + j * 46;
        move(h, 1001 + j, 31, y + 8, 244, 21);
        move(h, 1012 + j, 279, y + 4, 28, 28);
        move(h, j ? 1008 : 1007, 324, y, 92, 36);
        move(h, j ? 1009 : IDOK, 424, y, 92, 36);
    }
    for (int id : {1002, 1013, 1008, 1009})
        ShowWindow(GetDlgItem(h, id), expanded ? SW_SHOWNOACTIVATE : SW_HIDE);
    move(h, 1003, 20, 101 + d, 130, 29);
    move(h, 1004, 158, 101 + d, 110, 29);
    move(h, 1005, 274, 101 + d, 126, 29);
    move(h, 1006, 408, 101 + d, 108, 29);
    move(h, 1011, 14, 150 + d, 106, 34);
    move(h, 1010, 130, 157 + d, 383, 20);
    SetDlgItemTextW(h, 1011, expanded ? L"收起替换" : L"展开替换");
    SetWindowTextW(h, expanded ? L"查找和替换" : L"查找");
    if (visible)
        SendMessageW(h, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
bool panelEvent(HWND h, UINT m, WPARAM w, LPARAM l, INT_PTR& result) {
    auto p = state(h);
    if (!p)
        return false;
    LRESULT response{};
    if (menuMessage(m, w, l, response)) {
        SetWindowLongPtrW(h, DWLP_MSGRESULT, response);
        result = TRUE;
        return true;
    }
    result = TRUE;
    switch (m) {
    case WM_ERASEBKGND:
        return true;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps{};
        auto dc = m == WM_PAINT ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
        drawPanel(h, dc);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return true;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORDLG: {
        auto dc = reinterpret_cast<HDC>(w);
        bool field = m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX ||
                     (m == WM_CTLCOLORSTATIC && GetDlgCtrlID(reinterpret_cast<HWND>(l)) == IDC_LICENSE_TEXT);
        if (p->tint != panelColor()) {
            if (p->bg)
                DeleteObject(p->bg);
            p->tint = panelColor();
            p->bg = CreateSolidBrush(p->tint);
        }
        SetBkColor(dc, field ? app.colors.bg : p->tint);
        SetTextColor(dc, field ? app.colors.text : app.colors.sub);
        result = reinterpret_cast<INT_PTR>(field ? app.brush : p->bg);
        return true;
    }
    case WM_LBUTTONDOWN:
        if (GET_Y_LPARAM(l) < u(48)) {
            ReleaseCapture();
            POINT pt{};
            GetCursorPos(&pt);
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(pt.x, pt.y));
            return true;
        }
        break;
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, DWLP_USER, 0);
        delete p;
        break;
    }
    return false;
}
INT_PTR CALLBACK fontProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MEASUREITEM && w == 1202) {
        reinterpret_cast<MEASUREITEMSTRUCT*>(l)->itemHeight = u(31);
        return TRUE;
    }
    if (m == WM_INITDIALOG) {
        panelInit(h);
        position(h, 478, 470, true, false);
        move(h, 1209, 431, 10, 32, 32);
        move(h, 1201, 31, 86, 238, 21);
        move(h, 1202, 23, 125, 256, 156);
        move(h, 1203, 342, 86, 74, 21);
        move(h, 1204, 305, 82, 28, 28);
        move(h, 1205, 425, 82, 28, 28);
        move(h, 1210, 342, 162, 74, 21);
        move(h, 1211, 305, 158, 28, 28);
        move(h, 1212, 425, 158, 28, 28);
        move(h, 1206, 300, 225, 154, 27);
        move(h, 1207, 300, 254, 154, 27);
        move(h, 1208, 12, 417, 90, 35);
        move(h, IDOK, 266, 417, 92, 35);
        move(h, IDCANCEL, 366, 417, 92, 35);
        SendDlgItemMessageW(h, 1201, EM_SETLIMITTEXT, LF_FACESIZE - 1, 0);
        SendDlgItemMessageW(h, 1203, EM_SETLIMITTEXT, 2, 0);
        SendDlgItemMessageW(h, 1210, EM_SETLIMITTEXT, 2, 0);
        SendDlgItemMessageW(h, 1202, LB_SETITEMHEIGHT, 0, u(31));
        auto p = state(h);
        LOGFONTW lf{};
        lf.lfCharSet = DEFAULT_CHARSET;
        auto dc = GetDC(h);
        EnumFontFamiliesExW(dc, &lf, collectFont, reinterpret_cast<LPARAM>(p), 0);
        ReleaseDC(h, dc);
        auto& fonts = p->families;
        std::sort(fonts.begin(), fonts.end());
        fonts.erase(std::unique(fonts.begin(), fonts.end()), fonts.end());
        selectFont(h, false);
        return TRUE;
    }
    if (m == WM_DRAWITEM && w == 1202) {
        auto item = reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (item->itemID == UINT(-1))
            return TRUE;
        wchar_t name[LF_FACESIZE]{};
        SendDlgItemMessageW(h, 1202, LB_GETTEXT, item->itemID, reinterpret_cast<LPARAM>(name));
        RECT r = item->rcItem;
        auto dc = item->hDC;
        surface(dc, r, app.colors.bg);
        bool selected = item->itemState & ODS_SELECTED;
        if (selected) {
            InflateRect(&r, -u(2), -u(1));
            surface(dc, r, app.colors.soft, u(4));
            surface(dc, {r.left, r.top + u(6), r.left + u(3), r.bottom - u(6)}, app.colors.accent, u(1));
        }
        r.left += u(10);
        labelText(dc, r, name, app.font, selected ? app.colors.accent : app.colors.text);
        return TRUE;
    }
    INT_PTR result{};
    if (panelEvent(h, m, w, l, result))
        return result;
    if (m == WM_CLOSE) {
        EndDialog(h, 0);
        return TRUE;
    }
    if (m != WM_COMMAND)
        return FALSE;
    auto p = state(h);
    if (!p || p->updating)
        return FALSE;
    int id = LOWORD(w), event = HIWORD(w);
    if (id == IDCANCEL || id == 1209) {
        EndDialog(h, 0);
        return TRUE;
    }
    if (id == 1201 && event == EN_CHANGE) {
        filter(h);
        return TRUE;
    }
    if (id == 1202 && event == LBN_SELCHANGE) {
        auto at = SendDlgItemMessageW(h, 1202, LB_GETCURSEL, 0, 0);
        wchar_t face[LF_FACESIZE]{};
        if (at != LB_ERR)
            SendDlgItemMessageW(h, 1202, LB_GETTEXT, at, reinterpret_cast<LPARAM>(face));
        p->face = face;
        preview(h);
        return TRUE;
    }
    if (id == 1204 || id == 1205 || id == 1211 || id == 1212) {
        const bool size = id == 1204 || id == 1205;
        const int field = size ? 1203 : 1210;
        const int step = id == 1204 || id == 1211 ? -1 : 1;
        const int n = int(GetDlgItemInt(h, field, nullptr, FALSE));
        SetDlgItemInt(h, field, std::clamp(n + step, size ? 6 : 0, size ? 72 : maxLineSpacing), FALSE);
        return TRUE;
    }
    if (((id == 1203 || id == 1210) && event == EN_CHANGE) || id == 1206 || id == 1207) {
        preview(h);
        return TRUE;
    }
    if (id == 1208) {
        selectFont(h, true);
        return TRUE;
    }
    if (id == IDOK || (id == 1202 && event == LBN_DBLCLK)) {
        if (!p->sample)
            return TRUE;
        app.cfg.font = p->face;
        app.cfg.point = GetDlgItemInt(h, 1203, nullptr, FALSE);
        app.cfg.lineSpacing = GetDlgItemInt(h, 1210, nullptr, FALSE);
        app.cfg.bold = IsDlgButtonChecked(h, 1206);
        app.cfg.italic = IsDlgButtonChecked(h, 1207);
        app.cfg.zoom = 0;
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}
bool App::chooseFont() {
    return DialogBoxParamW(instance, MAKEINTRESOURCEW(104), win, fontProc, 0) == 1;
}
static constexpr wchar_t projectUrl[] = L"https://github.com/IvenSu/LitePad";

// Read the selected license only when requested, including in a standalone EXE.
static wstring licenseText(int id) {
    const auto res = FindResourceW(app.instance, MAKEINTRESOURCEW(id), RT_RCDATA);
    const auto bytes = res ? static_cast<const char*>(LockResource(LoadResource(app.instance, res))) : nullptr;
    if (!bytes)
        return L"无法读取内嵌许可。";
    auto body = wide(string_view(bytes, SizeofResource(app.instance, res)));
    wstring text;
    if (id == IDR_GPL) {
        text = L"LitePad  ·  Copyright (C) 2026 IvenSu  ·  GPL-3.0-only\r\n"
               L"仅适用 GNU GPL 第 3 版。可依照下列条款修改和再分发。本软件不提供担保。\r\n"
               L"本版本完整源码及构建脚本可在对应发行页免费获取。\r\n";
        text += projectUrl;
        text += L"/releases/tag/v1.4.0\r\n\r\n";
    }
    text.reserve(text.size() + body.size() + 1024);
    for (const auto c : body) {
        if (c == L'\n' && (text.empty() || text.back() != L'\r'))
            text += L'\r';
        text += c;
    }
    return text;
}
INT_PTR CALLBACK licenseProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) {
        panelInit(h);
        position(h, 608, 450, true, false);
        move(h, IDC_LICENSE_TITLE, 21, 16, 565, 27);
        move(h, IDC_LICENSE_TEXT, 31, 65, 546, 312);
        move(h, IDOK, 504, 398, 84, 34);
        const auto title = l == IDR_GPL ? L"开源协议  ·  GPL-3.0-only" : L"第三方许可";
        SetWindowTextW(h, title);
        SetDlgItemTextW(h, IDC_LICENSE_TITLE, title);
        SendDlgItemMessageW(h, IDC_LICENSE_TITLE, WM_SETFONT, reinterpret_cast<WPARAM>(state(h)->heading), FALSE);
        SendDlgItemMessageW(h, IDC_LICENSE_TEXT, EM_SETLIMITTEXT, 1024 * 1024, 0);
        SetDlgItemTextW(h, IDC_LICENSE_TEXT, licenseText(int(l)).c_str());
        SendDlgItemMessageW(h, IDC_LICENSE_TEXT, EM_SETSEL, 0, 0);
        SetFocus(GetDlgItem(h, IDC_LICENSE_TEXT));
        return FALSE;
    }
    INT_PTR result{};
    if (panelEvent(h, m, w, l, result))
        return result;
    if (m == WM_CLOSE || (m == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL))) {
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}
INT_PTR CALLBACK aboutProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) {
        panelInit(h);
        position(h, 502, 468, true, false);
        move(h, IDC_ABOUT_NAME, 74, 17, 404, 24);
        move(h, IDC_ABOUT_DETAILS, 74, 45, 404, 20);
        move(h, IDC_ABOUT_INTRO_LABEL, 24, 91, 454, 22);
        move(h, IDC_ABOUT_INTRO, 24, 118, 454, 39);
        move(h, IDC_ABOUT_FEATURES_LABEL, 24, 161, 454, 22);
        move(h, IDC_ABOUT_FEATURES, 24, 188, 454, 60);
        move(h, IDC_ABOUT_DEPENDENCIES_LABEL, 24, 249, 454, 22);
        move(h, IDC_ABOUT_DEPENDENCIES, 24, 276, 454, 60);
        move(h, IDC_ABOUT_COPYRIGHT, 24, 356, 454, 21);
        move(h, IDC_ABOUT_TERMS, 24, 380, 454, 21);
        SendDlgItemMessageW(h, IDC_ABOUT_TERMS, WM_SETFONT, reinterpret_cast<WPARAM>(app.small), FALSE);
        move(h, IDC_ABOUT_PROJECT, 14, 414, 76, 34);
        move(h, IDC_ABOUT_ISSUES, 94, 414, 76, 34);
        move(h, IDC_ABOUT_GPL, 191, 414, 85, 34);
        move(h, IDC_ABOUT_LICENSE, 284, 414, 102, 34);
        move(h, IDOK, 394, 414, 84, 34);
        for (const auto id : {IDC_ABOUT_INTRO_LABEL, IDC_ABOUT_FEATURES_LABEL, IDC_ABOUT_DEPENDENCIES_LABEL})
            SendDlgItemMessageW(h, id, WM_SETFONT, reinterpret_cast<WPARAM>(app.strong), FALSE);
        SendDlgItemMessageW(h, IDC_ABOUT_NAME, WM_SETFONT, reinterpret_cast<WPARAM>(state(h)->heading), FALSE);
        SetFocus(GetDlgItem(h, IDOK));
        return FALSE;
    }
    INT_PTR result{};
    if (panelEvent(h, m, w, l, result)) {
        const int control = m == WM_CTLCOLORSTATIC ? GetDlgCtrlID(reinterpret_cast<HWND>(l)) : 0;
        if (control && control != IDC_ABOUT_DETAILS && control != IDC_ABOUT_TERMS)
            SetTextColor(reinterpret_cast<HDC>(w), app.colors.text);
        return result;
    }
    const auto id = LOWORD(w);
    if (m == WM_CLOSE || (m == WM_COMMAND && (id == IDOK || id == IDCANCEL))) {
        EndDialog(h, 0);
        return TRUE;
    }
    if (m == WM_COMMAND && (id == IDC_ABOUT_LICENSE || id == IDC_ABOUT_GPL)) {
        DialogBoxParamW(app.instance, MAKEINTRESOURCEW(IDD_LICENSE), h, licenseProc,
                        id == IDC_ABOUT_GPL ? IDR_GPL : IDR_NOTICES);
        return TRUE;
    }
    if (m == WM_COMMAND && (id == IDC_ABOUT_PROJECT || id == IDC_ABOUT_ISSUES)) {
        const wstring url = wstring(projectUrl) + (id == IDC_ABOUT_PROJECT ? L"" : L"/issues");
        ShellScope shell;
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(h, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            app.ask(L"请在浏览器中打开以下地址。\n\n" + url, MB_OK | MB_ICONINFORMATION, h);
        return TRUE;
    }
    return FALSE;
}
void App::showAbout() {
    DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_ABOUT), win, aboutProc, 0);
}
} // namespace lp
