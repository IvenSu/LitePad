// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <bit>
namespace lp {
void App::fonts() {
    auto make = [&](HFONT& out, int n, int weight, const wchar_t* family) {
        if (out)
            DeleteObject(out);
        out = CreateFontW(-px(n), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, family);
    };
    make(font, 14, FW_NORMAL, L"Microsoft YaHei UI");
    make(strong, 14, FW_SEMIBOLD, L"Microsoft YaHei UI");
    make(small, 12, FW_NORMAL, L"Microsoft YaHei UI");
    make(icons, 15, FW_NORMAL, L"Segoe Fluent Icons");
    make(listDigits, 9, FW_SEMIBOLD, L"Segoe UI");
    HDC dc = GetDC(win);
    auto before = SelectObject(dc, icons);
    wchar_t face[LF_FACESIZE]{};
    GetTextFaceW(dc, LF_FACESIZE, face);
    SelectObject(dc, before);
    ReleaseDC(win, dc);
    if (lstrcmpiW(face, L"Segoe Fluent Icons"))
        make(icons, 15, FW_NORMAL, L"Segoe MDL2 Assets");
    auto old = icon;
    icon = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(IDI_LITEPAD), IMAGE_ICON, px(22), px(22), LR_DEFAULTCOLOR));
    SendMessageW(win, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    if (old)
        DestroyIcon(old);
}
void App::theme() {
    DWORD light = 1, n = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &n);
    dark = cfg.theme == 2 || (!cfg.theme && !light);
    colors = dark ? Palette{color(0x202020), color(0x272727), color(0xf5f5f5), color(0xc4c4c4),
                            color(0x414141), color(0x404040), color(0x76c9ff), color(0x284660),
                            color(0x2e3033), color(0x225b86), color(0xff9a9a)}
                  : Palette{color(0xeceff3), color(0xffffff), color(0x1b1b1b), color(0x60656d),
                            color(0xe0e3e8), color(0xe7ebf0), color(0x0067c0), color(0xddeeff),
                            color(0xf6f9fc), color(0xc5e3ff), color(0xb3261e)};

    if (brush)
        DeleteObject(brush);
    brush = CreateSolidBrush(colors.bg);
    BOOL mode = dark;
    if (FAILED(DwmSetWindowAttribute(win, 20, &mode, sizeof(mode))))
        DwmSetWindowAttribute(win, 19, &mode, sizeof(mode));
    int round = 2, backdrop = cfg.native ? 1 : 4;
    DwmSetWindowAttribute(win, 33, &round, sizeof(round));
    DwmSetWindowAttribute(win, 38, &backdrop, sizeof(backdrop));
    auto u = GetModuleHandleW(L"uxtheme.dll");
    wchar_t build[32]{};
    DWORD bytes = sizeof(build);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber",
                 RRF_RT_REG_SZ, nullptr, build, &bytes);
    if (u && wcstol(build, nullptr, 10) >= 18362) {
        using Mode = int(WINAPI*)(int);
        using Flush = void(WINAPI*)();
        auto prefer = std::bit_cast<Mode>(GetProcAddress(u, MAKEINTRESOURCEA(135)));
        auto flush = std::bit_cast<Flush>(GetProcAddress(u, MAKEINTRESOURCEA(136)));
        if (prefer && flush) {
            prefer(cfg.adapt ? (dark ? 2 : 3) : 0);
            flush();
        }
    }
    SetWindowTheme(edit, dark && cfg.adapt ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    if (search.win)
        dialogTheme(search.win);
    if (current())
        style();
    invalidate();
}
void App::systemFrame() {
    SetWindowPos(win, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    MARGINS m{0, 0, cfg.native ? 0 : 1, 0};
    DwmExtendFrameIntoClientArea(win, &m);
    layout();
    invalidate();
}
void App::layout() {
    RECT r{};
    GetClientRect(win, &r);
    int editorTop = px(80), statusHeight = cfg.status || busy || !notice.empty() ? px(30) : 0;
    bool resized = width != r.right || height != r.bottom || top != editorTop || bottom != statusHeight;
    width = r.right;
    height = r.bottom;
    top = editorTop;
    bottom = statusHeight;
    if (edit && (!editorPlaced || resized)) {
        SetWindowPos(edit, nullptr, 0, top, width, std::max(0, height - top - bottom),
                     SWP_NOACTIVATE | SWP_NOZORDER);
        editorPlaced = true;
    }
}
void App::invalidate(bool statusOnly) {
    if (!win)
        return;
    RECT r{0, height - bottom, width, height};
    InvalidateRect(win, statusOnly ? &r : nullptr, FALSE);
}
void App::title() {
    auto d = current();
    auto s = (d ? wstring(d->changed() ? L"* " : L"") + d->title() + L"  –  " : wstring()) + L"LitePad";

    SetWindowTextW(win, s.c_str());
}
int App::ask(const wstring& s, UINT type, HWND owner) {
    return MessageBoxW(owner ? owner : win, s.c_str(), L"LitePad", type);
}
void App::notify(const wstring& s) {
    notice = s;
    if (!cfg.status)
        layout();
    SetTimer(win, TNotice, 3800, nullptr);
    invalidate(true);
}
int App::hit(POINT p) const {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (inside(it->rect, p))
            return it->cmd;
    return 0;
}
LRESULT App::caption(POINT p) {
    ScreenToClient(win, &p);
    if (!IsZoomed(win)) {
        int edge = px(6);
        bool left = p.x < edge, right = p.x >= width - edge, up = p.y < edge, low = p.y >= height - edge;
        if (up)
            return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        if (low)
            return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left)
            return HTLEFT;
        if (right)
            return HTRIGHT;
    }
    if (p.y < px(43)) {
        if (p.x >= width - px(46))
            return HTCLOSE;
        if (p.x >= width - px(92))
            return HTMAXBUTTON;
        if (p.x >= width - px(138))
            return HTMINBUTTON;
        if (p.x < px(38))
            return HTSYSMENU;
        if (!hit(p))
            return HTCAPTION;
    }
    return HTCLIENT;
}
static void drawListGlyph(HDC dc, const RECT& bounds, int dpi, COLORREF ink, HFONT digits, bool ordered) {
    const LONG x = (bounds.left + bounds.right) / 2, y = (bounds.top + bounds.bottom) / 2;
    const auto px = [dpi](int n) { return MulDiv(n, dpi, 96); };
    const int stroke = px(1), dot = px(3);
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, ink);
    SelectObject(dc, brush);
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, digits);
    SetTextColor(dc, ink);
    for (int row = 0; row < 2; ++row) {
        const LONG center = y + px(row * 8 - 4);
        const LONG top = center - stroke / 2;
        RECT line{x - px(1), top, x + px(7), top + stroke};
        FillRect(dc, &line, brush);
        if (ordered) {
            RECT index{x - px(8), center - px(4), x - px(2), center + px(4)};
            DrawTextW(dc, row == 0 ? L"1" : L"2", 1, &index,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        } else {
            const LONG middle = x - px(5);
            const LONG left = middle - dot / 2, top = center - dot / 2;
            Ellipse(dc, left, top, left + dot, top + dot);
        }
    }
}
void App::paint(HDC dest) {
    if (width <= 0 || height <= 0 || !font)
        return;
    // Allocate just the two narrow chrome strips, never a full 4K window bitmap.
    HDC dc = CreateCompatibleDC(dest);
    HBITMAP bitmap = CreateCompatibleBitmap(dest, width, top + bottom + 2);
    if (!dc || !bitmap) {
        if (dc)
            DeleteDC(dc);
        if (bitmap)
            DeleteObject(bitmap);
        return;
    }
    auto ob = SelectObject(dc, bitmap);
    SetBkMode(dc, TRANSPARENT);
    hits.clear();
    auto fill = [&](RECT r, COLORREF c, int radius = 0) {
        SetDCBrushColor(dc, c);
        auto b = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        if (radius) {
            SelectObject(dc, b);
            SelectObject(dc, GetStockObject(NULL_PEN));
            RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, px(radius), px(radius));
        } else
            FillRect(dc, &r, b);
    };
    auto label = [&](RECT r, const wstring& s, HFONT f, COLORREF c, UINT align = DT_CENTER) {
        SelectObject(dc, f);
        SetTextColor(dc, c);
        DrawTextW(dc, s.c_str(), int(s.size()), &r,
                  DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
    };
    auto buttonFace = [&](RECT r, int id, bool enabled, bool selected) {
        hits.push_back({r, id});
        if (enabled && (selected || hover == id || pressed == id))
            fill(r, selected ? colors.soft : colors.hover, 9);
    };
    auto button = [&](RECT r, int id, const wstring& t, HFONT f, COLORREF c) {
        buttonFace(r, id, true, false);
        label(r, t, f, c);
    };
    int bar = px(44);
    fill({0, 0, width, bar}, colors.frame);
    const auto chrome = dark ? color(0x2c2c2c) : color(0xf9fafb);
    fill({0, bar, width, top}, chrome);
    if (icon)
        DrawIconEx(dc, px(12), px(12), icon, px(22), px(22), 0, nullptr, DI_NORMAL);
    int left = px(43), right = width - px(cfg.native ? 10 : 146);
    if (admin) {
        label({left, 0, left + px(55), bar}, L"管理员", small, colors.accent);
        left += px(57);
    }
    int n = int(tabs.size());
    int available = std::max(px(80), right - left - px(42));
    bool overflow = n * px(112) > available;
    if (overflow)
        available -= px(36);
    int visible = std::max(1, std::min(n, available / px(112)));
    int tw = std::min(px(208), std::max(px(68), available / visible));
    if (active < firstTab)
        firstTab = active;
    if (active >= firstTab + visible)
        firstTab = active - visible + 1;
    firstTab = std::clamp(firstTab, 0, std::max(0, n - visible));
    int x = left;
    for (int i = firstTab; i < std::min(n, firstTab + visible); ++i, x += tw) {
        RECT r{x, px(7), x + tw - px(3), bar};
        int id = TabBase + i;
        bool on = i == active, hot = hover == id || hover == TabCloseBase + i;
        hits.push_back({r, id});
        if (on) {
            fill({r.left, r.top, r.right, bar + px(10)}, chrome, 16);

        } else if (hot)
            fill({r.left, r.top, r.right, bar - px(3)}, colors.hover, 12);
        else if (i + 1 != active)
            fill({r.right, px(15), r.right + 1, bar - px(10)}, colors.line);
        int start = x + px(13);
        if (tabs[i]->changed()) {
            fill({start, px(22), start + px(7), px(29)}, colors.accent, 8);
            start += px(13);
        }
        RECT close{r.right - px(29), px(13), r.right - px(5), px(37)};
        label({start, r.top, close.left - px(2), bar}, tabs[i]->title(), on ? strong : font,
              on ? colors.text : colors.sub, DT_LEFT);
        if (hot || on)
            button(close, TabCloseBase + i, L"\xe711", icons, colors.sub);
    }
    button({x + px(3), px(10), x + px(34), px(40)}, NewTab, L"\xe710", icons, colors.text);
    if (overflow)
        button({x + px(37), px(10), x + px(68), px(40)}, TabList, L"\xe70d", icons, colors.text);
    if (!cfg.native) {
        int k = 0;
        for (int cap : {HTCLOSE, HTMAXBUTTON, HTMINBUTTON}) {
            RECT r{width - px(46 * (k + 1)), 0, width - px(46 * k), px(39)};
            ++k;
            if (captionHot == cap)
                fill(r, cap == HTCLOSE ? color(0xc42b1c) : colors.hover);
            label(r,
                  cap == HTCLOSE       ? L"\xe8bb"
                  : cap == HTMINBUTTON ? L"\xe921"
                  : IsZoomed(win)      ? L"\xe923"
                                       : L"\xe922",
                  icons, captionHot == HTCLOSE && cap == HTCLOSE ? RGB(255, 255, 255) : colors.text);
        }
    }
    x = px(5);
    int id = MenuFile;
    for (auto name : {L"文件", L"编辑", L"查看", L"语言"}) {
        button({x, bar + px(2), x + px(51), top - px(3)}, id++, name, font, colors.text);
        x += px(52);
    }
    int endTools = width - px(48);
    button({endTools + px(5), bar + px(2), width - px(8), top - px(3)}, MenuSettings, L"\uE713", icons,
           colors.text);
    if (auto d = current(); d && (d->readonly || d->large)) {
        RECT badge{endTools - px(91), bar + px(7), endTools, top - px(7)};
        fill(badge, colors.soft, 10);
        label(badge, d->readonly ? L"只读" : L"大文件保护", small, colors.accent);
        endTools -= px(99);
    }
    if (cfg.toolbar && cfg.tools) {
        int span = 0, prev = -1;
        auto group = [](int i) { return i < 2 ? 0 : i < 4 ? 1 : i < 7 ? 2 : i < 9 ? 3 : 4; };
        auto buttonWidth = [](int id) { return id == NoteHeading ? 43 : 32; };
        for (int i = 0; i < int(std::size(tools)); ++i)
            if (cfg.tools & (1 << i)) {
                if (prev >= 0 && prev != group(i))
                    span += px(13);
                span += px(buttonWidth(tools[i].id) + 3);
                prev = group(i);
            }
        if (span + px(16) > endTools - x) {
            button({endTools - px(35), bar + px(2), endTools - px(3), top - px(3)}, ToolbarMore, L"\uE712",
                   icons, colors.text);
        } else {
            x = std::clamp((width - span) / 2, x + px(8), endTools - span - px(8));
            prev = -1;
            for (int i = 0; i < int(std::size(tools)); ++i)
                if (cfg.tools & (1 << i)) {
                    if (prev >= 0 && prev != group(i)) {
                        fill({x + px(5), bar + px(10), x + px(5) + 1, top - px(10)}, colors.line);
                        x += px(13);
                    }
                    auto& t = tools[i];
                    const bool enabled = toolEnabled(t.id);
                    const int heading = enabled && t.id == NoteHeading ? noteHeadingLevel() : -1;
                    const bool selected = heading > 0 || (enabled && noteToolActive(t.id));
                    const int buttonSpan = buttonWidth(t.id);
                    RECT box{x, bar + px(2), x + px(buttonSpan), top - px(3)};
                    const auto ink = !enabled   ? (dark ? color(0x858585) : color(0xa1a5aa))
                                     : selected ? colors.accent
                                                : colors.text;
                    buttonFace(box, t.id, enabled, selected);
                    if (t.id == NoteHeading) {
                        label({box.left + px(3), box.top, box.right - px(15), box.bottom},
                              heading > 0 ? L"H" + to_wstring(heading) : L"H", strong, ink);
                        label({box.right - px(19), box.top, box.right - px(3), box.bottom}, L"\uE70D", icons,
                              ink);
                    } else if (t.id == NoteOrdered || t.id == NoteBullet)
                        drawListGlyph(dc, box, dpi, ink, listDigits, t.id == NoteOrdered);
                    else
                        label(box, t.symbol, icons, ink);
                    prev = group(i);
                    x += px(buttonSpan + 3);
                }
        }
    }

    fill({0, top - 1, width, top}, colors.line);
    BitBlt(dest, 0, 0, width, top, dc, 0, 0, SRCCOPY);
    if (bottom > 0) {
        fill({0, top, width, top + bottom}, chrome);
        fill({0, top, width, top + 1}, colors.line);
        int y = height - bottom;
        auto region = [&](int l, int r, int cmd, const wstring& s, bool rightAlign = false) {
            RECT box{l, top + 1, r, top + bottom};
            if (cmd) {
                hits.push_back({{l, y + 1, r, height}, cmd});
                if (hover == cmd)
                    fill(box, colors.hover);
            }
            if (l > px(10))
                fill({l, top + px(8), l + 1, top + bottom - px(8)}, colors.line);
            if (rightAlign) {
                box.left += px(12);
                label(box, s, small, colors.sub, DT_LEFT);
            } else
                label(box, s, small, colors.sub);
        };
        if (busy && progress) {
            region(0, width - px(120), 0,
                   L"正在打开  " + pendingName + L"   " + to_wstring(progress->percent.load()) + L"%", true);
            region(width - px(120), width, CancelLoad, L"取消  Esc");
            fill({0, top, MulDiv(width, progress->percent, 100), top + px(2)}, colors.accent);
        } else if (!notice.empty())
            region(0, width - px(10), 0, notice, true);
        else if (auto d = current()) {
            int end = width;
            auto section = [&](int size, int action, const wstring& s) {
                int a = end - px(size);
                region(a, end, action, s);
                end = a;
            };
            section(99, LangMenu, languages[d->lang].name);
            section(100, EncodingMenu, encNames[d->fmt.enc]);
            section(66, EolMenu, d->fmt.mixed ? L"混合" : endNames[d->fmt.eol]);
            if (width > px(495))
                section(68, ZoomReset, to_wstring(MulDiv(cfg.point + cfg.zoom, 100, cfg.point)) + L"%");
            auto pos = sci(SCI_GETCURRENTPOS), line = sci(SCI_LINEFROMPOSITION, pos);
            auto col = sci(SCI_GETCOLUMN, pos);
            wstring position = L"第 " + to_wstring(line + 1) + L" 行，第 " + to_wstring(col + 1) + L" 列";
            int split = std::min(px(186), end);
            region(0, split, GoTo, position, true);
            if (end - split > px(90)) {
                auto a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
                wstring info;
                if (b > a) {
                    auto lines = sci(SCI_LINEFROMPOSITION, b) - sci(SCI_LINEFROMPOSITION, a) + 1;
                    info = L"已选 " +
                           to_wstring(b - a > 2 * 1024 * 1024 ? b - a : sci(SCI_COUNTCHARACTERS, a, b)) +
                           (b - a > 2 * 1024 * 1024 ? L" 字节 / " : L" 字符 / ") + to_wstring(lines) + L" 行";
                } else
                    info = d->large ? to_wstring(length() / 1024) + L" KB" : to_wstring(d->chars) + L" 字符";
                region(split, end, 0, info, true);
            }
        }
        BitBlt(dest, 0, y, width, bottom, dc, 0, top, SRCCOPY);
    }
    SelectObject(dc, ob);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
} // namespace lp
