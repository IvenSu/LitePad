// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
namespace lp {
string App::text(sptr_t from, sptr_t end) const {
    if (end < 0)
        end = length();
    if (end <= from)
        return {};
    string s(size_t(end - from) + 1, 0);
    Sci_TextRangeFull tr{{from, end}, s.data()};
    auto got = sci(SCI_GETTEXTRANGEFULL, 0, reinterpret_cast<LPARAM>(&tr));
    s.resize(size_t(std::max<sptr_t>(0, got)));
    return s;
}
static bool showLinkHand(POINT point) {
    if (!app.cfg.links || app.busy || GetCapture())
        return false;
    auto position = app.sci(SCI_POSITIONFROMPOINTCLOSE, point.x, point.y);
    if (position < 0 || !app.sci(SCI_INDICATORVALUEAT, urlIndicator, position))
        return false;
    SetCursor(LoadCursorW(nullptr, IDC_HAND));
    return true;
}
static LRESULT CALLBACK editorProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_DROPFILES)
        return SendMessageW(GetParent(h), m, w, l);
    if (m == msgLinkCursor) {
        // A modifier can change while the mouse stays still. Only refresh the editor under the pointer.
        POINT point{};
        RECT client{};
        if (!GetCapture() && GetCursorPos(&point) && WindowFromPoint(point) == h && ScreenToClient(h, &point) &&
            GetClientRect(h, &client) && inside(client, point))
            SendMessageW(h, WM_SETCURSOR, reinterpret_cast<WPARAM>(h), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        return 0;
    }
    if (m == WM_SETCURSOR && LOWORD(l) == HTCLIENT && down(VK_CONTROL)) {
        POINT point{};
        if (GetCursorPos(&point) && ScreenToClient(h, &point) && showLinkHand(point))
            return TRUE;
    }
    if (m == WM_CONTEXTMENU) {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (pt.x == -1 && pt.y == -1) {
            auto pos = app.sci(SCI_GETCURRENTPOS);
            pt = {LONG(app.sci(SCI_POINTXFROMPOSITION, 0, pos)),
                  LONG(app.sci(SCI_POINTYFROMPOSITION, 0, pos)) + app.px(18)};
            ClientToScreen(h, &pt);
        }
        app.popup(MenuEdit, pt, true);
        return 0;
    }
    if (m == WM_NCDESTROY)
        RemoveWindowSubclass(h, editorProc, 1);
    auto result = DefSubclassProc(h, m, w, l);
    // Scintilla picks its own cursor during WM_MOUSEMOVE, after Windows sends WM_SETCURSOR.
    if (m == WM_MOUSEMOVE && (w & MK_CONTROL))
        showLinkHand({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
    return result;
}
void App::rendering() {
    const int mode = cfg.directWrite ? SC_TECHNOLOGY_DIRECTWRITE : SC_TECHNOLOGY_DEFAULT;
    if (sci(SCI_GETTECHNOLOGY) != mode)
        sci(SCI_SETTECHNOLOGY, mode);
    sci(SCI_SETFONTQUALITY, SC_EFF_QUALITY_LCD_OPTIMIZED);
}
void App::initEditor() {
    SetWindowSubclass(edit, editorProc, 1, 0);

    rendering();
    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    sci(SCI_SETIMEINTERACTION, SC_IME_INLINE);
    sci(SCI_SETSCROLLWIDTH, 1);
    sci(SCI_SETSCROLLWIDTHTRACKING, 1);
    sci(SCI_SETLAYOUTCACHE, SC_CACHE_PAGE);
    sci(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    sci(SCI_SETMARGINWIDTHN, 1, 0);
    sci(SCI_SETMARGINTYPEN, 2, SC_MARGIN_SYMBOL);
    sci(SCI_SETMARGINMASKN, 2, SC_MASK_FOLDERS);
    sci(SCI_SETMARGINSENSITIVEN, 2, 1);
    sci(SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_SHOW | SC_AUTOMATICFOLD_CLICK | SC_AUTOMATICFOLD_CHANGE);
    sci(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT | SC_MOD_CONTAINER);
    sci(SCI_SETMULTIPLESELECTION, 0);
    sci(SCI_SETPASTECONVERTENDINGS, 0);
    sci(SCI_SETMOUSEDWELLTIME, 350);
}
void App::saveView() {
    auto d = current();
    if (!d)
        return;
    d->pos = sci(SCI_GETCURRENTPOS);
    d->anchor = sci(SCI_GETANCHOR);
    d->first = sci(SCI_GETFIRSTVISIBLELINE);
    d->x = sci(SCI_GETXOFFSET);
    d->folds.clear();
    if (!d->large && d->lang != Plain) {
        for (auto i = sci(SCI_CONTRACTEDFOLDNEXT, 0); i >= 0; i = sci(SCI_CONTRACTEDFOLDNEXT, i + 1))
            d->folds.push_back(i);
    }
}
void App::margins() {
    auto d = current();
    if (!d)
        return;
    auto count = std::max<sptr_t>(100, sci(SCI_GETLINECOUNT));
    string digits(std::to_string(count).size(), '9');
    int target = cfg.numbers ? int(str(SCI_TEXTWIDTH, STYLE_LINENUMBER, digits.c_str())) + px(12) : 0;
    if (sci(SCI_GETMARGINWIDTHN, 0) != target)
        sci(SCI_SETMARGINWIDTHN, 0, target);
    int fold = d->lang != Plain && !d->large ? px(16) : 0;
    if (sci(SCI_GETMARGINWIDTHN, 2) != fold)
        sci(SCI_SETMARGINWIDTHN, 2, fold);
}
void App::attach(int index, bool fresh) {
    if (index < 0 || index >= int(tabs.size()) || (index == active && !fresh))
        return;
    if (index != active)
        saveView();
    switching = true;
    active = index;
    auto d = current();
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    // Reuse the empty document Scintilla creates for the first tab.
    if (d->doc || !initializing || tabs.size() != 1)
        sci(SCI_SETDOCPOINTER, 0, d->doc);
    if (!d->doc) {
        d->doc = sci(SCI_GETDOCPOINTER);
        sci(SCI_ADDREFDOCUMENT, 0, d->doc);
    }
    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    sci(SCI_SETEOLMODE, d->fmt.eol);
    sci(SCI_SETUNDOCOLLECTION, 1);
    if (fresh) {
        sci(SCI_EMPTYUNDOBUFFER);
        sci(SCI_SETSAVEPOINT);
        setupLexer();
    }
    sci(SCI_SETREADONLY, d->readonly);
    style();
    if (fresh && d->note)
        paintNoteStyles(0, length());
    for (auto line : d->folds)
        if (line < sci(SCI_GETLINECOUNT))
            sci(SCI_FOLDLINE, line, SC_FOLDACTION_CONTRACT);
    sci(SCI_SETSEL, std::min(d->anchor, length()), std::min(d->pos, length()));
    sci(SCI_SETFIRSTVISIBLELINE, d->first);
    sci(SCI_SETXOFFSET, d->x);
    sci(SCI_SETSCROLLWIDTH, std::max(1, width - px(100)));
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(edit, nullptr, FALSE);
    switching = false;
    search.lastEmpty = -1;
    linkPressed = -1;
    if (d->needsStats)
        SetTimer(win, TStats, 220, nullptr);
    if (!initializing && !closing)
        SetTimer(win, TExternal, 250, nullptr);
    SetTimer(win, TLinks, 65, nullptr);
    title();
    invalidate();
    mark();
    if (GetActiveWindow() == win)
        SetFocus(edit);
}
void App::addTab(std::unique_ptr<Tab> d) {
    tabs.push_back(std::move(d));
    attach(int(tabs.size() - 1), true);
}
void App::blank(const wstring& path) {
    auto d = std::make_unique<Tab>();
    d->path = path;
    d->name = L"无标题 " + to_wstring(++serial);
    d->lang = detectLanguage(path, {});
    d->unsaved = !path.empty();
    addTab(std::move(d));
}
void App::removeTab(int idx) {
    if (idx < 0 || idx >= int(tabs.size()))
        return;
    auto old = tabs[idx]->doc;
    bool selected = idx == active;
    if (selected)
        active = -1;
    else if (idx < active)
        --active;
    tabs.erase(tabs.begin() + idx);
    if (selected && !tabs.empty())
        attach(std::min(idx, int(tabs.size()) - 1));
    sci(SCI_RELEASEDOCUMENT, 0, old);
    if (tabs.empty() && !closing) {
        if (cfg.exitLast) {
            PostMessageW(win, WM_CLOSE, 0, 0);
        } else
            blank();
    }
    mark();
    invalidate();
}
bool App::closeTab(int idx) {
    if (idx < 0 || idx >= int(tabs.size()))
        return false;
    if (tabs[idx]->changed()) {
        attach(idx);
        if (!maybeSave())
            return false;
    }
    removeDraft(*tabs[idx]);
    removeTab(idx);
    if (!separate && cfg.restore)
        snapshot();
    return true;
}
void App::setLanguage(Lang lang, const Ini* state) {
    auto d = current();
    if (!d || lang == d->lang)
        return;
    if (d->large && lang != Plain) {
        if (ask(L"启用高亮会增加内存占用，并重建此标签的撤销记录。继续吗？",
                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            return;
        auto data = text();
        saveView();
        auto old = d->doc;
        d->unsaved = d->changed();
        d->dirty = false;
        switching = true;
        sci(SCI_SETDOCPOINTER, 0, 0);
        sci(SCI_SETCODEPAGE, SC_CP_UTF8);
        d->doc = sci(SCI_GETDOCPOINTER);
        sci(SCI_ADDREFDOCUMENT, 0, d->doc);
        sci(SCI_SETUNDOCOLLECTION, 0);
        str(SCI_ADDTEXT, data.size(), data.data());
        sci(SCI_RELEASEDOCUMENT, 0, old);
        d->large = false;
        d->lang = lang;
        attach(active, true);
        mark(true);
        return;
    }
    if (lang == Plain && d->lang != Plain && !d->note && !d->changed()) {
        // Read saved styles when a document initially opened with a lexer is switched to plain text.
        auto content = text();
        loadNote(*d, content, state);
    }
    d->lang = lang;
    d->folds.clear();
    sci(SCI_FOLDALL, SC_FOLDACTION_EXPAND);
    setupLexer();
    style();
    if (d->note)
        paintNoteStyles(0, length());
    mark();
    invalidate();
}
void App::scanLinks() {
    auto d = current();
    if (!d || busy || !cfg.links)
        return;
    auto first = sci(SCI_GETFIRSTVISIBLELINE);
    auto start = sci(SCI_POSITIONFROMLINE, std::max<sptr_t>(0, sci(SCI_DOCLINEFROMVISIBLE, first) - 5));
    auto last = sci(SCI_DOCLINEFROMVISIBLE, first + sci(SCI_LINESONSCREEN) + 1);
    auto end = last < 0 ? length() : sci(SCI_POSITIONFROMLINE, last + 6);
    if (end < 0)
        end = length();
    auto limit = d->large ? 8192 : 262144;
    if (end - start > limit) {
        auto visible = sci(SCI_POSITIONFROMPOINT, px(75), px(3));
        start = std::max(start, visible - 512);
        end = std::min(end, start + limit);
    }
    if (start < 0 || end <= start)
        return;
    auto slice = text(start, end);
    sci(SCI_SETINDICATORCURRENT, urlIndicator);
    sci(SCI_INDICATORCLEARRANGE, start, end - start);
    for (auto u : links(slice)) {
        if ((u.end == slice.size() && end < length()) ||
            (u.start == 0 && start > 0 && sci(SCI_GETCHARAT, start - 1) > 32))
            continue;
        sci(SCI_INDICATORFILLRANGE, start + u.start, u.end - u.start);
    }
    if (down(VK_CONTROL))
        SendMessageW(edit, msgLinkCursor, 0, 0);
}
void App::openLink(sptr_t pos) {
    if (!cfg.links || pos < 0 || !sci(SCI_INDICATORVALUEAT, urlIndicator, pos))
        return;
    auto a = sci(SCI_INDICATORSTART, urlIndicator, pos), b = sci(SCI_INDICATOREND, urlIndicator, pos);
    if (b <= a || b - a > 8192)
        return;
    auto url = safeLink(text(a, b));
    ShellScope shell;
    if (!url.empty() && reinterpret_cast<INT_PTR>(
                            ShellExecuteW(win, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        notify(L"无法打开链接，请检查默认浏览器或邮件应用。");
}
void App::matchBrace() {
    auto d = current();
    if (!d || d->large)
        return;
    auto pos = sci(SCI_GETCURRENTPOS);
    auto bracket = [&](sptr_t at) {
        int c = int(sci(SCI_GETCHARAT, at));
        return c > 0 && c < 128 && strchr("()[]{}", c);
    };
    if (pos && bracket(pos - 1))
        --pos;
    else if (!bracket(pos)) {
        sci(SCI_BRACEHIGHLIGHT, -1, -1);
        return;
    }
    auto other = sci(SCI_BRACEMATCH, pos);
    if (other < 0)
        sci(SCI_BRACEBADLIGHT, pos);
    else
        sci(SCI_BRACEHIGHLIGHT, pos, other);
}
void App::stats() {
    auto d = current();
    if (!d || d->large || !d->needsStats)
        return;
    if (length() <= 2 * 1024 * 1024) {
        auto s = text();
        bool large = false;
        Format f = d->fmt;
        inspectLines(s, f, large, cfg.limits.line);
        d->fmt.mixed = f.mixed;
        if (!f.mixed && sci(SCI_GETLINECOUNT) > 1) {
            d->fmt.eol = f.eol;
            sci(SCI_SETEOLMODE, f.eol);
        }
    }
    d->needsStats = false;
    invalidate(true);
}
void App::onEditor(SCNotification& n) {
    auto d = current();
    if (!d || switching || busy)
        return;
    switch (n.nmhdr.code) {
    case SCN_MODIFIED:
        if (d->note)
            noteModified(*d, n);
        if (n.modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) {
            if (!d->large) {
                // Count UTF-8 leading bytes in the change, not in the entire buffer after every keystroke.
                if (n.text && n.length > 0) {
                    string_view delta(n.text, size_t(n.length));
                    const i64 chars = countUtf8(delta);
                    d->chars += (n.modificationType & SC_MOD_INSERTTEXT) ? chars : -chars;
                    if (n.linesAdded || delta.find_first_of("\r\n") != string_view::npos)
                        d->needsStats = true;
                } else {
                    d->chars = sci(SCI_COUNTCHARACTERS, 0, length());
                    d->needsStats = true;
                }
                if (d->needsStats)
                    SetTimer(win, TStats, 180, nullptr);
            }
            if (cfg.links)
                SetTimer(win, TLinks, 75, nullptr);
            if (n.linesAdded)
                margins();
            mark(true);
        }
        break;
    case SCN_SAVEPOINTLEFT:
    case SCN_SAVEPOINTREACHED:
        d->dirty = n.nmhdr.code == SCN_SAVEPOINTLEFT;
        title();
        invalidate();
        mark(true);
        break;
    case SCN_UPDATEUI:
        if (cfg.links && (n.updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL)))
            SetTimer(win, TLinks, 75, nullptr);
        if (n.updated & (SC_UPDATE_SELECTION | SC_UPDATE_CONTENT)) {
            matchBrace();
            invalidate(!cfg.toolbar);
        }
        break;
    case SCN_CHARADDED:
        if (cfg.indent && !d->large && (n.ch == '\n' || (n.ch == '\r' && d->fmt.eol == SC_EOL_CR))) {
            auto line = sci(SCI_LINEFROMPOSITION, sci(SCI_GETCURRENTPOS));
            if (line > 0) {
                auto columns = sci(SCI_GETLINEINDENTATION, line - 1);
                if (columns > 0 && columns <= 8192) {
                    sci(SCI_SETLINEINDENTATION, line, columns);
                    sci(SCI_GOTOPOS, sci(SCI_GETLINEINDENTPOSITION, line));
                }
            }
        }
        break;
    case SCN_ZOOM:
        cfg.zoom = int(sci(SCI_GETZOOM));
        margins();
        configChanged = true;
        invalidate(true);
        break;
    case SCN_INDICATORCLICK:
        linkPressed = n.modifiers & SCMOD_CTRL ? n.position : -1;
        break;
    case SCN_INDICATORRELEASE:
        if (linkPressed == n.position && down(VK_CONTROL))
            openLink(n.position);
        linkPressed = -1;
        break;
    }
}
} // namespace lp
