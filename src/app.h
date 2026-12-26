// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "core.h"
#include "../resource.h"
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <Scintilla.h>
#include <ILoader.h>
#include <ILexer.h>
namespace lp {
struct ShellScope {
    HRESULT status = OleInitialize(nullptr);
    ~ShellScope() {
        if (SUCCEEDED(status))
            OleUninitialize();
    }
};
constexpr int urlIndicator = 8;
constexpr UINT msgOpen = WM_APP + 1, msgRefresh = WM_APP + 3, msgLinkCursor = WM_APP + 4;
constexpr ULONG_PTR copyTag = 0x4c504144;
enum Timer { TLinks = 1, TDraft, TPeriodic, TStats, TNotice, TExternal, TShellIcons };
enum Command {
    NewTab = 100,
    Open,
    Save,
    SaveAs,
    SaveAll,
    Reopen,
    Close,
    Quit,
    NextTab,
    PrevTab,
    CloseOthers,
    CloseRight,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    DeleteText,
    SelectAll,
    InsertTime,
    Find,
    Replace,
    FindNext,
    FindPrev,
    GoTo,
    WordWrap,
    LineNumbers,
    ZoomIn,
    ZoomOut,
    ZoomReset,
    Status,
    UseSpaces,
    Indent,
    Font,
    LinkEnable,
    Tab2,
    Tab4,
    Tab8,
    ThemeSystem,
    ThemeLight,
    ThemeDark,
    AdaptDark,
    Restore,
    ExitLast,
    NativeFrame,
    Threshold,
    RememberRecent,
    ClearRecent,
    RegisterApp,
    UnregisterApp,
    DefaultApps,
    OpenFolder,
    CopyPath,
    About,
    TabList,
    EncodingMenu,
    LangMenu,
    EolMenu,
    DocMenu,
    CancelLoad,
    NewWindow,
    AnsiFallback,
    RestoreDrafts,
    RestoreBlank,
    EnhancedText,
    ShowToolbar,
    ToolbarMenu,
    ToolbarMore,
    ToolbarReset,
    NoteBold,
    NoteItalic,
    NoteHeading,
    NoteOrdered,
    NoteBullet,
    NoteHeading1,
    NoteHeading2,
    NoteHeading3,
    NoteBody,
    ToolbarBase = 700,
    MenuFile = 300,
    MenuEdit,
    MenuView,
    MenuLanguage,
    MenuSettings,
    EolBase = 400,
    EncBase = 420,
    ReloadBase = 440,
    LangBase = 500,
    RecentBase = 600,
    TabBase = 1000,
    TabCloseBase = 20000
};
enum Lang {
    Plain,
    Json,
    Yaml,
    Xml,
    IniFile,
    Markdown,
    C,
    Cpp,
    Rust,
    Java,
    Go,
    Python,
    Html,
    Vue,
    Css,
    Scss,
    Less,
    Js,
    Ts,
    Sql,
    Shell,
    PowerShell,
    Batch,
    Perl,
    LangCount
};
struct Language {
    const wchar_t *name, *extensions;
    const char* lexer;
    const char* words = "";
    const char* types = "";
};
extern const Language languages[LangCount];
Lang detectLanguage(const wstring& path, string_view text);
Scintilla::ILexer5* createLexer(const char* name);
struct Tool {
    int id;
    const wchar_t *label, *symbol, *hint;
};
// INI stores tool visibility by position. Append new tools to preserve saved selections.
inline constexpr Tool tools[] = {{Open, L"打开", L"\uE8E5", L"打开  Ctrl+O"},
                                 {Save, L"保存", L"\uE74E", L"保存  Ctrl+S"},
                                 {Undo, L"撤销", L"\uE7A7", L"撤销  Ctrl+Z"},
                                 {Redo, L"重做", L"\uE7A6", L"重做  Ctrl+Y"},
                                 {Cut, L"剪切", L"\uE8C6", L"剪切  Ctrl+X"},
                                 {Copy, L"复制", L"\uE8C8", L"复制  Ctrl+C"},
                                 {Paste, L"粘贴", L"\uE77F", L"粘贴  Ctrl+V"},
                                 {Find, L"查找", L"\uE721", L"查找  Ctrl+F"},
                                 {InsertTime, L"插入时间和日期", L"\uE823", L"插入时间和日期  F5"},
                                 {NoteBold, L"加粗", L"\uE8DD", L"加粗所选文字"},
                                 {NoteItalic, L"斜体", L"\uE8DB", L"斜体所选文字"},
                                 {NoteHeading, L"标题级别", L"H", L"设置当前行或选中行的标题级别"},
                                 {NoteOrdered, L"有序列表", L"", L"有序列表"},
                                 {NoteBullet, L"无序列表", L"", L"无序列表"}};
inline constexpr int toolCount = int(std::size(tools));
inline constexpr int allTools = (1 << toolCount) - 1;
inline constexpr int defaultLineSpacing = 9, maxLineSpacing = 24;
struct Settings {
    int lineSpacing = defaultLineSpacing;
    int theme = 0, point = 12, tab = 4, zoom = 0, restore = 1;
    int tools = allTools;
    bool toolbar = true, directWrite = false, bold = false, italic = false;
    bool wrap = false, numbers = true, status = true, spaces = true, indent = true, links = true,
         exitLast = false, native = false, adapt = true, recent = true;
    wstring font = L"Consolas";
    Limits limits;
    RECT bounds{};
    bool maximized = false;
    vector<wstring> history;
};
struct NoteSpan {
    sptr_t first, last;
    unsigned style;
};
struct NoteChange {
    sptr_t first, last;
    vector<NoteSpan> before, after;
};
struct NoteStyles {
    vector<NoteSpan> spans;
    std::map<int, NoteChange> actions;
    std::map<int, vector<NoteSpan>> deleted;
    wstring draftFingerprint;
};
struct Tab {
    std::unique_ptr<NoteStyles> note;
    sptr_t doc = 0;
    wstring path, name, draft;
    uint64_t stamp = 0, seen = 0;
    Format fmt;
    Lang lang = Plain;
    bool large = false, readonly = false, dirty = false, unsaved = false, snapshot = false, needsStats = false;
    sptr_t pos = 0, anchor = 0, first = 0, x = 0;
    vector<sptr_t> folds;
    i64 chars = 0;
    bool changed() const { return dirty || unsaved; }
    wstring title() const { return path.empty() ? name : leaf(path); }
};
struct Palette {
    COLORREF frame, bg, text, sub, line, hover, accent, soft, activeLine, select, red;
};
struct Hit {
    RECT rect;
    int cmd;
};
struct Search {
    HWND win = nullptr;
    wstring query, replace;
    bool match = false, whole = false, regex = false, wrap = true, expanded = false;
    vector<wstring> past, replacements;
    sptr_t lastEmpty = -1;
    wstring feedback;
};
struct App {
    HINSTANCE instance = nullptr;
    HWND win = nullptr, edit = nullptr;
    HWND hint = nullptr;
    SciFnDirect direct = nullptr;
    sptr_t directEditor = 0;
    bool editorPlaced = false;
    HFONT font = nullptr, strong = nullptr, small = nullptr, icons = nullptr, listDigits = nullptr;
    HBRUSH brush = nullptr;
    HICON icon = nullptr;
    bool admin = false, separate = false, dark = false, switching = false, busy = false, checking = false,
         closing = false, initializing = true;
    bool sessionChanged = false, configChanged = false, sessionFailure = false, ready = false;
    int dpi = 96, active = -1, serial = 0, hover = 0, pressed = 0, firstTab = 0, drag = -1, captionHot = 0;
    int width = 0, height = 0, top = 0, bottom = 0;
    POINT dragOrigin{};
    wstring base, config, sessionDir, notice, windowClass;
    Palette colors{};
    Settings cfg;
    Search search;
    vector<Hit> hits;
    vector<std::unique_ptr<Tab>> tabs;
    vector<Request> queue;
    Progress* progress = nullptr;
    wstring pendingName;
    sptr_t linkPressed = -1;
    Tab* current() { return active >= 0 && active < int(tabs.size()) ? tabs[active].get() : nullptr; }
    int px(int value) const { return MulDiv(value, dpi, 96); }
    sptr_t sci(UINT m, WPARAM w = 0, LPARAM l = 0) const {
        return direct ? direct(directEditor, m, w, l) : SendMessageW(edit, m, w, l);
    }
    sptr_t str(UINT m, WPARAM w, const char* s) const { return sci(m, w, reinterpret_cast<LPARAM>(s)); }
    sptr_t length() const { return sci(SCI_GETLENGTH); }
    string text(sptr_t from = 0, sptr_t end = -1) const;
    void setupPaths();
    bool readState(Ini& in, vector<wstring>* migrated = nullptr) const;
    bool updateState(const std::function<bool(Ini&)>& edit);
    void readConfig(const Ini* state = nullptr);
    bool saveConfig();
    void remember(const wstring& path);
    void mark(bool content = false);
    bool snapshot();
    bool clearSession();
    void removeDraft(Tab& d);
    void restoreSession(const Ini& state);
    bool quit(bool endSession = false);
    void notify(const wstring& s);
    int ask(const wstring& s, UINT type = MB_OK | MB_ICONINFORMATION, HWND owner = nullptr);
    void title();
    void invalidate(bool statusOnly = false);
    void initEditor();
    void rendering();
    void saveView();
    void attach(int index, bool fresh = false);
    void addTab(std::unique_ptr<Tab> d);
    void blank(const wstring& path = L"");
    bool open(const Request& r, bool reload = false, bool restoring = false, const Ini* state = nullptr);
    void openDialog();
    bool save(bool saveAs = false, Encoding encoding = Auto);
    bool maybeSave();
    bool closeTab(int idx);
    void external();
    void removeTab(int idx);
    void setupLexer();
    void style();
    bool canFormatNote() const;
    bool noteToolActive(int id) const;
    int noteHeadingLevel() const;
    void formatNote(int id);
    bool continueNoteLine();
    void applyNoteFonts();
    void paintNoteStyles(sptr_t first, sptr_t last);
    void noteModified(Tab& tab, const SCNotification& n);
    void loadNote(Tab& tab, string_view content, const Ini* state = nullptr);
    bool saveNote(const Tab& tab, string_view content);
    void margins();
    void setLanguage(Lang lang, const Ini* state = nullptr);
    void scanLinks();
    void openLink(sptr_t pos);
    void matchBrace();
    void stats();
    void onEditor(SCNotification& n);
    void theme();
    void fonts();
    void layout();
    void paint(HDC dc);
    int hit(POINT p) const;
    LRESULT caption(POINT p);
    void systemFrame();
    HMENU menu(int id);
    int track(HMENU menu, POINT screen, HWND owner);
    void toolHint(int id);
    bool toolEnabled(int id) const;
    bool chooseFont();
    void showAbout();
    void popup(int id, POINT at, bool screen = false);
    void command(int id);
    bool shortcut(MSG& msg);
    void showFind(bool expanded);
    void gotoLine();
    void preferences();
    void dialogTheme(HWND h);
    bool find(bool back = false, bool replace = false, bool all = false);
    void searchInfo(wstring s);
    bool integrate(int id);
    bool start(int show, vector<Request> requests);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
};
extern App app;
wstring noteFingerprint(string_view content);
wstring encodeNoteSpans(const vector<NoteSpan>& spans);
std::unique_ptr<NoteStyles> decodeNoteSpans(const wstring& spans, string_view content);
bool menuMessage(UINT m, WPARAM w, LPARAM l, LRESULT& result);
void surface(HDC dc, RECT r, COLORREF fill, int radius = 0, COLORREF edge = CLR_INVALID);
void labelText(HDC dc, RECT r, const wstring& s, HFONT f, COLORREF ink, UINT align = DT_LEFT);
bool elevated();
bool registered();
LONG refreshShellIcons(bool force);
int saveHelper(const wstring& source, const wstring& target);
bool saveElevated(HWND owner, const wstring& path, string_view bytes);
LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK findProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK fontProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK aboutProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK licenseProc(HWND, UINT, WPARAM, LPARAM);
void arrangeSearch(HWND h, bool expanded, bool initial = false);
void panelInit(HWND h);
bool panelEvent(HWND h, UINT m, WPARAM w, LPARAM l, INT_PTR& result);
constexpr COLORREF color(unsigned rgb) {
    return RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255);
}
inline bool down(int key) {
    return GetKeyState(key) < 0;
}
inline bool inside(const RECT& r, POINT p) {
    return PtInRect(&r, p) != FALSE;
}
} // namespace lp
