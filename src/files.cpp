// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <thread>
#include <bit>
namespace lp {
static const wchar_t filters[] =
    L"文本文件 (*.txt;*.log)\0*.txt;*.log\0所有文件 "
    L"(*.*)\0*.*\0代码与配置文件\0*.md;*.json;*.ini;*.xml;*.yaml;*.cpp;*.py;*.html;*.js;*.css;*.sql;*.ps1\0";
// The shell's common file picker is only needed after an explicit open/save-as.
static bool fileDialog(OPENFILENAMEW& of, bool save) {
    ShellScope shell;
    static HMODULE lib = LoadLibraryExW(L"comdlg32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Picker = BOOL(WINAPI*)(OPENFILENAMEW*);
    auto fn = lib ? std::bit_cast<Picker>(GetProcAddress(lib, save ? "GetSaveFileNameW" : "GetOpenFileNameW"))
                  : nullptr;
    if (!fn)
        app.ask(L"无法加载 Windows 文件对话框。", MB_ICONERROR);
    return fn && fn(&of);
}
void App::openDialog() {
    vector<wchar_t> names(65536, 0);
    OPENFILENAMEW of{sizeof(of)};
    of.hwndOwner = win;
    of.lpstrFilter = filters;
    of.nFilterIndex = 2;
    of.lpstrFile = names.data();
    of.nMaxFile = DWORD(names.size());
    of.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR |
               OFN_HIDEREADONLY;
    if (!fileDialog(of, false))
        return;
    wstring first(names.data());
    auto p = names.data() + first.size() + 1;
    if (!*p)
        open({first});
    else
        for (; *p; p += wcslen(p) + 1)
            open({first + L"\\" + p});
}
static bool loadWorker(App& a, const Request& r, Loaded& f, sptr_t& doc) {
    // The transient loader factory keeps the active document's fold and view state intact.
    HWND factory = !a.current() ? a.edit
                                : CreateWindowExW(0, L"Scintilla", L"", WS_CHILD, 0, 0, 0, 0, a.win, nullptr,
                                                  a.instance, nullptr);
    if (!factory) {
        f.error = L"无法初始化文本加载器。";
        return false;
    }
    Progress progress;
    auto limits = a.cfg.limits;
    const auto size = fileSize(r.path);
    auto task = [&]() {
        auto release = [](Scintilla::ILoader* loader) { loader->Release(); };
        std::unique_ptr<Scintilla::ILoader, decltype(release)> loader(nullptr, release);
        auto append = [&](size_t capacity, string_view chunk, bool large) {
            if (!loader)
                loader.reset(reinterpret_cast<Scintilla::ILoader*>(
                    SendMessageW(factory, SCI_CREATELOADER, capacity,
                                 large ? SC_DOCUMENTOPTION_STYLES_NONE : SC_DOCUMENTOPTION_DEFAULT)));
            return loader && (chunk.empty() || loader->AddData(chunk.data(), chunk.size()) == SC_STATUS_OK);
        };
        try {
            std::optional<Loaded> streamed;
            if (shouldStream(size, limits))
                streamed = readLargeUtf8(r.path, r.encoding, limits, progress,
                                         [&](size_t n, string_view chunk) { return append(n, chunk, true); });
            if (streamed) {
                f = std::move(*streamed);
            } else {
                // A later non-UTF-8 chunk can require a different encoding for the whole file.
                loader.reset();
                progress.percent = 0;
                f = readText(r.path, r.encoding, limits, &progress);
                if (!f.error.empty() || progress.cancel)
                    return;
                if (f.text.empty() && !append(0, {}, f.large)) {
                    f.error = L"无法分配文档内存。";
                    return;
                }
                for (size_t i = 0; i < f.text.size() && !progress.cancel;) {
                    size_t n = std::min<size_t>(1 << 20, f.text.size() - i);
                    if (!append(f.text.size(), string_view(f.text).substr(i, n), f.large)) {
                        f.error = L"内存不足，无法完整载入文件。";
                        return;
                    }
                    i += n;
                    progress.percent = 72 + int(28 * i / f.text.size());
                }
            }
            if (!progress.cancel && f.error.empty())
                doc = reinterpret_cast<sptr_t>(loader.release()->ConvertToDocument());
        } catch (...) {
            f.error = L"内存不足或读取失败。";
        }
    };
    if (size < 1024 * 1024)
        task();
    else {
        a.busy = true;
        a.progress = &progress;
        a.pendingName = leaf(r.path);
        a.layout();
        a.invalidate();
        EnableWindow(a.edit, FALSE);
        if (a.search.win)
            EnableWindow(a.search.win, FALSE);
        std::atomic<bool> done = false;
        try {
            std::thread worker([&] {
                task();
                done = true;
                PostMessageW(a.win, WM_NULL, 0, 0);
            });
            int last = -1;
            while (!done) {
                MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                MSG m{};
                while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                    if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
                        progress.cancel = true;
                        continue;
                    }
                    if (m.message == WM_QUIT) {
                        progress.cancel = true;
                        PostQuitMessage(int(m.wParam));
                        break;
                    }
                    TranslateMessage(&m);
                    DispatchMessageW(&m);
                }
                if (last != progress.percent) {
                    last = progress.percent;
                    a.invalidate(true);
                }
            }
            worker.join();
        } catch (...) {
            f.error = L"无法创建文件加载线程。";
        }
        a.busy = false;
        a.progress = nullptr;
        EnableWindow(a.edit, TRUE);
        if (a.search.win)
            EnableWindow(a.search.win, TRUE);
        a.layout();
        a.invalidate();
        SetFocus(a.edit);
        if (!a.queue.empty())
            PostMessageW(a.win, msgOpen, 0, 0);
    }
    if (factory != a.edit)
        DestroyWindow(factory);
    if (progress.cancel) {
        if (doc)
            a.sci(SCI_RELEASEDOCUMENT, 0, doc);
        doc = 0;
        f.error = L"已取消";
    }
    return doc != 0;
}
bool App::open(const Request& req, bool reload, bool restoring, const Ini* state) {
    if (busy)
        return false;
    Request r{full(req.path), req.encoding};
    if (r.path.empty())
        return false;
    if (!reload && !restoring) {
        for (size_t i = 0; i < tabs.size(); ++i)
            if (!lstrcmpiW(tabs[i]->path.c_str(), r.path.c_str())) {
                attach(int(i));
                return true;
            }
    }
    if (!isFile(r.path)) {
        if (!restoring && !reload && GetFileAttributesW(r.path.c_str()) == INVALID_FILE_ATTRIBUTES &&
            GetLastError() == ERROR_FILE_NOT_FOUND) {
            if (ask(L"文件不存在。要新建此文件吗？\n\n" + r.path, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                blank(r.path);
                return true;
            }
        } else if (!restoring)
            ask(L"无法打开此文件。\n\n" + r.path, MB_OK | MB_ICONWARNING);
        return false;
    }
    if (reload && current() && current()->changed() &&
        ask(L"重新加载将丢弃此标签的未保存修改。继续吗？", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
        return false;
    Loaded f;
    sptr_t doc = 0;
    if (!loadWorker(*this, r, f, doc)) {
        if (!restoring && f.error != L"已取消")
            ask(leaf(r.path) + L"\n\n" + f.error, MB_OK | MB_ICONERROR);
        return false;
    }
    bool ro = f.binary || f.lossy;
    if (ro && (restoring || ask((f.binary ? L"疑似二进制文件。" : L"部分字符无法无损解码。") +
                                    wstring(L"要以只读方式查看吗？\n\n") + leaf(r.path),
                                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)) {
        sci(SCI_RELEASEDOCUMENT, 0, doc);
        return false;
    }
    auto d = std::make_unique<Tab>();
    d->doc = doc;
    d->fmt = f.format;
    d->stamp = d->seen = f.stamp;
    d->large = f.large;
    d->readonly = ro;
    d->path = r.path;
    // The decoded buffer is contiguous and strictly UTF-8, so count once before releasing it.
    d->lang = f.large ? Plain : detectLanguage(r.path, f.text);
    if (!f.large)
        d->chars = countUtf8(f.text);
    if (d->lang == Plain)
        loadNote(*d, f.text, state);
    string().swap(f.text);
    bool reuse = !restoring && tabs.size() == 1 && current() && current()->path.empty() &&
                 !current()->changed() && !length();
    if ((reload || reuse) && current()) {
        saveView();
        auto old = std::move(tabs[active]);
        if (reload) {
            d->pos = old->pos;
            d->anchor = old->anchor;
            d->first = old->first;
            d->x = old->x;
        }
        tabs[active] = std::move(d);
        attach(active, true);
        sci(SCI_RELEASEDOCUMENT, 0, old->doc);
        removeDraft(*old);
    } else
        addTab(std::move(d));
    if (!restoring)
        remember(r.path);
    if (f.large)
        notify(L"大文件保护已开启，已暂停高亮、折叠和自动换行。");
    return true;
}
bool App::save(bool as, Encoding target) {
    auto d = current();
    if (!d || busy)
        return false;
    wstring path = d->path;
    if (d->readonly) {
        notify(L"只读文本不能直接写回。请重新选择文件编码。");
        return false;
    }
    if (!as && !path.empty() && modified(path) != d->stamp) {
        int choice = ask(L"磁盘上的文件已发生变化或被移走。\n\n选择“是”覆盖磁盘文件，选择“否”另存为。",
                         MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON3);
        if (choice == IDCANCEL)
            return false;
        if (choice == IDNO)
            as = true;
    }
    if (as || path.empty()) {
        vector<wchar_t> name(32768, 0);
        if (!path.empty())
            lstrcpynW(name.data(), path.c_str(), int(name.size()));
        OPENFILENAMEW of{sizeof(of)};
        of.hwndOwner = win;
        of.lpstrFilter = filters;
        of.lpstrFile = name.data();
        of.nMaxFile = DWORD(name.size());
        of.nFilterIndex = path.empty() ? 1 : 2;
        of.lpstrDefExt = L"txt";
        of.Flags =
            OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_NOREADONLYRETURN;
        if (!fileDialog(of, true))
            return false;
        path = full(name.data());
        for (auto& t : tabs)
            if (t.get() != d && !lstrcmpiW(t->path.c_str(), path.c_str())) {
                ask(L"此文件已在另一个标签中打开，请选择其他名称。", MB_OK | MB_ICONWARNING);
                return false;
            }
    }
    auto fmt = d->fmt;
    if (target != Auto) {
        fmt.enc = target;
        fmt.bom = target == UTF16LE || target == UTF16BE || target == UTF8BOM;
    }
    string data, decoded;
    try {
        if (fmt.enc == UTF8)
            data = text();
        else {
            decoded = text();
            if (!encode(decoded, fmt, data)) {
                if (ask(L"所选编码无法完整表示当前内容。改用 UTF-8 保存吗？", MB_YESNO | MB_ICONWARNING) !=
                    IDYES)
                    return false;
                fmt.enc = UTF8;
                fmt.bom = false;
                data = std::move(decoded);
            }
        }
    } catch (...) {
        ask(L"没有足够的内存保存文件。", MB_OK | MB_ICONERROR);
        return false;
    }
    auto error = writeSafe(path, data);
    if (error == ERROR_ACCESS_DENIED && !admin &&
        ask(L"需要管理员权限才能保存到此位置。\n\n" + path + L"\n\n是否请求权限？",
            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
        if (!saveElevated(win, path, data)) {
            notify(L"未完成提权保存，内容仍在编辑器中。");
            return false;
        }
        error = 0;
    }
    if (error) {
        ask(L"未能保存文件。可使用“另存为”选择其他位置。\n\n" + path + L"\n" + errorText(error),
            MB_OK | MB_ICONERROR);
        return false;
    }
    bool renamed = d->path != path;
    d->path = path;
    d->stamp = d->seen = modified(path);
    d->fmt = fmt;
    try {
        if (!saveNote(*d, fmt.enc == UTF8 ? string_view(data) : string_view(decoded))) {
            d->unsaved = true;
            title();
            mark(true);
            notify(L"正文已保存，样式写入失败。请检查 LitePad 目录的写入权限后重试。");
            return false;
        }
    } catch (...) {
        d->unsaved = true;
        title();
        mark(true);
        notify(L"正文已保存，样式暂存于当前窗口。");
        return false;
    }
    d->dirty = d->unsaved = false;
    sci(SCI_SETSAVEPOINT);
    removeDraft(*d);
    remember(path);
    if (renamed && !d->large)
        setLanguage(detectLanguage(path, text(0, std::min<sptr_t>(length(), 128))));
    title();
    mark();
    invalidate();
    if (cfg.restore && !separate && !initializing)
        snapshot();
    return true;
}
bool App::maybeSave() {
    auto d = current();
    if (!d || !d->changed())
        return true;
    int answer = ask(L"是否保存对“" + d->title() + L"”的修改？", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDYES)
        return save();
    return answer == IDNO;
}
void App::external() {
    if (checking || initializing || closing || busy || !current() || !IsWindowEnabled(win))
        return;
    checking = true;
    auto d = current();
    if (!d->path.empty()) {
        auto stamp = modified(d->path);
        if (stamp != d->seen) {
            d->seen = stamp;
            if (!stamp) {
                d->unsaved = true;
                mark(true);
                title();
                invalidate();
                notify(L"原文件已被移动或删除。可保存为新文件。");
            } else if (ask(L"“" + d->title() + L"”已被其他程序修改。是否从磁盘重新加载？",
                           MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                open({d->path}, true);
            }
        }
    }
    checking = false;
}
} // namespace lp
