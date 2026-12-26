// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
namespace lp {
namespace {
constexpr auto userSession = L"Session.User", adminSession = L"Session.Admin";
struct LegacyIni {
    wstring path;
    const wchar_t* key;
    const wchar_t* session;
};
auto legacyFiles(const App& app) {
    return std::array{
        LegacyIni{app.base + L"LitePad样式.ini", L"NoteStyles", nullptr},
        LegacyIni{app.base + L"session\\user\\session.ini", L"UserSession", userSession},
        LegacyIni{app.base + L"session\\admin\\session.ini", L"AdminSession", adminSession},
    };
}
bool importLegacy(Ini& in, const LegacyIni& source) {
    if (in.number(L"Migration", source.key, 0))
        return isFile(source.path);
    Ini old;
    if (!old.read(source.path))
        return false;
    if (source.session) {
        if (!in.data.contains(source.session) && old.data.contains(L"Session")) {
            in.data.emplace(source.session, std::move(old.data.at(L"Session")));
            const auto prefix = wstring(source.session) + L".";
            for (auto& [section, values] : old.data)
                if (section.starts_with(L"Tab"))
                    in.data.try_emplace(prefix + section, std::move(values));
        }
    } else {
        for (auto& [section, values] : old.data)
            if (section.starts_with(L"Note."))
                in.data.try_emplace(section, std::move(values));
    }
    in.put(L"Migration", source.key, 1);
    return true;
}
size_t eraseSession(Ini& in, const wstring& session) {
    const auto prefix = session + L".Tab";
    return std::erase_if(in.data, [&](const auto& entry) {
        return entry.first == session || entry.first.starts_with(prefix);
    });
}
} // namespace

void App::setupPaths() {
    base = folder(exePath());
    config = base + L"LitePad.ini";
    sessionDir = base + (admin ? L"session\\admin\\" : L"session\\user\\");
}
bool App::readState(Ini& in, vector<wstring>* migrated) const {
    if (!in.read(config) && isFile(config))
        return false;
    for (const auto& source : legacyFiles(*this))
        if (importLegacy(in, source) && migrated)
            migrated->push_back(source.path);
    return true;
}
bool App::updateState(const std::function<bool(Ini&)>& edit) {
    const auto lockName = L"Local\\LitePad.Config." + noteFingerprint(utf8(lower(config)));
    Handle lock(CreateMutexExW(nullptr, lockName.c_str(), 0, SYNCHRONIZE | MUTEX_MODIFY_STATE));
    if (!lock)
        return false;
    const auto acquired = WaitForSingleObject(lock.h, 600);
    if (acquired != WAIT_OBJECT_0 && acquired != WAIT_ABANDONED)
        return false;
    struct Unlock {
        HANDLE mutex;
        ~Unlock() { ReleaseMutex(mutex); }
    } unlock{lock.h};

    Ini in;
    vector<wstring> migrated;
    if (!readState(in, &migrated))
        return false;
    const bool changed = edit && edit(in);
    if ((changed || !migrated.empty()) && !in.write(config))
        return false;
    for (const auto& path : migrated)
        DeleteFileW(path.c_str());
    return true;
}
void App::readConfig(const Ini* state) {
    Ini local;
    if (!state && !local.read(config))
        return;
    const auto& in = state ? *state : local;
    auto get = [&](const wchar_t* k, int def, int lo = 0, int hi = 1) {
        return int(in.number(L"Editor", k, def, lo, hi));
    };
    cfg.theme = get(L"Theme", 0, 0, 2);
    cfg.point = get(L"FontSize", 12, 6, 72);
    cfg.tab = get(L"TabWidth", 4, 1, 16);
    cfg.zoom = get(L"Zoom", 0, -10, 20);
    cfg.lineSpacing = get(L"LineSpacing", defaultLineSpacing, 0, maxLineSpacing);
    cfg.font = in.get(L"Editor", L"Font", L"Consolas").substr(0, LF_FACESIZE - 1);
    cfg.wrap = get(L"WordWrap", 0);
    cfg.numbers = get(L"LineNumbers", 1);
    cfg.status = get(L"StatusBar", 1);
    cfg.spaces = get(L"Spaces", 1);
    cfg.indent = get(L"AutoIndent", 1);
    cfg.links = get(L"Links", 1);
    cfg.restore = get(L"RestoreSession", 1, 0, 2);
    cfg.toolbar = get(L"Toolbar", 1);
    cfg.tools = get(L"ToolbarButtons", allTools, 0, allTools);
    // v1.1 had eight buttons and no count. Only newly introduced buttons default to visible.
    const int knownTools = get(L"ToolbarButtonCount", 8, 0, toolCount);
    if (cfg.tools && knownTools < toolCount)
        cfg.tools |= allTools & ~((1 << knownTools) - 1);
    cfg.directWrite = get(L"DirectWrite", 0);
    cfg.bold = get(L"FontBold", 0);
    cfg.italic = get(L"FontItalic", 0);
    cfg.exitLast = get(L"ExitLast", 0);
    cfg.native = get(L"SystemTitle", 0);
    cfg.adapt = get(L"DarkControls", 1);
    cfg.recent = get(L"Recent", 1);
    cfg.limits.mb = get(L"LargeMB", 20, 1, 1024);
    cfg.limits.line = get(L"LineBytes", 100000, 1000, 10000000);
    cfg.limits.fallbackAnsi = get(L"AnsiFallback", 0);
    auto pos = [&](const wchar_t* k) { return LONG(in.number(L"Window", k, 0, -100000, 100000)); };
    cfg.bounds = {pos(L"Left"), pos(L"Top"), pos(L"Right"), pos(L"Bottom")};
    cfg.maximized = pos(L"Maximized") == 1;
    if (cfg.recent)
        for (int i = 0; i < 12; ++i) {
            auto p = in.get(L"Recent", to_wstring(i));
            if (!p.empty())
                cfg.history.push_back(p);
        }
}
bool App::saveConfig() {
    if (separate)
        return true;
    configChanged = !updateState([&](Ini& in) {
        auto put = [&](const wchar_t* k, int n) { in.put(L"Editor", k, n); };
        put(L"Theme", cfg.theme);
        put(L"FontSize", cfg.point);
        put(L"LineSpacing", cfg.lineSpacing);
        put(L"TabWidth", cfg.tab);
        put(L"Zoom", cfg.zoom);
        in.put(L"Editor", L"Font", cfg.font);
        put(L"WordWrap", cfg.wrap);
        put(L"LineNumbers", cfg.numbers);
        put(L"StatusBar", cfg.status);
        put(L"Spaces", cfg.spaces);
        put(L"AutoIndent", cfg.indent);
        put(L"Links", cfg.links);
        put(L"RestoreSession", cfg.restore);
        put(L"Toolbar", cfg.toolbar);
        put(L"ToolbarButtons", cfg.tools);
        put(L"ToolbarButtonCount", toolCount);
        put(L"DirectWrite", cfg.directWrite);
        put(L"FontBold", cfg.bold);
        put(L"FontItalic", cfg.italic);
        put(L"ExitLast", cfg.exitLast);
        put(L"SystemTitle", cfg.native);
        put(L"DarkControls", cfg.adapt);
        put(L"Recent", cfg.recent);
        put(L"LargeMB", cfg.limits.mb);
        put(L"LineBytes", cfg.limits.line);
        put(L"AnsiFallback", cfg.limits.fallbackAnsi);
        WINDOWPLACEMENT wp{sizeof(wp)};
        if (GetWindowPlacement(win, &wp)) {
            auto r = wp.rcNormalPosition;
            in.put(L"Window", L"Left", r.left);
            in.put(L"Window", L"Top", r.top);
            in.put(L"Window", L"Right", r.right);
            in.put(L"Window", L"Bottom", r.bottom);
            in.put(L"Window", L"Maximized", wp.showCmd == SW_SHOWMAXIMIZED);
        }
        in.data.erase(L"Recent");
        if (cfg.recent)
            for (size_t i = 0; i < cfg.history.size(); ++i)
                in.put(L"Recent", to_wstring(i), cfg.history[i]);
        in.put(L"Windows", L"Registered", registered());
        return true;
    });
    return !configChanged;
}
void App::remember(const wstring& path) {
    if (!cfg.recent || separate || path.empty())
        return;
    auto& h = cfg.history;
    std::erase_if(h, [&](auto& s) { return !lstrcmpiW(s.c_str(), path.c_str()); });
    h.insert(h.begin(), path);
    if (h.size() > 12)
        h.pop_back();
    configChanged = true;
}
void App::mark(bool content) {
    if (separate || initializing || !cfg.restore)
        return;
    sessionChanged = true;
    if (content && current())
        current()->snapshot = true;
    SetTimer(win, TDraft, 2000, nullptr);
}
static bool draftName(const wstring& name) {
    return name.size() > 4 && name.size() < 80 && name.ends_with(L".tmp") &&
           name.find_first_not_of(L"0123456789-") == name.size() - 4;
}
void App::removeDraft(Tab& d) {
    if (draftName(d.draft))
        DeleteFileW((sessionDir + d.draft).c_str());
    d.draft.clear();
    d.snapshot = false;
}
bool App::clearSession() {
    return updateState([&](Ini& in) { return eraseSession(in, admin ? adminSession : userSession) != 0; });
}
bool App::snapshot() {
    if (separate || !cfg.restore || busy || initializing)
        return true;
    saveView();
    Ini in;
    int count = 0, index = 0;
    if (tabs.empty() || (tabs.size() == 1 && !tabs[0]->changed() && tabs[0]->path.empty()) ||
        (cfg.restore == 2 && std::none_of(tabs.begin(), tabs.end(), [](const auto& t) {
             return t->changed() && !t->large && !t->readonly;
         }))) {
        for (auto& t : tabs)
            if (!t->changed())
                removeDraft(*t);

        if (!clearSession())
            return false;
        sessionChanged = false;
        sessionFailure = false;
        return true;
    }
    CreateDirectoryW((base + L"session").c_str(), nullptr);
    CreateDirectoryW(sessionDir.c_str(), nullptr);
    const wstring section = admin ? adminSession : userSession;
    const auto tabPrefix = section + L".Tab";
    static unsigned id = 0;
    for (int i = 0; i < int(tabs.size()); ++i) {
        auto& d = *tabs[i];
        if (d.readonly || (d.large && d.path.empty()))
            continue;
        if (d.changed() && !d.large) {
            if (d.draft.empty()) {
                FILETIME t{};
                GetSystemTimeAsFileTime(&t);
                d.draft = to_wstring(t.dwHighDateTime) + L"-" + to_wstring(t.dwLowDateTime) + L"-" +
                          to_wstring(++id) + L".tmp";
                d.snapshot = true;
            }
            if (d.snapshot || !isFile(sessionDir + d.draft)) {
                auto doc =
                    dynamic_cast<Scintilla::IDocument*>(reinterpret_cast<Scintilla::IDocumentEditable*>(d.doc));
                if (!doc)
                    return false;
                try {
                    string bytes(size_t(doc->Length()), 0);
                    if (!bytes.empty())
                        doc->GetCharRange(bytes.data(), 0, Sci_Position(bytes.size()));
                    if (writeSafe(sessionDir + d.draft, bytes))
                        return false;
                    if (d.note && !d.note->spans.empty())
                        d.note->draftFingerprint = noteFingerprint(bytes);
                } catch (...) {
                    return false;
                }
                d.snapshot = false;
            }
        } else if (!d.changed())
            removeDraft(d);
        if (cfg.restore == 2 && (!d.changed() || d.large))
            continue;
        if (i == active)
            index = count;
        wstring sec = tabPrefix + to_wstring(count++);
        in.put(sec, L"Path", d.path);
        in.put(sec, L"Name", d.name);
        in.put(sec, L"Draft", d.draft);
        if (!d.draft.empty() && d.note && !d.note->spans.empty()) {
            in.put(sec, L"NoteSpans", encodeNoteSpans(d.note->spans));
            in.put(sec, L"NoteFingerprint", d.note->draftFingerprint);
        }
        in.put(sec, L"Encoding", d.fmt.enc);
        in.put(sec, L"BOM", d.fmt.bom);
        in.put(sec, L"EOL", d.fmt.eol);
        in.put(sec, L"Mixed", d.fmt.mixed);
        in.put(sec, L"Language", d.lang);
        in.put(sec, L"Modified", d.stamp);
        in.put(sec, L"Position", d.pos);
        in.put(sec, L"Anchor", d.anchor);
        in.put(sec, L"FirstLine", d.first);
        in.put(sec, L"X", d.x);
    }
    in.put(section, L"Count", count);
    in.put(section, L"Active", index);
    if (!updateState([&](Ini& state) {
            eraseSession(state, section);
            state.data.merge(in.data);
            return true;
        }))
        return false;
    sessionChanged = false;
    sessionFailure = false;
    return true;
}
void App::restoreSession(const Ini& in) {
    if (separate || !cfg.restore)
        return;
    const wstring section = admin ? adminSession : userSession;
    const auto tabPrefix = section + L".Tab";
    int count = int(in.number(section, L"Count", 0, 0, 10000));
    int wanted = int(in.number(section, L"Active", 0)), selected = 0, recovered = 0, missed = 0;
    for (int i = 0; i < count; ++i) {
        wstring sec = tabPrefix + to_wstring(i);
        auto path = in.get(sec, L"Path"), name = in.get(sec, L"Name"), draft = in.get(sec, L"Draft");
        auto num = [&](const wchar_t* k, i64 lim = INT_MAX) { return in.number(sec, k, 0, 0, lim); };
        bool hasDraft = draftName(draft) && isFile(sessionDir + draft);
        if (cfg.restore == 2 && !hasDraft) {
            if (!draft.empty())
                ++missed;
            continue;
        }
        auto stamp = uint64_t(num(L"Modified", INT64_MAX));
        bool conflict = hasDraft && !path.empty() && modified(path) != stamp;
        bool copy = false;
        if (conflict && isFile(path)) {
            int choice = ask(L"“" + leaf(path) +
                                 L"”在上次编辑后已被其他程序修改。\n\n是　保留草稿，保存时再次确认\n否　重新加"
                                 L"载磁盘文件并丢弃草稿\n取消　把草稿恢复为独立的无标题页",
                             MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON1);
            if (choice == IDNO)
                hasDraft = false;
            if (choice == IDCANCEL)
                copy = true;
        }
        if (hasDraft) {
            if (!open({sessionDir + draft, UTF8}, false, true, &in)) {
                ++missed;
                continue;
            }
            auto& d = *current();
            d.path = copy ? L"" : path;
            d.name = copy ? L"草稿 · " + leaf(path) : name;
            if (d.path.empty() && d.name.empty())
                d.name = L"无标题 " + to_wstring(++serial);
            d.stamp = copy ? 0 : stamp;
            d.seen = modified(d.path);
            d.unsaved = true;
            d.draft = draft;
            d.fmt = {Encoding(num(L"Encoding", EncodingCount - 1)), bool(num(L"BOM", 1)), int(num(L"EOL", 2)),
                     bool(num(L"Mixed", 1))};
            sci(SCI_SETEOLMODE, d.fmt.eol);
            auto spans = in.get(sec, L"NoteSpans");
            if (!spans.empty() && !d.large) {
                auto content = text();
                const auto fingerprint = noteFingerprint(content);
                if (in.get(sec, L"NoteFingerprint") == fingerprint) {
                    d.note = decodeNoteSpans(spans, content);
                    if (d.note)
                        d.note->draftFingerprint = fingerprint;
                }
            }
            ++recovered;
        } else if (!path.empty()) {
            auto saved = Encoding(in.number(sec, L"Encoding", Auto, Auto, EncodingCount - 1));
            if (!open({path, modified(path) == stamp ? saved : Auto}, false, true, &in)) {
                ++missed;
                continue;
            }
            if (draftName(draft))
                DeleteFileW((sessionDir + draft).c_str());
        } else if (draft.empty()) {
            blank();
            if (!name.empty())
                current()->name = name;
        } else {
            ++missed;
            continue;
        }
        auto d = current();
        if (!d->large)
            setLanguage(Lang(num(L"Language", LangCount - 1)), &in);
        if (hasDraft && d->note && d->lang == Plain) {
            applyNoteFonts();
            paintNoteStyles(0, length());
        }
        sci(SCI_SETSEL, std::min<sptr_t>(num(L"Anchor"), length()),
            std::min<sptr_t>(num(L"Position"), length()));
        sci(SCI_SETFIRSTVISIBLELINE, num(L"FirstLine"));
        sci(SCI_SETXOFFSET, num(L"X"));
        if (i == wanted)
            selected = active;
    }
    if (!tabs.empty()) {
        attach(selected);
        title();
        invalidate();
    }
    serial = std::max(serial, count);
    if (missed)
        notify(L"有 " + to_wstring(missed) + L" 个文件无法恢复，请检查文件位置。");
    else if (recovered)
        notify(L"已恢复 " + to_wstring(recovered) + L" 个未保存的草稿。");
}
bool App::quit(bool endSession) {
    if (closing)
        return true;
    if (busy) {
        if (progress)
            progress->cancel = true;
        return false;
    }
    closing = true;
    bool keep = cfg.restore && !separate;
    vector<Tab*> discard;
    int previous = active;
    for (int i = 0; i < int(tabs.size()); ++i) {
        auto d = tabs[i].get();
        if (!d->changed() || (keep && !d->large))
            continue;
        attach(i);
        if (!maybeSave()) {
            closing = false;
            return false;
        }
        if (d->changed())
            discard.push_back(d);
    }
    attach(previous);
    if (keep && !snapshot()) {
        if (ask(L"无法将会话写入程序目录。未保存的内容需要另行保存。\n\n要逐个确认保存后退出吗？",
                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            closing = false;
            return false;
        }
        for (int i = 0; i < int(tabs.size()); ++i) {
            auto d = tabs[i].get();
            if (!d->changed() || d->large)
                continue;
            attach(i);
            if (!maybeSave()) {
                closing = false;
                return false;
            }
            discard.push_back(d);
        }
        keep = false;
    }
    if (!endSession) {
        if (!keep && !separate)
            clearSession();
        for (auto d : discard)
            removeDraft(*d);
        if (!separate && (configChanged || isFile(config) || !cfg.history.empty()))
            saveConfig();
        DestroyWindow(win);
    } else
        closing = false;
    return true;
}
} // namespace lp
