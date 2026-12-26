// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <shlobj.h>
#include <cstdio>
#include <chrono>
#include <cstdlib>
using namespace lp;
namespace lp {
bool drawCheckedMenu(HMENU, HDC, int, int&);
}
using Clock = std::chrono::steady_clock;
static int checks = 0;
static void check(bool cond, const char* what) {
    ++checks;
    if (!cond) {
        printf("FAILED #%d %s  (Windows %lu)\n", checks, what, GetLastError());
        fflush(stdout);
        exit(3);
    }
}
static void stage(const char* s) {
    printf("PASS %s (%d assertions)\n", s, checks);
    fflush(stdout);
}
static void render(const wstring& path, int w, int h, const std::function<void(HDC)>& draw) {

    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    HDC dc = CreateCompatibleDC(nullptr);
    void* bits = nullptr;
    auto img = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    auto old = SelectObject(dc, img);
    draw(dc);
    GdiFlush();

    BITMAPFILEHEADER fh{0x4d42, DWORD(54 + w * h * 4), 0, 0, 54};
    string bytes(reinterpret_cast<const char*>(&fh), sizeof(fh));
    bytes.append(reinterpret_cast<const char*>(&info.bmiHeader), sizeof(BITMAPINFOHEADER));
    bytes.append(static_cast<const char*>(bits), size_t(w) * h * 4);
    check(!writeSafe(path, bytes), "write rendered client area");
    SelectObject(dc, old);
    DeleteObject(img);
    DeleteDC(dc);
}
static void capture(const wstring& path) {
    render(path, app.width, app.height, [](HDC dc) {
        app.paint(dc);
        auto technology = app.sci(SCI_GETTECHNOLOGY);
        if (technology == SC_TECHNOLOGY_DIRECTWRITE)
            app.sci(SCI_SETTECHNOLOGY, SC_TECHNOLOGY_DIRECTWRITEDC);
        int saved = SaveDC(dc);
        SetViewportOrgEx(dc, 0, app.top, nullptr);
        IntersectClipRect(dc, 0, 0, app.width, app.height - app.top - app.bottom);
        SendMessageW(app.edit, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        RestoreDC(dc, saved);
        if (app.sci(SCI_GETTECHNOLOGY) != technology)
            app.sci(SCI_SETTECHNOLOGY, technology);
    });
}
static void capturePanel(HWND dlg, const wstring& path) {
    RECT r{};
    GetClientRect(dlg, &r);
    render(path, r.right, r.bottom, [&](HDC dc) {
        SendMessageW(dlg, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        vector<RECT> controls;
        for (auto child = GetWindow(dlg, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
                continue;
            RECT box{};
            GetWindowRect(child, &box);
            MapWindowPoints(HWND_DESKTOP, dlg, reinterpret_cast<POINT*>(&box), 2);
            check(box.top >= 0 && box.left >= 0 && box.right <= r.right && box.bottom <= r.bottom,
                  "panel control within client area");
            RECT overlap{};
            check(std::none_of(controls.begin(), controls.end(),
                               [&](const RECT& prev) { return IntersectRect(&overlap, &prev, &box); }),
                  "no overlapping controls");
            controls.push_back(box);
            int saved = SaveDC(dc);
            IntersectClipRect(dc, box.left, box.top, box.right, box.bottom);
            SetViewportOrgEx(dc, box.left, box.top, nullptr);
            SendMessageW(child, WM_PRINT, reinterpret_cast<WPARAM>(dc),
                         PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND);
            RestoreDC(dc, saved);
        }
    });
}
static LRESULT CALLBACK observeCursorRefresh(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR,
                                             DWORD_PTR counter) {
    if (message == msgLinkCursor)
        ++*reinterpret_cast<unsigned*>(counter);
    return DefSubclassProc(window, message, wp, lp);
}
static void checkLinkCursor(App& a) {
    auto caretCursor = LoadCursorW(nullptr, IDC_IBEAM);
    auto handCursor = LoadCursorW(nullptr, IDC_HAND);
    check(caretCursor && handCursor, "load system link cursors");
    auto oldCursor = SetCursor(caretCursor);
    const auto y = a.sci(SCI_TEXTHEIGHT, 0) / 2;
    auto point = [&](int byte) { return MAKELPARAM(a.sci(SCI_POINTXFROMPOSITION, 0, byte), y); };
    auto move = [&](int byte, WPARAM state) { SendMessageW(a.edit, WM_MOUSEMOVE, state, point(byte)); };
    move(5, MK_CONTROL);
    check(GetCursor() == handCursor, "Ctrl hover stays hand after Scintilla processes movement");
    move(7, 0);
    check(GetCursor() == caretCursor, "standard text cursor when Ctrl is absent");
    move(6, MK_CONTROL);
    check(GetCursor() == handCursor, "return to hand on the link");
    move(27, MK_CONTROL);
    check(GetCursor() != handCursor, "ordinary text keeps the native cursor");
    a.cfg.links = false;
    move(5, MK_CONTROL);
    check(GetCursor() != handCursor, "disabled link detection keeps the native cursor");
    a.cfg.links = true;
    SetCursor(oldCursor);

    unsigned refreshes = 0;
    check(SetWindowSubclass(a.edit, observeCursorRefresh, 2, reinterpret_cast<DWORD_PTR>(&refreshes)),
          "observe the editor's cursor refresh message");
    MSG key{a.edit, WM_KEYDOWN, VK_CONTROL};
    check(!a.shortcut(key) && refreshes == 1, "pressing Ctrl requests immediate cursor refresh");
    key.message = WM_KEYUP;
    check(!a.shortcut(key) && refreshes == 2, "releasing Ctrl requests immediate cursor refresh");
    check(RemoveWindowSubclass(a.edit, observeCursorRefresh, 2), "restore editor subclass");
    stage("link cursor movement, modifier transitions and disabled link detection");
}
static void checkStreaming(const wstring& base) {
    const string lineEnds = string(15, 'a') + "\r\n" + string(14, 'b') + "\r\n" + string(21, 'c') + "\n尾\r";
    Format breaks;
    bool protectedLine = false;
    inspectLines(lineEnds, breaks, protectedLine, 21);
    check(breaks.eol == SC_EOL_CRLF && breaks.mixed && !protectedLine,
          "line scan pairs CRLF across 16-byte boundaries");
    inspectLines(lineEnds, breaks, protectedLine, 20);
    check(protectedLine, "line scan keeps the exact longest-line limit");

    constexpr size_t block = 1 << 20;
    Limits limits;
    limits.mb = 1;
    auto path = base + L"分块 UTF-8.log";
    string raw = "\xef\xbb\xbf";
    raw.resize(block - 1, 'a');
    raw += "\r\n";
    raw.resize(2 * block - 2, 'b');
    raw += "\xf0\x9f\x98\x80\r\n尾部\r";
    check(!writeSafe(path, raw), "write UTF-8 BOM log with split CRLF and code point");
    auto expected = readText(path, Auto, limits);
    Progress progress;
    string actual;
    size_t delivered = 0;
    auto receive = [&](size_t bytes, string_view chunk) {
        ++delivered;
        if (bytes != raw.size() - 3 || chunk.size() > block + 3)
            return false;
        actual += chunk;
        return true;
    };
    auto result = readLargeUtf8(path, Auto, limits, progress, receive);
    check(result && result->error.empty() && result->large && result->text.empty() && delivered > 1,
          "protected UTF-8 streams multiple chunks");
    check(actual == expected.text && progress.percent == 100, "streaming preserves bytes across boundaries");
    check(result->format.enc == UTF8BOM && result->format.bom && result->format.eol == 0 &&
              result->format.mixed && result->stamp == expected.stamp && !result->binary,
          "streaming preserves BOM, mixed EOL and timestamp");

    string legacy(block + 20, 'a');
    legacy += "\xd6\xd0\r\n";
    check(!writeSafe(path, legacy), "write legacy text with early ASCII and late GB18030");
    delivered = 0;
    check(!readLargeUtf8(path, Auto, limits, progress,
                         [&](size_t, string_view) {
                             ++delivered;
                             return true;
                         }) &&
              delivered == 1,
          "late non-UTF-8 requests fallback even after a partial stream");
    expected = readText(path, Auto, limits);
    check(expected.format.enc == GB18030 && expected.text.ends_with("中\r\n"), "legacy fallback is lossless");
    auto invalid = readLargeUtf8(path, UTF8, limits, progress, [](size_t, string_view) { return true; });
    check(invalid && !invalid->error.empty(), "forced UTF-8 rejects invalid data");
    progress.cancel = true;
    auto canceled = readLargeUtf8(path, Auto, limits, progress, [](size_t, string_view) { return true; });
    check(canceled && canceled->error == L"已取消", "streaming honors cancellation");
    stage("protected UTF-8 streaming, boundary handling, fallback and cancellation");
}
static void samples(const wstring& base) {
    auto file = base + L"混合 换行.txt";
    string source = "id=01\r\n中文测试 😀\nlast\r";
    for (auto enc : {UTF8, UTF8BOM, UTF16LE, UTF16BE, GB18030}) {
        for (bool bom : {false, true}) {
            if ((enc == UTF8 && bom) || (enc == UTF8BOM && !bom) || (enc == GB18030 && bom))
                continue;
            string bytes;
            check(encode(source, {enc, bom}, bytes), "encode mixed text");
            check(!writeSafe(file, bytes), "safe write");
            auto result = readText(file);
            check(result.error.empty() && result.text == source, "UTF and Chinese round trip");
            check(result.format.enc == enc && result.format.bom == bom && result.format.mixed,
                  "preserve BOM and mixed line endings");
            string encoded;
            check(encode(result.text, result.format, encoded) && encoded == bytes, "byte-for-byte save");
        }
    }
    auto hl = base + L"硬链接.txt";
    check(!!CreateHardLinkW(hl.c_str(), file.c_str(), nullptr), "create check hard link");
    check(!writeSafe(hl, "linked") && readText(file).text == "linked", "write through hard link");
    string late((1 << 20) + 20, 'a');
    late += "\xd6\xd0\xce\xc4";
    check(!writeSafe(file, late), "late GBK sample");
    auto lg = readText(file);
    check(lg.text.ends_with("中文") && lg.format.enc == GB18030 && lg.large, "late GBK and long line");
    string chunk((1 << 20) - 1, 'z');
    chunk += "😄中文";
    check(validUtf8(chunk), "UTF-8 sequences across chunk boundary");
    check(!validUtf8("\xf0\x9f\x99"), "incomplete UTF-8");
    check(!writeSafe(file, string(512, '\0')) && readText(file).binary, "binary NUL guard");
    auto sparse = base + L"上限样本.bin";
    Handle huge(CreateFileW(sparse.c_str(), GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr));
    LARGE_INTEGER offset{};
    offset.QuadPart = maxFile + 1;
    check(huge && SetFilePointerEx(huge.h, offset, nullptr, FILE_BEGIN) && SetEndOfFile(huge.h),
          "size limit sample");
    check(readText(sparse).error.find(L"1 GB") != wstring::npos, "reject over 1 GiB without loading");
    huge.close();
    stage("UTF-8, UTF-16 LE/BE with and without BOM, GB18030, links, long lines and 1 GiB guard");
    auto url = "https://en.wikipedia.org/wiki/C_(programming_language)";
    auto urls = links(string("参考 (") + url + "), www.example.org! mailto:user@example.net。file:///a");
    check(urls.size() == 3 && urls[0].end - urls[0].start == strlen(url),
          "URL punctuation and balanced parentheses");
    check(safeLink(url) == wide(url) && safeLink("www.example.org") == L"https://www.example.org",
          "URL allowlist");
    for (auto bad : {"file:///c:/test.exe", "javascript:alert(1)", "C:\\a.exe", "mailto:bad%0d%0a@a.test",
                     "shell:Run", "https://a/b c", "custom://www.bad.test"})
        check(safeLink(bad).empty(), "unsafe link blocked");
    check(detectLanguage(L"tool", "#!/usr/bin/env python3\n") == Python &&
              detectLanguage(L"task", "#!/bin/bash") == lp::Shell,
          "Shebang");
    for (int i = 1; i < LangCount; ++i) {
        auto lex = createLexer(languages[i].lexer);
        check(lex, "all languages create a lexer");
        lex->Release();
        auto ext = wstring(languages[i].extensions);
        ext = ext.substr(0, ext.find(L' '));
        check(detectLanguage(L"sample." + ext, {}) == i, "extension mapping");
    }
    auto parse = [](const wchar_t* raw) {
        int n;
        auto v = CommandLineToArgvW(raw, &n);
        bool separate = false;
        auto r = parseArgs(n, v, separate);
        LocalFree(v);
        return r;
    };
    auto args = parse(L"LitePad.exe /A \"my file.txt\"");
    check(args.size() == 1 && leaf(args[0].path) == L"my file.txt" && args[0].encoding == ANSI,
          "ANSI argument and quoted filename");
    args = parse(L"LitePad.exe /W \"a b.txt\" \"c d.txt\"");
    check(args.size() == 2 && leaf(args[1].path) == L"c d.txt" && args[1].encoding == UTF16LE,
          "quoted argument list");
    args = parse(L"LitePad.exe \"中文  路径.txt\"");
    check(args.size() == 1 && leaf(args[0].path) == L"中文  路径.txt", "preserve spaces in quoted path");
    stage("lexer catalogue, extensions, Shebang, URL safety and command-line parsing");

    const auto prefs = base + L"工具栏.ini";
    auto readTools = [&](int mask, bool show) {
        Ini ini;
        ini.put(L"Editor", L"ToolbarButtons", mask);
        ini.put(L"Editor", L"Toolbar", show);
        check(ini.write(prefs), "write previous toolbar configuration");
        App migrated;
        migrated.config = prefs;
        migrated.readConfig();
        return migrated.cfg;
    };
    check(readTools(255, true).tools == allTools, "previous defaults include the new time button");
    auto custom = readTools(253, false);
    check(!custom.toolbar && custom.tools == (allTools & ~2), "retain hidden toolbar and customized buttons");
    check(readTools(0, false).tools == 0, "empty selection remains hidden");
    stage("migration from the eight-button toolbar");
}
static void checkTimeTool(App& a, const wstring& base) {
    render(base + L"工具栏.bmp", a.width, a.top, [&](HDC dc) { a.paint(dc); });
    const auto hit =
        std::find_if(a.hits.begin(), a.hits.end(), [](const Hit& h) { return h.cmd == InsertTime; });
    check(hit != a.hits.end(), "clock button is present");
    auto r = hit->rect;
    LPARAM point = MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    auto click = [&]() {
        SendMessageW(a.win, WM_LBUTTONDOWN, MK_LBUTTON, point);
        SendMessageW(a.win, WM_LBUTTONUP, 0, point);
    };
    auto stamp = []() {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        char value[32]{};
        std::snprintf(value, sizeof(value), "%02d:%02d %04d/%02d/%02d", t.wHour, t.wMinute, t.wYear, t.wMonth,
                      t.wDay);
        return string(value);
    };
    a.str(SCI_SETTEXT, 0, "prefix suffix");
    a.sci(SCI_SETSEL, 7, 7);
    auto before = stamp();
    click();
    check(a.text() == "prefix " + before + "suffix" || a.text() == "prefix " + stamp() + "suffix",
          "click inserts local time at caret");
    a.sci(SCI_UNDO);
    check(a.text() == "prefix suffix", "one undo removes timestamp");
    a.sci(SCI_SETSEL, 7, 13);
    before = stamp();
    click();
    check(a.text() == "prefix " + before || a.text() == "prefix " + stamp(), "time replaces selection");
    a.sci(SCI_UNDO);
    check(a.text() == "prefix suffix", "undo restores selection text");
    a.current()->readonly = true;
    check(!a.toolEnabled(InsertTime), "clock disabled for read-only documents");
    click();
    a.command(InsertTime);
    check(a.text() == "prefix suffix", "button and keyboard command honor read-only state");
    a.current()->readonly = false;
    a.sci(SCI_CLEARALL);
    a.sci(SCI_EMPTYUNDOBUFFER);
    a.sci(SCI_SETSAVEPOINT);

    auto settings = a.menu(MenuSettings);
    HMENU integration = nullptr;
    for (int i = 0; i < GetMenuItemCount(settings); ++i) {
        auto sub = GetSubMenu(settings, i);
        if (sub && GetMenuState(sub, DefaultApps, MF_BYCOMMAND) != UINT(-1))
            integration = sub;
    }
    check(integration && GetMenuItemCount(integration) == 2, "only association and default-app actions remain");
    auto action = GetMenuItemID(integration, 0);
    check((action == RegisterApp || action == UnregisterApp) && GetMenuItemID(integration, 1) == DefaultApps,
          "Open With registration and Windows default-app entry");
    DestroyMenu(settings);
    stage("toolbar time insertion, undo, read-only state and Windows integration menu");
}
static void checkNoteFormatting(App& a, const wstring& base) {
    const auto path = base + L"样式笔记.txt";
    const string content = "Project notes\r\nImportant details\r\n下一步\r\n任务一\r\n任务二\r\n";
    check(!writeSafe(path, content) && a.open({path}), "open plain text note");
    const auto oldGap = a.cfg.lineSpacing;
    a.cfg.lineSpacing = 5;
    a.style();
    const auto tight = a.sci(SCI_TEXTHEIGHT, 0);
    a.cfg.lineSpacing = defaultLineSpacing;
    a.style();
    check(a.sci(SCI_TEXTHEIGHT, 0) == tight + a.px(defaultLineSpacing) - a.px(5),
          "default spacing adds four scaled pixels to each line");
    check(a.saveConfig(), "save line spacing");
    App configReader;
    configReader.config = a.config;
    configReader.readConfig();
    check(configReader.cfg.lineSpacing == defaultLineSpacing, "persist the line spacing preference");

    a.sci(SCI_SETSEL, 0, 0);
    a.command(NoteHeading1);
    auto style = a.sci(SCI_GETSTYLEAT, 2);
    check(a.sci(SCI_STYLEGETBOLD, style) && a.sci(SCI_STYLEGETSIZE, style) > a.cfg.point,
          "heading uses a larger bold font");
    check(a.current()->changed() && a.text() == content,
          "heading marks document modified without changing bytes");
    a.sci(SCI_UNDO);
    check(!a.current()->changed() && a.sci(SCI_GETSTYLEAT, 1) == 0, "undo heading and restore save point");
    a.sci(SCI_REDO);
    check(a.sci(SCI_GETSTYLEAT, 1) == style, "redo heading");
    const auto line = a.sci(SCI_POSITIONFROMLINE, 1);
    const auto thirdLine = a.sci(SCI_POSITIONFROMLINE, 2);
    a.sci(SCI_SETSEL, line, line);
    a.command(NoteHeading2);
    const auto secondStyle = a.sci(SCI_GETSTYLEAT, line);
    a.sci(SCI_SETSEL, thirdLine, thirdLine);
    a.command(NoteHeading3);
    const auto thirdStyle = a.sci(SCI_GETSTYLEAT, thirdLine);
    check(a.sci(SCI_STYLEGETSIZE, style) > a.sci(SCI_STYLEGETSIZE, secondStyle) &&
              a.sci(SCI_STYLEGETSIZE, secondStyle) > a.sci(SCI_STYLEGETSIZE, thirdStyle) &&
              a.sci(SCI_STYLEGETSIZE, thirdStyle) > a.cfg.point && a.sci(SCI_STYLEGETBOLD, secondStyle) &&
              a.sci(SCI_STYLEGETBOLD, thirdStyle),
          "heading levels have distinct font sizes and bold text");
    check(a.text() == content && a.noteHeadingLevel() == 3, "headings change appearance only");
    auto menu = a.menu(NoteHeading);
    check(GetMenuItemCount(menu) == 5 && GetMenuItemID(menu, 0) == NoteHeading1 &&
              GetMenuItemID(menu, 1) == NoteHeading2 && GetMenuItemID(menu, 2) == NoteHeading3 &&
              GetMenuItemID(menu, 4) == NoteBody &&
              (GetMenuState(menu, NoteHeading3, MF_BYCOMMAND) & MF_CHECKED),
          "heading menu exposes levels and checks the current level");
    DestroyMenu(menu);
    auto actionCount = a.sci(SCI_GETUNDOACTIONS);
    a.command(NoteHeading3);
    check(a.sci(SCI_GETUNDOACTIONS) == actionCount, "reselecting a heading level keeps it active");
    a.sci(SCI_SETSEL, 0, thirdLine);
    check(a.noteHeadingLevel() == -1, "mixed heading selection has no single level");
    a.sci(SCI_SETSEL, line, line + 9);
    a.command(NoteBold);
    a.sci(SCI_SETSEL, line + 4, line + 17);
    a.command(NoteItalic);
    check(a.sci(SCI_STYLEGETBOLD, a.sci(SCI_GETSTYLEAT, line + 1)) &&
              a.sci(SCI_STYLEGETITALIC, a.sci(SCI_GETSTYLEAT, line + 6)) &&
              a.sci(SCI_STYLEGETBOLD, a.sci(SCI_GETSTYLEAT, line + 6)),
          "bold and italic overlap independently");
    const auto combined = a.sci(SCI_GETSTYLEAT, line + 6);
    a.command(NoteBody);
    auto body = a.sci(SCI_GETSTYLEAT, line + 6);
    check(a.noteHeadingLevel() == 0 && a.sci(SCI_STYLEGETSIZE, body) == a.cfg.point &&
              a.sci(SCI_STYLEGETBOLD, body) && a.sci(SCI_STYLEGETITALIC, body) && a.text() == content,
          "restore body clears the heading and retains explicit character styling");
    a.sci(SCI_UNDO);
    check(a.noteHeadingLevel() == 2 && a.sci(SCI_GETSTYLEAT, line + 6) == combined, "undo restore body");
    a.sci(SCI_REDO);
    check(a.noteHeadingLevel() == 0, "redo restore body");
    a.sci(SCI_UNDO);
    a.sci(SCI_DELETERANGE, line + 4, 5);
    a.sci(SCI_UNDO);
    check(a.text() == content && a.sci(SCI_GETSTYLEAT, line + 6) == combined,
          "undo deletion restores the deleted styling");
    a.sci(SCI_REDO);
    a.sci(SCI_UNDO);
    check(a.text() == content && a.sci(SCI_GETSTYLEAT, line + 6) == combined,
          "text change redo does not desynchronize styles");
    const auto list = a.sci(SCI_POSITIONFROMLINE, 3);
    a.sci(SCI_SETSEL, list, a.length());
    a.command(NoteOrdered);
    check(a.text().ends_with("1. 任务一\r\n2. 任务二\r\n"), "numbered list generates literal numbering");
    a.command(NoteBullet);
    const string formatted = "Project notes\r\nImportant details\r\n下一步\r\n• 任务一\r\n• 任务二\r\n";
    check(a.text() == formatted, "switch to bullets using literal visible dots");
    a.sci(SCI_UNDO);
    check(a.text().ends_with("1. 任务一\r\n2. 任务二\r\n"), "one undo reverts the whole list conversion");
    a.sci(SCI_REDO);
    check(a.text() == formatted, "redo plain text bullet list");

    a.sci(SCI_SETSEL, line, line + 8);
    a.cfg.theme = 2;
    a.theme();
    a.notice.clear();
    a.layout();
    capture(base + L"文字样式与列表.bmp");
    auto headingMenu = a.menu(NoteHeading);
    render(base + L"标题级别菜单.bmp", a.px(210), 4 * a.px(33) + a.px(9), [&](HDC dc) {
        int actual = 0;
        check(drawCheckedMenu(headingMenu, dc, a.px(210), actual) && actual == 4 * a.px(33) + a.px(9),
              "render heading dropdown menu");
    });
    DestroyMenu(headingMenu);
    auto shown = [&](int id) {
        return std::any_of(a.hits.begin(), a.hits.end(), [id](const Hit& hit) { return hit.cmd == id; });
    };
    check(shown(NoteBold) && shown(NoteOrdered) && shown(NoteBullet),
          "plain-text note toolbar exposes format buttons");
    a.cfg.theme = 1;
    a.theme();
    render(base + L"格式工具栏浅色.bmp", a.width, a.top, [&](HDC dc) { a.paint(dc); });
    a.cfg.theme = 2;
    a.theme();
    a.command(ToolbarBase + 9);
    render(base + L"隐藏加粗按钮.bmp", a.width, a.top, [&](HDC dc) { a.paint(dc); });
    check(!shown(NoteBold) && shown(NoteOrdered), "show or hide note tools independently");
    a.command(ToolbarBase + 9);
    check(a.snapshot(), "snapshot styles together with the draft");
    Ini manifest;
    check(manifest.read(a.config), "read draft metadata from the shared INI");
    bool draftStyles = false;
    for (const auto& [group, fields] : manifest.data) {
        if (manifest.get(group, L"Path") != path)
            continue;
        auto recovered = decodeNoteSpans(manifest.get(group, L"NoteSpans"), formatted);
        draftStyles = recovered && !recovered->spans.empty() &&
                      manifest.get(group, L"NoteFingerprint") == noteFingerprint(formatted);
    }
    check(draftStyles, "draft spans correspond to the draft text");
    const auto key = L"Note." + noteFingerprint(utf8(lower(path)));
    check(a.save() && readText(path).text == formatted && manifest.read(a.config) &&
              manifest.get(key, L"Fingerprint") == noteFingerprint(formatted) &&
              !isFile(base + L"LitePad样式.ini"),
          "save clean TXT and its styles in the shared INI");
    check(a.saveConfig() && manifest.read(a.config) && !manifest.get(key, L"Spans").empty() &&
              manifest.number(L"Session.User", L"Count", 0) > 0,
          "saving preferences preserves document styles and session metadata");
    check(a.closeTab(a.active) && a.open({path}), "reopen styled note");
    check(a.text() == formatted && a.sci(SCI_GETSTYLEAT, 1) == style &&
              a.sci(SCI_GETSTYLEAT, line + 6) == combined && a.sci(SCI_GETSTYLEAT, thirdLine) == thirdStyle,
          "reopen restores all heading levels and inline styles");
    a.setLanguage(Python);
    check(!a.canFormatNote(), "code mode disables note controls");
    a.setLanguage(Plain);
    check(a.sci(SCI_GETSTYLEAT, 1) == style, "restore note styles when returning to plain text");
    check(a.closeTab(a.active), "close saved note");
    auto changed = formatted;
    changed.replace(0, 7, "Updated");
    check(!writeSafe(path, changed) && a.open({path}), "open externally edited plain text");
    check(!a.current()->note && a.sci(SCI_GETSTYLEAT, 1) == 0,
          "same-length external edit does not apply stale styles");
    check(a.closeTab(a.active), "close test file without changes");
    a.cfg.lineSpacing = oldGap;
    a.style();
    stage("line spacing, note formatting, plain TXT lists, undo, saved styles and draft metadata");
}
static void checkNoteEnter(App& a, const wstring& base) {
    auto enter = [&a] {
        MSG key{};
        key.hwnd = a.edit;
        key.message = WM_KEYDOWN;
        key.wParam = VK_RETURN;
        return a.shortcut(key);
    };
    auto endOfLine = [&a](sptr_t line) { a.sci(SCI_GOTOPOS, a.sci(SCI_GETLINEENDPOSITION, line)); };
    const auto numbered = base + L"有序列表回车.txt";
    const string items = "\t9. 第一项\r\n正文";
    check(!writeSafe(numbered, items) && a.open({numbered}), "open a numbered TXT list");
    endOfLine(0);
    check(enter() && a.text() == "\t9. 第一项\r\n\t10. \r\n正文",
          "numbered Enter keeps the indent and CRLF and increments across a digit boundary");
    a.sci(SCI_UNDO);
    check(a.text() == items, "one undo removes the new numbered item");
    a.sci(SCI_REDO);
    endOfLine(1);
    check(enter() && a.text() == "\t9. 第一项\r\n\t\r\n正文", "empty numbered Enter exits on the current line");
    check(!enter(), "ordinary line falls back to the editor's Enter");
    a.sci(SCI_UNDO);
    check(a.text() == "\t9. 第一项\r\n\t10. \r\n正文", "undo restores the exited list item");
    a.sci(SCI_REDO);
    check(a.save() && readText(numbered).text == "\t9. 第一项\r\n\t\r\n正文" && a.closeTab(a.active),
          "save continued numbering as literal TXT");

    const auto bullets = base + L"无序列表回车.txt";
    check(!writeSafe(bullets, "  • 甲乙\r正文") && a.open({bullets}), "open a CR-only bulleted TXT list");
    a.sci(SCI_GOTOPOS, string_view("  • 甲").size());
    check(enter() && a.text() == "  • 甲\r  • 乙\r正文", "bulleted Enter splits the item and retains CR");
    endOfLine(1);
    check(enter() && a.text() == "  • 甲\r  • 乙\r  • \r正文", "bulleted Enter appends another item");
    a.str(SCI_REPLACESEL, 0, " \t");
    check(enter() && a.text() == "  • 甲\r  • 乙\r  \r正文",
          "a whitespace-only bullet exits without adding a line");
    check(a.save() && readText(bullets).text == "  • 甲\r  • 乙\r  \r正文" && a.closeTab(a.active),
          "save the Unicode bullet and body as literal TXT");

    const auto headings = base + L"标题回车.txt";
    const string original = "Topic tail\nNext heading";
    check(!writeSafe(headings, original) && a.open({headings}), "open an LF plain text note");
    a.sci(SCI_GOTOPOS, 0);
    a.command(NoteHeading2);
    endOfLine(1);
    a.command(NoteHeading3);
    a.sci(SCI_GOTOPOS, 6);
    check(enter() && a.text() == "Topic \ntail\nNext heading" && a.noteHeadingLevel() == 0,
          "heading Enter splits into body text");
    check(a.sci(SCI_GETSTYLEAT, 0) == 8 && a.sci(SCI_GETSTYLEAT, a.sci(SCI_POSITIONFROMLINE, 2)) == 12,
          "Enter preserves both other heading lines");
    a.sci(SCI_UNDO);
    check(a.text() == original && a.sci(SCI_GETSTYLEAT, 7) == 8,
          "one undo restores the original heading text and style");
    a.sci(SCI_REDO);
    check(a.text() == "Topic \ntail\nNext heading" && a.sci(SCI_GETSTYLEAT, 7) == 0,
          "redo restores the split and its body style");
    endOfLine(2);
    check(enter() && a.noteHeadingLevel() == 0, "Enter after a heading at end of file starts an empty body");
    a.str(SCI_REPLACESEL, 0, "Body");
    check(a.noteHeadingLevel() == 0 && a.save() && readText(headings).text == "Topic \ntail\nNext heading\nBody" &&
              a.closeTab(a.active),
          "the typed body stays plain and the TXT contains no heading syntax");
    stage("Enter for list continuation, list exit and body after headings");
}
static void checkAbout(App& a, const wstring& base) {
    const int oldTheme = a.cfg.theme;
    for (int id : {IDR_GPL, IDR_NOTICES})
        check(FindResourceW(a.instance, MAKEINTRESOURCEW(id), RT_RCDATA) != nullptr, "embedded license resource");
    for (int theme : {1, 2}) {
        a.cfg.theme = theme;
        a.theme();
        auto about = CreateDialogParamW(a.instance, MAKEINTRESOURCEW(IDD_ABOUT), a.win, aboutProc, 0);
        check(about != nullptr, "create themed About panel");
        wchar_t text[256]{};
        GetDlgItemTextW(about, IDC_ABOUT_DETAILS, text, int(std::size(text)));
        check(wstring_view(text).find(L"作者 IvenSu") != wstring_view::npos &&
                  wstring_view(text).find(L"版本 1.4.0") != wstring_view::npos, "About shows the author and version");
        GetDlgItemTextW(about, IDC_ABOUT_COPYRIGHT, text, int(std::size(text)));
        check(wstring_view(text).find(L"GPL-3.0-only") != wstring_view::npos, "About shows the license identifier");
        GetDlgItemTextW(about, IDC_ABOUT_DEPENDENCIES, text, int(std::size(text)));
        check(wstring_view(text).find(L"Scintilla 5.7.0") != wstring_view::npos &&
                  wstring_view(text).find(L"Lexilla 5.6.0") != wstring_view::npos,
              "About lists the two embedded dependencies");
        capturePanel(about, base + (theme == 1 ? L"关于LitePad浅色.bmp" : L"关于LitePad深色.bmp"));
        for (int id : {IDR_GPL, IDR_NOTICES}) {
            const auto dlg = CreateDialogParamW(a.instance, MAKEINTRESOURCEW(IDD_LICENSE), about, licenseProc, id);
            check(dlg != nullptr, "open embedded license viewer offline");
            auto field = GetDlgItem(dlg, IDC_LICENSE_TEXT);
            check(GetWindowLongW(field, GWL_STYLE) & ES_READONLY, "license viewer is read-only");
            wstring body(GetWindowTextLengthW(field) + 1, L'\0');
            body.resize(GetWindowTextW(field, body.data(), int(body.size())));
            if (id == IDR_GPL)
                check(body.size() > 35000 && body.find(L"GNU GENERAL PUBLIC LICENSE") != wstring::npos &&
                          body.find(L"why-not-lgpl.html") != wstring::npos &&
                          body.find(L"/releases/tag/v1.4.0") != wstring::npos, "complete GPL and source link");
            else
                check(body.find(L"Neil Hodgson") != wstring::npos && body.find(L"LLVM Exceptions") != wstring::npos &&
                          body.find(L"MinGW-w64 runtime licensing") != wstring::npos &&
                          body.find(L"Lockless Inc.") != wstring::npos, "notices include all runtime sections");
            if (id == IDR_GPL)
                capturePanel(dlg, base + (theme == 1 ? L"开源协议浅色.bmp" : L"开源协议深色.bmp"));
            DestroyWindow(dlg);
        }
        DestroyWindow(about);
    }
    a.cfg.theme = oldTheme;
    a.theme();
    stage("Chinese About panel, author, embedded license and both themes");
}
// Public documentation images use synthetic data and the actual Win32 client renderer.
static void checkExamples(App& a, const wstring& base) {
    const auto theme = a.cfg.theme;
    const string notes =
        "周末散步计划\r\n周六  09:30   河畔书店门口见，沿着绿道往西走。\r\n\r\n"
        "沿途停靠\r\n1. 河畔书店  ·  选一本旅行随笔\r\n2. 石桥公园  ·  在湖边拍一组照片\r\n"
        "3. 老街茶室  ·  吃午饭，整理当天的手记\r\n\r\n"
        "出门前\r\n• 带上水杯、相机和备用电池\r\n• 确认天气，记得给相机充电\r\n\r\n"
        "备选路线\r\n如果下雨，在书店二楼看展，午后去附近的美术馆。";
    const string code =
        "from collections import Counter\nfrom pathlib import Path\n\n\n"
        "def summarize(folder: Path) -> Counter:\n"
        "    \"\"\"按文件类型统计照片数量。\"\"\"\n"
        "    photos = Counter()\n"
        "    for item in folder.iterdir():\n"
        "        suffix = item.suffix.lower()\n"
        "        if item.is_file() and suffix in {'.jpg', '.png', '.webp'}:\n"
        "            photos[suffix] += 1\n"
        "    return photos\n\n\n"
        "if __name__ == '__main__':\n"
        "    album = Path('weekend')\n"
        "    for kind, count in summarize(album).most_common():\n"
        "        print(f'{kind}: {count} photos')\n";
    auto notePath = base + L"周末手记.txt", codePath = base + L"photos.py";
    check(!writeSafe(notePath, notes) && !writeSafe(codePath, code), "write synthetic example documents");
    check(a.open({notePath}) && a.open({codePath}), "open example documents");
    const auto pythonIndex = a.active;
    a.attach(pythonIndex - 1);
    for (int row : {0, 3, 8, 12}) {
        a.sci(SCI_GOTOLINE, row);
        a.command(row == 0 ? NoteHeading1 : NoteHeading2);
    }
    auto time = notes.find("09:30");
    a.sci(SCI_SETSEL, time, time + 5);
    a.command(NoteBold);
    check(a.save() && readText(notePath).text == notes, "example headings leave plain TXT untouched");
    a.sci(SCI_GOTOPOS, a.length());
    a.sci(SCI_SETFIRSTVISIBLELINE, 0);
    a.notice.clear();
    a.layout();
    for (int value : {1, 2}) {
        a.cfg.theme = value;
        a.theme();
        capture(base + (value == 1 ? L"笔记浅色.bmp" : L"笔记深色.bmp"));
    }
    a.attach(pythonIndex);
    a.sci(SCI_GOTOLINE, 6);
    capture(base + L"代码高亮.bmp");
    check(a.closeTab(a.active) && a.closeTab(a.active) && a.tabs.size() == 1 && a.current()->path.empty(),
          "close example documents");
    a.cfg.theme = theme;
    a.theme();
}
static void exercise(const wstring& base) {
    auto& a = app;
    auto begin = Clock::now();
    check(a.start(SW_HIDE, {}), "create hidden native window");
    printf("Hidden UI initialization %.2f ms\n",
           std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
    check(IsWindow(a.edit) && a.current() && a.tabs.size() == 1, "Win32 editor ready");
    check(a.sci(SCI_GETTECHNOLOGY) == SC_TECHNOLOGY_DEFAULT, "native text renderer on startup");
    a.command(EnhancedText);
    check(a.sci(SCI_GETTECHNOLOGY) == SC_TECHNOLOGY_DIRECTWRITE, "DirectWrite enabled");
    a.command(EnhancedText);
    check(a.sci(SCI_GETTECHNOLOGY) == SC_TECHNOLOGY_DEFAULT, "switch to compact text mode");
    check(a.sci(SCI_GETIMEINTERACTION) == SC_IME_INLINE, "inline IME enabled");
    checkTimeTool(a, base);
    checkExamples(a, base);
    a.blank();
    a.str(SCI_SETTEXT, 0, "alpha 中文\nbeta\r\n");
    a.sci(SCI_SETSEL, 0, 5);
    auto ptr = a.current()->doc;
    a.blank();
    a.str(SCI_SETTEXT, 0, "independent");
    a.sci(SCI_EMPTYUNDOBUFFER);
    a.sci(SCI_GOTOPOS, a.length());
    a.str(SCI_REPLACESEL, 0, "!");
    a.attach(1);
    check(a.current()->doc == ptr && a.text() == "alpha 中文\nbeta\r\n" && a.sci(SCI_GETSELECTIONEND) == 5,
          "tab selection and text");
    check(a.current()->chars == a.sci(SCI_COUNTCHARACTERS, 0, a.length()), "incremental Chinese text count");
    a.attach(2);
    a.sci(SCI_UNDO);
    check(a.text() == "independent", "independent undo");
    a.sci(SCI_REDO);
    check(a.text() == "independent!", "independent redo");
    check(a.current()->chars == 12, "incremental count through undo and redo");
    a.str(SCI_SETTEXT, 0, "alpha-12 beta-34 Alpha-56");
    a.sci(SCI_GOTOPOS, 0);
    auto& f = a.search;
    f.query = L"(alpha|beta)-([0-9]+)";
    f.replace = L"\\2/\\1";
    f.regex = true;
    check(a.find(false, false, true) && a.text() == "12/alpha 34/beta 56/Alpha",
          "regex alternation, case and back references");
    a.sci(SCI_UNDO);
    check(a.text() == "alpha-12 beta-34 Alpha-56", "replace all undo in one step");
    check(a.current()->chars == a.sci(SCI_COUNTCHARACTERS, 0, a.length()),
          "incremental count after grouped replace undo");
    a.sci(SCI_GOTOPOS, a.length());
    check(a.find(true) && a.sci(SCI_GETSELECTIONSTART) == 17, "previous regex");
    f.query = L"(";
    check(!a.find() && f.feedback.find(L"无效") != wstring::npos, "invalid regex warning");
    f.query = L"(?=a)";
    f.replace = L"|";
    f.match = true;
    a.str(SCI_SETTEXT, 0, "aa");
    check(a.find(false, false, true) && a.text() == "|a|a", "zero-width replacement terminates");
    f.regex = false;
    f.whole = true;
    f.query = L"cat";
    f.replace = L"dog";
    a.str(SCI_SETTEXT, 0, "Cat cat catch");
    check(a.find(false, false, true) && a.text() == "Cat dog catch", "whole word and case");
    a.str(SCI_SETTEXT, 0, "abc\r\ndef\nlast\r");
    a.command(EolBase + SC_EOL_LF);
    check(a.text() == "abc\ndef\nlast\n", "EOL normalization");
    stage("real editor, independent views, search, undo and EOL conversion");
    a.str(SCI_SETTEXT, 0, "https://example.com/docs. 中文");
    a.scanLinks();
    check(a.sci(SCI_INDICATORVALUEAT, urlIndicator, 3) != 0 &&
              a.sci(SCI_INDICATORVALUEAT, urlIndicator, 24) == 0,
          "viewport URL range");
    checkLinkCursor(a);
    auto file = base + L"示例.py";
    string code = "# 日志文件示例  https://example.com/docs\nfrom pathlib import Path\n\ndef read_lines(path: "
                  "Path):\n    for line in path.read_text(encoding=\"utf-8\").splitlines():\n        if "
                  "line.startswith(\"ERROR\"):\n            yield "
                  "line\n\nprint(len(list(read_lines(Path(\"service.log\")))))\n";
    check(!writeSafe(file, code), "create Python document");
    auto payload = GlobalAlloc(GHND, sizeof(DROPFILES) + (file.size() + 2) * sizeof(wchar_t));
    auto drop = static_cast<DROPFILES*>(GlobalLock(payload));
    check(drop != nullptr, "allocate Explorer drop");
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    memcpy(drop + 1, file.data(), file.size() * sizeof(wchar_t));
    GlobalUnlock(payload);
    SendMessageW(a.edit, WM_DROPFILES, reinterpret_cast<WPARAM>(payload), 0);
    check(a.queue.size() == 1 && a.queue[0].path == file, "drag a Unicode filename onto the editor");
    a.handle(msgOpen, 0, 0);
    check(a.current()->path == file, "open dropped Python document");
    check(a.current()->lang == Python && a.sci(SCI_GETSTYLEAT, 0) == 1, "actual Python styles");
    check(a.current()->chars == a.sci(SCI_COUNTCHARACTERS, 0, a.length()),
          "count source-file Unicode characters before attach");
    for (int i = 0; i < LangCount; ++i) {
        a.setLanguage(Lang(i));
        check((i == Plain || a.sci(SCI_GETLEXER) > 0) && a.text() == code,
              "switch lexers without changing text");
    }
    a.setLanguage(Python);
    a.sci(SCI_GOTOLINE, 3);
    a.scanLinks();
    a.cfg.theme = 1;
    a.theme();
    a.notice.clear();
    a.layout();
    capture(base + L"浅色窗口.bmp");
    a.cfg.theme = 2;
    a.theme();
    capture(base + L"深色窗口.bmp");
    auto shown = [&](int cmd) {
        return std::any_of(a.hits.begin(), a.hits.end(), [&](auto& t) { return t.cmd == cmd; });
    };
    check(shown(Find) && shown(Save) && shown(InsertTime) && shown(MenuSettings),
          "toolbar and settings at normal width");
    a.command(ToolbarBase + 8);
    render(base + L"隐藏时间按钮.bmp", a.width, a.top, [&](HDC dc) { a.paint(dc); });
    check(!shown(InsertTime) && shown(Find) && a.cfg.tools == (allTools & ~(1 << 8)),
          "hide only the time button");
    App reopened;
    reopened.config = a.config;
    reopened.readConfig();
    check(reopened.cfg.tools == (allTools & ~(1 << 8)) && reopened.cfg.toolbar,
          "hidden date button stays hidden after restart");
    a.command(ToolbarBase + 8);
    a.command(ToolbarBase + 1);
    capture(base + L"隐藏保存按钮.bmp");
    check(!shown(Save) && shown(Find) && a.cfg.tools == (allTools & ~2), "hide one tool");
    a.command(ShowToolbar);
    capture(base + L"隐藏工具栏.bmp");
    check(!shown(Find) && shown(MenuSettings) && shown(MenuView), "hidden toolbar leaves menu access");
    a.command(ShowToolbar);
    check(a.cfg.tools == (allTools & ~2), "tool selection retained when hidden");
    a.command(ToolbarReset);
    check(a.cfg.toolbar && a.cfg.tools == allTools, "restore the full toolbar");
    int width = a.width;
    a.width = a.px(480);
    render(base + L"窄窗口工具栏.bmp", a.width, a.top, [&](HDC dc) { a.paint(dc); });
    check(shown(ToolbarMore) && !shown(Find), "overflow menu at minimum width");
    auto overflow = a.menu(ToolbarMore);
    check(GetMenuState(overflow, InsertTime, MF_BYCOMMAND) != UINT(-1),
          "clock is reachable from the overflow menu");
    bool headingSubmenu = false;
    for (int i = 0; i < GetMenuItemCount(overflow); ++i) {
        auto sub = GetSubMenu(overflow, i);
        if (sub && GetMenuItemID(sub, 0) == NoteHeading1 && GetMenuItemID(sub, 4) == NoteBody)
            headingSubmenu = true;
    }
    check(headingSubmenu, "all heading levels are reachable from the toolbar overflow");
    DestroyMenu(overflow);
    a.width = width;
    for (int id : {MenuFile, MenuEdit, MenuView, MenuLanguage, MenuSettings, TabList, DocMenu, ToolbarMenu,
                   ToolbarMore}) {
        auto menu = a.menu(id);
        check(menu && GetMenuItemCount(menu) > 0, "native menus");
        DestroyMenu(menu);
    }
    auto editMenu = a.menu(MenuEdit);
    int menuHeight = 0;
    for (int i = 0; i < GetMenuItemCount(editMenu); ++i)
        menuHeight += a.px((GetMenuState(editMenu, i, MF_BYPOSITION) & MF_SEPARATOR) ? 9 : 33);
    render(base + L"编辑菜单.bmp", a.px(260), menuHeight, [&](HDC dc) {
        int actual = 0;
        check(drawCheckedMenu(editMenu, dc, a.px(260), actual) && actual == menuHeight,
              "owner-drawn labels, separators and accelerators");
    });
    DestroyMenu(editMenu);
    HWND dialog = CreateDialogParamW(a.instance, MAKEINTRESOURCEW(101), a.win, findProc, 0);
    check(dialog && GetDlgItem(dialog, 1001) && GetDlgItem(dialog, 1008), "find dialog resource");
    SetDlgItemTextW(dialog, 1001, L"read_lines");
    SetDlgItemTextW(dialog, 1002, L"parse_lines");
    CheckDlgButton(dialog, 1003, TRUE);
    CheckDlgButton(dialog, 1005, FALSE);
    CheckDlgButton(dialog, 1006, TRUE);
    SendMessageW(dialog, WM_COMMAND, IDOK, 0);
    check(!a.search.past.empty() && a.search.past[0] == L"read_lines", "find query history");
    a.searchInfo(L"已从文首继续查找。");
    capturePanel(dialog, base + L"深色查找替换.bmp");
    RECT before{}, after{};
    GetWindowRect(GetDlgItem(dialog, 1009), &before);
    for (int i = 0; i < 12; ++i)
        SendMessageW(dialog, WM_COMMAND, 1011, 0);
    GetWindowRect(GetDlgItem(dialog, 1009), &after);
    check(EqualRect(&before, &after), "stable coordinates across twelve expand/collapse operations");
    SendMessageW(dialog, WM_COMMAND, 1011, 0);
    check(!a.search.expanded && !(GetWindowLongPtrW(GetDlgItem(dialog, 1002), GWL_STYLE) & WS_VISIBLE),
          "hide all replacement fields");
    capturePanel(dialog, base + L"深色查找.bmp");
    a.cfg.theme = 1;
    a.theme();
    SendMessageW(dialog, WM_COMMAND, 1011, 0);
    capturePanel(dialog, base + L"浅色查找替换.bmp");
    SendMessageW(dialog, WM_CLOSE, 0, 0);
    check(!a.search.win, "dismiss panel");
    auto fontDlg = CreateDialogParamW(a.instance, MAKEINTRESOURCEW(104), a.win, fontProc, 0);
    check(fontDlg && SendDlgItemMessageW(fontDlg, 1202, LB_GETCOUNT, 0, 0) > 1, "enumerate fonts on demand");
    capturePanel(fontDlg, base + L"浅色字体.bmp");
    check(GetDlgItemInt(fontDlg, 1210, nullptr, FALSE) == defaultLineSpacing, "font panel spacing default");
    SendMessageW(fontDlg, WM_COMMAND, 1212, 0);
    check(GetDlgItemInt(fontDlg, 1210, nullptr, FALSE) == defaultLineSpacing + 1, "increase spacing in panel");
    SetDlgItemTextW(fontDlg, 1210, L"25");
    check(!IsWindowEnabled(GetDlgItem(fontDlg, IDOK)), "unsupported spacing cannot be applied");
    SendMessageW(fontDlg, WM_COMMAND, 1208, 0);
    SetDlgItemTextW(fontDlg, 1201, L"Consolas");
    check(SendDlgItemMessageW(fontDlg, 1202, LB_GETCOUNT, 0, 0) >= 1, "filter family list");
    SetDlgItemTextW(fontDlg, 1203, L"5");
    check(!IsWindowEnabled(GetDlgItem(fontDlg, IDOK)), "invalid size blocked");
    SendMessageW(fontDlg, WM_COMMAND, 1208, 0);
    check(IsWindowEnabled(GetDlgItem(fontDlg, IDOK)) && GetDlgItemInt(fontDlg, 1203, nullptr, FALSE) == 12,
          "font defaults");
    DestroyWindow(fontDlg);
    a.cfg.theme = 2;
    a.theme();
    fontDlg = CreateDialogParamW(a.instance, MAKEINTRESOURCEW(104), a.win, fontProc, 0);
    capturePanel(fontDlg, base + L"深色字体.bmp");
    DestroyWindow(fontDlg);

    a.sci(SCI_GOTOPOS, a.length());
    a.str(SCI_REPLACESEL, 0, "# 草稿");
    check(a.current()->changed() && a.snapshot(), "multi-tab session flush");
    auto draft = a.sessionDir + a.current()->draft;
    check(isFile(draft) && readText(draft).text == code + "# 草稿", "active tab snapshot");
    check(readText(a.sessionDir + a.tabs[1]->draft).text == "alpha 中文\nbeta\r\n", "inactive tab snapshot");
    check(a.save() && !isFile(draft) && !a.current()->changed() && readText(file).text == code + "# 草稿",
          "save and remove draft");
    check(a.saveConfig(), "portable INI write");
    Ini test;
    check(test.read(a.config) && test.number(L"Editor", L"Theme", 0) == 2, "portable INI persisted");
    a.command(RestoreDrafts);
    check(a.cfg.restore == 2 && a.snapshot(), "drafts-only snapshot");
    Ini drafts;
    check(drafts.read(a.config) && drafts.number(L"Session.User", L"Count", 0) == 2 &&
              !isFile(a.sessionDir + L"session.ini"),
          "skip clean named and empty tabs");
    check(test.read(a.config) && test.number(L"Editor", L"RestoreSession", 0) == 2, "drafts-only persists");
    a.str(SCI_REPLACESEL, 0, "unsaved");
    check(a.snapshot() && drafts.read(a.config) && drafts.number(L"Session.User", L"Count", 0) == 3 &&
              drafts.get(L"Session.User.Tab2", L"Path") == file &&
              drafts.number(L"Session.User", L"Active", 0) == 2,
          "named draft and filtered active tab");
    a.sci(SCI_UNDO);
    check(a.snapshot() && drafts.read(a.config) && drafts.number(L"Session.User", L"Count", 0) == 2 &&
              !drafts.data.contains(L"Session.User.Tab2"),
          "undo removes clean draft from manifest");
    a.command(Restore);
    check(a.cfg.restore == 1 && a.snapshot() && drafts.read(a.config) &&
              drafts.number(L"Session.User", L"Count", 0) == 4,
          "all-session mode still available");
    auto dir = a.sessionDir;
    a.sessionDir = base + L"missing\\nested\\unwritable\\";
    check(!a.snapshot(), "failed snapshot detected");
    a.sessionDir = dir;
    check(drafts.read(a.config) && drafts.number(L"Session.User", L"Count", 0) == 4,
          "failed draft write keeps the last committed session");
    stage("color themes, links, 24 language choices, real dialogs, saved drafts and failed writes");
    auto log = base + L"50MiB.log";
    {
        string data;
        data.reserve(50 * 1024 * 1024 + 120);
        while (data.size() < 50 * 1024 * 1024)
            data += "2026-12-10 16:22:23 INFO 04ec8f2b /v1/query status=200 duration=25ms host=host-01 "
                    "path=https://example.org/docs\r\n";
        data.resize(50 * 1024 * 1024);
        check(!writeSafe(log, data), "generate 50 MiB log");
    }
    begin = Clock::now();
    check(a.open({log}), "load 50 MiB log");
    auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    check(a.current()->large && a.length() == 50 * 1024 * 1024 &&
              a.sci(SCI_GETDOCUMENTOPTIONS) & SC_DOCUMENTOPTION_STYLES_NONE,
          "no style buffer on large log");
    check(a.sci(SCI_GETWRAPMODE) == SC_WRAP_NONE, "no wrapping for protected log");
    printf("50 MiB hot-cache file to attached document %.2f ms, %lld lines\n", elapsed,
           (long long)a.sci(SCI_GETLINECOUNT));
    a.scanLinks();
    check(a.closeTab(a.active), "close clean log");
    auto old = a.current();
    PostMessageW(a.win, WM_KEYDOWN, VK_ESCAPE, 0);
    check(!a.open({log}) && a.current() == old && !a.busy,
          "cancel background load without replacing current document");
    DeleteFileW(log.c_str());
    auto longPath = base + L"压缩.js";
    check(!writeSafe(longPath, string(110000, 'x')) && a.open({longPath}) && a.current()->large,
          "long JS protection");
    check(a.closeTab(a.active), "close protected long line");
    auto limit = a.cfg.limits.mb;
    a.cfg.limits.mb = 1;
    auto legacy = base + L"分块 UTF-8.log";
    check(a.open({legacy}) && a.current()->large && a.current()->fmt.enc == GB18030 &&
              a.text(a.length() - 5) == "中\r\n",
          "late GB18030 fallback loads through the editor");
    check(a.closeTab(a.active), "close clean GB18030 log");
    a.cfg.limits.mb = limit;
    stage("large file, long line, encoding fallback and background ILoader");
    checkNoteFormatting(a, base);
    checkNoteEnter(a, base);
    checkAbout(a, base);
    check(a.quit(), "graceful close with drafts");
    Scintilla_ReleaseResources();
}
int wmain() {
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    auto root = folder(exePath()) + L"run-" + to_wstring(GetTickCount64()) + L"\\";
    check(CreateDirectoryW(root.c_str(), nullptr), "create isolated run");
    samples(root);
    checkStreaming(root);
    OleInitialize(nullptr);
    app.instance = GetModuleHandleW(nullptr);
    app.base = root;
    app.config = root + L"LitePad.ini";
    app.sessionDir = root + L"session\\user\\";
    app.windowClass = L"LitePad.Checks." + to_wstring(GetCurrentProcessId());
    exercise(root);
    OleUninitialize();
    printf("All %d assertions passed\n", checks);
    return 0;
}
