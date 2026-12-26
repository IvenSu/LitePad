// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <deque>
namespace lp {
void surface(HDC dc, RECT r, COLORREF fill, int radius, COLORREF edge) {
    auto b = GetStockObject(DC_BRUSH);
    SetDCBrushColor(dc, fill);
    if (!radius && edge == CLR_INVALID) {
        FillRect(dc, &r, static_cast<HBRUSH>(b));
        return;
    }
    auto ob = SelectObject(dc, b),
         op = SelectObject(dc, GetStockObject(edge == CLR_INVALID ? NULL_PEN : DC_PEN));
    if (edge != CLR_INVALID)
        SetDCPenColor(dc, edge);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, op);
    SelectObject(dc, ob);
}
void labelText(HDC dc, RECT r, const wstring& s, HFONT f, COLORREF ink, UINT align) {
    auto old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    DrawTextW(dc, s.data(), int(s.size()), &r,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
    SelectObject(dc, old);
}
bool App::toolEnabled(int id) const {
    auto d = active >= 0 && active < int(tabs.size()) ? tabs[active].get() : nullptr;
    const bool write = d && !d->readonly;
    switch (id) {
    case Save:
    case InsertTime:
        return write;
    case NoteBold:
    case NoteItalic:
        return canFormatNote() && sci(SCI_GETSELECTIONSTART) != sci(SCI_GETSELECTIONEND);
    case NoteHeading:
    case NoteOrdered:
    case NoteBullet:
        return canFormatNote();
    case Undo:
        return write && sci(SCI_CANUNDO);
    case Redo:
        return write && sci(SCI_CANREDO);
    case Paste:
        return write && IsClipboardFormatAvailable(CF_UNICODETEXT);
    case Cut:
    case Copy:
        return (id == Copy || write) && sci(SCI_GETSELECTIONSTART) != sci(SCI_GETSELECTIONEND);
    default:
        return true;
    }
}
void App::toolHint(int id) {
    const wchar_t* tip = id == MenuSettings  ? L"设置"
                         : id == ToolbarMore ? L"更多工具"
                         : id == NewTab      ? L"新建标签页  Ctrl+N"
                         : id == TabList     ? L"所有标签页"
                                             : nullptr;
    for (auto& t : tools)
        if (t.id == id)
            tip = t.hint;
    if (!hint && !tip)
        return;
    if (!hint) {
        INITCOMMONCONTROLSEX ic{sizeof(ic), ICC_BAR_CLASSES};
        InitCommonControlsEx(&ic);
        hint = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr,
                               WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, win, nullptr, instance,
                               nullptr);
        if (!hint)
            return;
        SendMessageW(hint, TTM_SETDELAYTIME, TTDT_INITIAL, 420);
    }
    TOOLINFOW ti{sizeof(ti)};
    ti.hwnd = win;
    ti.uId = 1;
    ti.uFlags = TTF_SUBCLASS | TTF_TRANSPARENT;
    SendMessageW(hint, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    if (!tip)
        return;
    for (auto& h : hits)
        if (h.cmd == id)
            ti.rect = h.rect;
    ti.lpszText = const_cast<wchar_t*>(tip);
    SendMessageW(hint, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(win, &pt);
    MSG move{win, WM_MOUSEMOVE, 0, MAKELPARAM(pt.x, pt.y)};
    SendMessageW(hint, TTM_RELAYEVENT, 0, reinterpret_cast<LPARAM>(&move));
}
namespace {
struct Row {
    wstring name, key;
    wchar_t mnemonic = 0;
    bool separator = false, child = false;
    int width = 0;
};
int extent(HDC dc, HFONT font, const wstring& s) {
    SIZE size{};
    auto old = SelectObject(dc, font);
    GetTextExtentPoint32W(dc, s.data(), int(s.size()), &size);
    SelectObject(dc, old);
    return size.cx;
}
void prepare(HMENU menu, HDC dc, std::deque<Row>& rows) {
    int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mi{sizeof(mi)};
        wchar_t raw[512]{};
        mi.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_SUBMENU;
        mi.dwTypeData = raw;
        mi.cch = std::size(raw) - 1;
        if (!GetMenuItemInfoW(menu, i, TRUE, &mi))
            continue;
        auto& row = rows.emplace_back();
        row.separator = (mi.fType & MFT_SEPARATOR) != 0;
        row.child = mi.hSubMenu != nullptr;
        row.name = raw;
        if (auto tab = row.name.find(L'\t'); tab != wstring::npos) {
            row.key = row.name.substr(tab + 1);
            row.name.resize(tab);
        }
        if (auto start = row.name.find(L"(&"); start != wstring::npos && start + 3 < row.name.size() &&
                                               row.name[start + 3] == L')' && row.name[start + 2] != L'&') {
            row.mnemonic = towupper(row.name[start + 2]);
            row.name.erase(start, 4);
        }
        for (size_t p = 0; (p = row.name.find(L"&&", p)) != wstring::npos; ++p)
            row.name.erase(p, 1);
        row.width = std::clamp(extent(dc, app.font, row.name) + extent(dc, app.small, row.key) +
                                   app.px(row.key.empty() ? 52 : 85),
                               app.px(172), app.px(560));
        mi.fMask = MIIM_FTYPE | MIIM_DATA;
        mi.fType |= MFT_OWNERDRAW;
        mi.dwItemData = reinterpret_cast<ULONG_PTR>(&row);
        SetMenuItemInfoW(menu, i, TRUE, &mi);
        if (mi.hSubMenu)
            prepare(mi.hSubMenu, dc, rows);
    }
}
} // namespace
#ifdef LITEPAD_TEST
// Exercise the real native menu data and owner drawing without opening a popup on the user's desktop.
bool drawCheckedMenu(HMENU h, HDC dc, int width, int& height) {
    std::deque<Row> rows;
    prepare(h, dc, rows);
    height = 0;
    for (int i = 0; i < GetMenuItemCount(h); ++i) {
        MENUITEMINFOW mi{sizeof(mi)};
        mi.fMask = MIIM_ID | MIIM_FTYPE | MIIM_DATA | MIIM_STATE;
        if (!GetMenuItemInfoW(h, i, TRUE, &mi) || !(mi.fType & MFT_OWNERDRAW) || !mi.dwItemData)
            return false;
        MEASUREITEMSTRUCT size{ODT_MENU, 0, mi.wID, 0, 0, mi.dwItemData};
        if (!SendMessageW(app.win, WM_MEASUREITEM, 0, reinterpret_cast<LPARAM>(&size)))
            return false;
        auto& row = *reinterpret_cast<Row*>(mi.dwItemData);
        if (row.name.find(L"(&") != wstring::npos || !size.itemHeight || int(size.itemWidth) > width)
            return false;
        UINT flags = mi.fState & MFS_DISABLED  ? ODS_DISABLED
                     : mi.wID == Find          ? ODS_SELECTED
                     : mi.fState & MFS_CHECKED ? ODS_CHECKED
                                               : 0;
        DRAWITEMSTRUCT draw{ODT_MENU,     0,
                            mi.wID,       ODA_DRAWENTIRE,
                            flags,        reinterpret_cast<HWND>(h),
                            dc,           {0, height, width, height + int(size.itemHeight)},
                            mi.dwItemData};
        if (!SendMessageW(app.win, WM_DRAWITEM, 0, reinterpret_cast<LPARAM>(&draw)))
            return false;
        height += size.itemHeight;
    }
    return true;
}
#endif
int App::track(HMENU h, POINT screen, HWND owner) {
    // Native menus retain keyboard navigation, high-contrast support and submenu behaviour.
    HIGHCONTRASTW hc{sizeof(hc)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    std::deque<Row> rows;
    auto bg = CreateSolidBrush(dark ? color(0x2c2c2c) : color(0xf9f9f9));
    if (!(hc.dwFlags & HCF_HIGHCONTRASTON)) {
        HDC dc = GetDC(owner);
        prepare(h, dc, rows);
        ReleaseDC(owner, dc);
        MENUINFO info{sizeof(info)};
        info.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
        info.hbrBack = bg;
        SetMenuInfo(h, &info);
    }
    int key = TrackPopupMenuEx(h, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN, screen.x, screen.y, owner,
                               nullptr);
    DestroyMenu(h);
    DeleteObject(bg);
    return key;
}
bool menuMessage(UINT m, WPARAM w, LPARAM l, LRESULT& result) {
    if (m == WM_MENUCHAR) {
        auto h = reinterpret_cast<HMENU>(l);
        for (int i = 0; i < GetMenuItemCount(h); ++i) {
            MENUITEMINFOW mi{sizeof(mi)};
            mi.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_STATE;
            if (GetMenuItemInfoW(h, i, TRUE, &mi) && (mi.fType & MFT_OWNERDRAW) && mi.dwItemData &&
                !(mi.fState & MFS_DISABLED) &&
                reinterpret_cast<Row*>(mi.dwItemData)->mnemonic == towupper(LOWORD(w))) {
                result = MAKELRESULT(i, MNC_EXECUTE);
                return true;
            }
        }
        return false;
    }
    if (m == WM_MEASUREITEM) {
        auto t = reinterpret_cast<MEASUREITEMSTRUCT*>(l);
        if (!t || t->CtlType != ODT_MENU || !t->itemData)
            return false;
        auto& row = *reinterpret_cast<Row*>(t->itemData);
        t->itemWidth = row.width;
        t->itemHeight = app.px(row.separator ? 9 : 33);
        result = TRUE;
        return true;
    }
    if (m != WM_DRAWITEM)
        return false;
    auto t = reinterpret_cast<DRAWITEMSTRUCT*>(l);
    if (!t || t->CtlType != ODT_MENU || !t->itemData)
        return false;
    auto& row = *reinterpret_cast<Row*>(t->itemData);
    auto dc = t->hDC;
    auto& c = app.colors;
    auto px = [](int i) { return app.px(i); };
    bool off = t->itemState & (ODS_DISABLED | ODS_GRAYED), hot = t->itemState & ODS_SELECTED;
    COLORREF ink = off ? (app.dark ? color(0x909090) : color(0x969696)) : c.text;
    RECT r = t->rcItem;
    int saved = SaveDC(dc);
    surface(dc, r, app.dark ? color(0x2c2c2c) : color(0xf9f9f9));
    if (row.separator) {
        auto y = (r.top + r.bottom) / 2;
        surface(dc, {r.left + px(7), y, r.right - px(7), y + 1}, c.line);
    } else {
        InflateRect(&r, -px(4), -px(1));
        if (hot && !off)
            surface(dc, r, c.hover, px(5));
        if (t->itemState & ODS_CHECKED)
            labelText(dc, {r.left, r.top, r.left + px(25), r.bottom}, L"\uE73E", app.icons, c.accent,
                      DT_CENTER);
        r.left += px(26);
        r.right -= px(row.child ? 22 : 12);
        if (!row.key.empty()) {
            labelText(dc, r, row.key, app.small, off ? ink : c.sub, DT_RIGHT);
            r.right -= extent(dc, app.small, row.key) + px(16);
        }
        labelText(dc, r, row.name, app.font, ink);
    }
    RestoreDC(dc, saved);
    result = TRUE;
    return true;
}
} // namespace lp
