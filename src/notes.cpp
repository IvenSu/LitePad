// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <charconv>
#include <imm.h>

namespace lp {
namespace {
// Keep the 1.3.0 heading bit at 4 so existing note and draft records read as level one.
constexpr unsigned boldStyle = 1, italicStyle = 2, headingUnit = 4, headingMask = 12, allStyles = 15;
constexpr size_t maxStoredSpans = 16384;
constexpr string_view bullet = "\xe2\x80\xa2 ";

void appendSpan(vector<NoteSpan>& spans, sptr_t first, sptr_t last, unsigned style) {
    if (!style || first >= last)
        return;
    if (!spans.empty() && spans.back().last == first && spans.back().style == style)
        spans.back().last = last;
    else
        spans.push_back({first, last, style});
}
auto firstSpan(const vector<NoteSpan>& spans, sptr_t pos) {
    return std::lower_bound(spans.begin(), spans.end(), pos,
                            [](const NoteSpan& span, sptr_t edge) { return span.last <= edge; });
}
vector<NoteSpan> clipSpans(const vector<NoteSpan>& spans, sptr_t first, sptr_t last) {
    vector<NoteSpan> clip;
    for (auto at = firstSpan(spans, first); at != spans.end() && at->first < last; ++at)
        appendSpan(clip, std::max(first, at->first), std::min(last, at->last), at->style);
    return clip;
}
void replaceSpans(vector<NoteSpan>& spans, sptr_t first, sptr_t last, sptr_t delta,
                  const vector<NoteSpan>& middle) {
    vector<NoteSpan> result;
    result.reserve(spans.size() + middle.size() + 1);
    for (const auto& span : spans) {
        if (span.first >= first)
            break;
        appendSpan(result, span.first, std::min(span.last, first), span.style);
    }
    for (const auto& span : middle)
        appendSpan(result, span.first, span.last, span.style);
    for (auto at = firstSpan(spans, last); at != spans.end(); ++at)
        appendSpan(result, std::max(last, at->first) + delta, at->last + delta, at->style);
    spans.swap(result);
}
unsigned headingLevel(unsigned style) {
    return (style & headingMask) / headingUnit;
}
unsigned headingLevels(const NoteStyles& note) {
    unsigned levels = 0;
    for (const auto& span : note.spans) {
        const auto level = headingLevel(span.style);
        if (level)
            levels |= 1u << level;
    }
    return levels;
}
bool covers(const vector<NoteSpan>& spans, sptr_t first, sptr_t last, unsigned mask, unsigned value) {
    for (auto at = firstSpan(spans, first); at != spans.end() && at->first < last; ++at) {
        if ((value && at->first > first) || (at->style & mask) != value)
            return false;
        first = at->last;
    }
    return value == 0 || first >= last;
}
unsigned noteFlag(int id) {
    switch (id) {
    case NoteBold:
        return boldStyle;
    case NoteItalic:
        return italicStyle;
    default:
        return 0;
    }
}
std::pair<sptr_t, sptr_t> selectedLines(const App& a) {
    const auto first = a.sci(SCI_GETSELECTIONSTART), last = a.sci(SCI_GETSELECTIONEND);
    return {a.sci(SCI_LINEFROMPOSITION, first), a.sci(SCI_LINEFROMPOSITION, last > first ? last - 1 : last)};
}
std::pair<sptr_t, sptr_t> formatRange(const App& a, bool paragraph, bool includeBreak = false) {
    if (paragraph) {
        auto [firstLine, lastLine] = selectedLines(a);
        auto end =
            includeBreak ? a.sci(SCI_POSITIONFROMLINE, lastLine + 1) : a.sci(SCI_GETLINEENDPOSITION, lastLine);
        return {a.sci(SCI_POSITIONFROMLINE, firstLine), end < 0 ? a.length() : end};
    }
    return {a.sci(SCI_GETSELECTIONSTART), a.sci(SCI_GETSELECTIONEND)};
}
struct ListLine {
    sptr_t start;
    size_t prefix;
    int kind;
};
ListLine listLine(const App& a, sptr_t line) {
    const auto start = a.sci(SCI_GETLINEINDENTPOSITION, line), end = a.sci(SCI_GETLINEENDPOSITION, line);
    if (start == end)
        return {start, 0, 0};
    auto ch = a.sci(SCI_GETCHARAT, start);
    if (static_cast<unsigned char>(ch) == static_cast<unsigned char>(bullet.front()) &&
        end - start >= sptr_t(bullet.size()) && a.text(start, start + bullet.size()) == bullet)
        return {start, bullet.size(), NoteBullet};
    auto pos = start;
    while (pos < end && ch >= '0' && ch <= '9')
        ch = a.sci(SCI_GETCHARAT, ++pos);
    if (pos > start && pos + 1 < end && ch == '.' && a.sci(SCI_GETCHARAT, pos + 1) == ' ')
        return {start, size_t(pos - start + 2), NoteOrdered};
    return {start, 0, 0};
}
string nextListPrefix(const App& a, const ListLine& line) {
    if (line.kind == NoteBullet)
        return string(bullet);
    auto prefix = a.text(line.start, line.start + line.prefix);
    auto digit = prefix.size() - 2;
    while (digit && prefix[digit - 1] == '9')
        prefix[--digit] = '0';
    if (digit)
        ++prefix[digit - 1];
    else
        prefix.insert(prefix.begin(), '1');
    return prefix;
}
void changeList(App& a, int id) {
    auto [first, last] = selectedLines(a);
    const auto anchor = a.sci(SCI_GETANCHOR), caret = a.sci(SCI_GETCURRENTPOS);
    vector<ListLine> lines;
    for (sptr_t line = first; line <= last; ++line) {
        auto entry = listLine(a, line);
        if (first == last || entry.start < a.sci(SCI_GETLINEENDPOSITION, line))
            lines.push_back(entry);
    }
    if (lines.empty())
        return;
    const bool remove =
        std::all_of(lines.begin(), lines.end(), [id](const auto& line) { return line.kind == id; });
    a.sci(SCI_BEGINUNDOACTION);
    // Change prefixes back to front to keep the remaining coordinates stable.
    for (size_t n = lines.size(); n > 0; --n) {
        const auto& line = lines[n - 1];
        string prefix;
        if (!remove)
            prefix = id == NoteBullet ? string(bullet) : std::to_string(n) + ". ";
        a.sci(SCI_SETTARGETRANGE, line.start, line.start + line.prefix);
        a.str(SCI_REPLACETARGET, prefix.size(), prefix.data());
        if (anchor == caret) {
            const auto tail = std::max<sptr_t>(0, caret - line.start - sptr_t(line.prefix));
            const auto position = caret < line.start ? caret : line.start + sptr_t(prefix.size()) + tail;
            a.sci(SCI_SETSEL, position, position);
        }
    }
    a.sci(SCI_ENDUNDOACTION);
    if (anchor != caret) {
        auto from = a.sci(SCI_POSITIONFROMLINE, first), to = a.sci(SCI_GETLINEENDPOSITION, last);
        a.sci(SCI_SETSEL, anchor < caret ? from : to, anchor < caret ? to : from);
    }
}
wstring noteKey(const Tab& tab) {
    return L"Note." + noteFingerprint(utf8(lower(tab.path)));
}
} // namespace

bool App::canFormatNote() const {
    const auto d = active >= 0 && active < int(tabs.size()) ? tabs[active].get() : nullptr;
    return d && d->lang == Plain && !d->readonly && !d->large && !busy;
}
bool App::noteToolActive(int id) const {
    auto flag = noteFlag(id);
    if (!flag || !canFormatNote() || !tabs[active]->note)
        return false;
    auto [first, last] = formatRange(*this, false);
    return first < last && covers(tabs[active]->note->spans, first, last, flag, flag);
}
int App::noteHeadingLevel() const {
    if (!canFormatNote())
        return -1;
    auto [first, last] = formatRange(*this, true);
    const auto& note = tabs[active]->note;
    if (!note || first >= last)
        return 0;
    const auto& spans = note->spans;
    auto at = firstSpan(spans, first);
    unsigned value = at != spans.end() && at->first <= first ? at->style & headingMask : 0;
    return covers(spans, first, last, headingMask, value) ? int(headingLevel(value)) : -1;
}
void App::applyNoteFonts() {
    auto d = current();
    if (!d || !d->note || d->lang != Plain)
        return;
    const auto levels = headingLevels(*d->note);
    const int point = cfg.point;
    const int pointSize[] = {point, point + std::max(4, point / 2), point + std::max(3, point / 3),
                             point + std::max(2, point / 6)};
    for (unsigned id = 1; id <= allStyles; ++id) {
        const auto level = headingLevel(id);
        sci(SCI_STYLESETBOLD, id, cfg.bold || (id & (boldStyle | headingMask)));
        sci(SCI_STYLESETITALIC, id, cfg.italic || (id & italicStyle));
        if (level)
            sci(SCI_STYLESETSIZE, id, levels & (1u << level) ? pointSize[level] : point);
    }
}
void App::paintNoteStyles(sptr_t first, sptr_t last) {
    auto d = current();
    if (!d || !d->note || d->lang != Plain || d->large || first >= last)
        return;
    const auto& spans = d->note->spans;
    sci(SCI_STARTSTYLING, first);
    for (auto at = firstSpan(spans, first); at != spans.end() && at->first < last; ++at) {
        if (at->first > first)
            sci(SCI_SETSTYLING, at->first - first, 0);
        const auto begin = std::max(first, at->first), end = std::min(at->last, last);
        sci(SCI_SETSTYLING, end - begin, at->style);
        first = end;
    }
    if (first < last)
        sci(SCI_SETSTYLING, last - first, 0);
}
void App::formatNote(int id) {
    if (!canFormatNote())
        return;
    if (id == NoteOrdered || id == NoteBullet) {
        changeList(*this, id);
        return;
    }
    const bool paragraph = id >= NoteHeading1 && id <= NoteBody;
    const auto mask = paragraph ? headingMask : noteFlag(id);
    if (!mask)
        return;
    auto [first, last] = formatRange(*this, paragraph, id == NoteBody);
    if (first >= last) {
        if (id != NoteBody)
            notify(paragraph ? L"先在当前行输入标题。" : L"先选中要设置样式的文字。");
        return;
    }
    if (paragraph && id != NoteBody)
        last = formatRange(*this, true, true).second;
    auto d = current();
    const vector<NoteSpan> empty;
    const auto& spans = d->note ? d->note->spans : empty;
    const unsigned value = paragraph ? (id == NoteBody ? 0 : unsigned(id - NoteHeading1 + 1) * headingUnit)
                                     : (covers(spans, first, last, mask, mask) ? 0 : mask);
    if (paragraph && covers(spans, first, last, mask, value))
        return;
    if (!d->note)
        d->note = std::make_unique<NoteStyles>();
    auto& note = *d->note;
    NoteChange change{first, last, clipSpans(note.spans, first, last), {}};
    auto pos = first;
    for (const auto& span : change.before) {
        appendSpan(change.after, pos, span.first, value);
        appendSpan(change.after, span.first, span.last, (span.style & ~mask) | value);
        pos = span.last;
    }
    appendSpan(change.after, pos, last, value);
    auto updated = note.spans;
    replaceSpans(updated, first, last, 0, change.after);
    if (updated.size() > maxStoredSpans) {
        notify(L"该文档的样式片段过多。合并样式后可继续设置。");
        return;
    }
    const int step = int(sci(SCI_GETUNDOCURRENT));
    note.actions.erase(note.actions.lower_bound(step), note.actions.end());
    note.deleted.erase(note.deleted.lower_bound(step), note.deleted.end());
    note.actions.emplace(step, std::move(change));
    sci(SCI_ADDUNDOACTION, step + 1, 0);
    note.spans.swap(updated);
    applyNoteFonts();
    paintNoteStyles(first, last);
    d->dirty = sci(SCI_GETMODIFY) != 0;
    title();
    invalidate();
    mark(true);
}
bool App::continueNoteLine() {
    if (!canFormatNote() || sci(SCI_GETSELECTIONS) != 1 || sci(SCI_SELECTIONISRECTANGLE))
        return false;
    const auto [first, last] = formatRange(*this, false);
    const auto line = sci(SCI_LINEFROMPOSITION, first);
    const auto start = sci(SCI_POSITIONFROMLINE, line);
    const auto list = first == last ? listLine(*this, line) : ListLine{};
    const auto prefixEnd = list.start + sptr_t(list.prefix);
    const bool inList = list.kind && first >= prefixEnd;
    const auto& note = tabs[active]->note;
    const bool heading =
        note && !covers(note->spans, start, sci(SCI_GETLINEENDPOSITION, line), headingMask, 0);
    if (!inList && !heading)
        return false;
    if (auto ime = ImmGetContext(edit)) {
        const bool composing = ImmGetCompositionStringW(ime, GCS_COMPSTR, nullptr, 0) > 0;
        ImmReleaseContext(edit, ime);
        if (composing)
            return false;
    }

    sci(SCI_BEGINUNDOACTION);
    if (inList) {
        const auto end = sci(SCI_GETLINEENDPOSITION, line);
        if (text(prefixEnd, end).find_first_not_of(" \t") == string::npos) {
            sci(SCI_DELETERANGE, list.start, end - list.start);
            sci(SCI_GOTOPOS, list.start);
        } else {
            constexpr string_view endings[] = {"\r\n", "\r", "\n"};
            const auto insertion =
                string(endings[sci(SCI_GETEOLMODE)]) + text(start, list.start) + nextListPrefix(*this, list);
            str(SCI_REPLACESEL, 0, insertion.c_str());
            sci(SCI_SCROLLCARET);
        }
    } else
        sci(SCI_NEWLINE);
    if (heading)
        formatNote(NoteBody);
    sci(SCI_ENDUNDOACTION);
    return true;
}
void App::noteModified(Tab& tab, const SCNotification& n) {
    auto& note = *tab.note;
    const auto flags = n.modificationType;
    const bool undo = flags & SC_PERFORMED_UNDO;
    if (flags & SC_MOD_CONTAINER) {
        auto at = note.actions.find(n.token - 1);
        if (at != note.actions.end()) {
            const auto& change = at->second;
            replaceSpans(note.spans, change.first, change.last, 0, undo ? change.before : change.after);
            applyNoteFonts();
            paintNoteStyles(change.first, change.last);
            invalidate();
            mark(true);
        }
        return;
    }
    if (!(flags & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) || n.length <= 0)
        return;
    const auto first = n.position, last = first + n.length;
    const int step = int(sci(SCI_GETUNDOCURRENT)) - (undo ? 0 : 1);
    if (flags & SC_PERFORMED_USER) {
        note.actions.erase(note.actions.lower_bound(step), note.actions.end());
        note.deleted.erase(note.deleted.lower_bound(step), note.deleted.end());
    }
    const auto levels = headingLevels(note);
    if (flags & SC_MOD_INSERTTEXT) {
        vector<NoteSpan> added;
        if (undo) {
            auto at = note.deleted.find(step);
            if (at != note.deleted.end())
                added = at->second;
        } else {
            const auto at = firstSpan(note.spans, first);
            // New text typed inside a run takes the surrounding style.
            if (at != note.spans.end() && at->first < first)
                added.push_back({first, last, at->style});
        }
        replaceSpans(note.spans, first, first, n.length, added);
        paintNoteStyles(first, last);
    } else {
        if ((flags & SC_PERFORMED_USER) && step >= 0) {
            auto removed = clipSpans(note.spans, first, last);
            if (!removed.empty())
                note.deleted.emplace(step, std::move(removed));
        }
        replaceSpans(note.spans, first, last, -n.length, {});
    }
    if (levels != headingLevels(note))
        applyNoteFonts();
}

wstring noteFingerprint(string_view content) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : content) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return to_wstring(content.size()) + L"-" + to_wstring(hash);
}
wstring encodeNoteSpans(const vector<NoteSpan>& spans) {
    wstring value;
    for (const auto& span : spans)
        value += to_wstring(span.first) + L"," + to_wstring(span.last) + L"," + to_wstring(span.style) + L";";
    return value;
}
std::unique_ptr<NoteStyles> decodeNoteSpans(const wstring& spans, string_view content) {
    if (spans.empty() || spans.size() > maxStoredSpans * 32)
        return {};
    auto value = utf8(spans);
    const char* pos = value.data();
    const char* end = pos + value.size();
    auto next = [&](char separator, auto& number) {
        auto parsed = std::from_chars(pos, end, number);
        if (parsed.ec != std::errc() || parsed.ptr == end || *parsed.ptr != separator)
            return false;
        pos = parsed.ptr + 1;
        return true;
    };
    auto note = std::make_unique<NoteStyles>();
    const auto limit = sptr_t(content.size());
    auto boundary = [&](sptr_t index) { return index == limit || (content[index] & 0xc0) != 0x80; };
    sptr_t previous = 0;
    while (pos < end) {
        NoteSpan span{};
        if (!next(',', span.first) || !next(',', span.last) || !next(';', span.style) ||
            span.first < previous || span.last <= span.first || span.last > limit || !span.style ||
            span.style > allStyles || !boundary(span.first) || !boundary(span.last) ||
            note->spans.size() >= maxStoredSpans)
            return {};
        appendSpan(note->spans, span.first, span.last, span.style);
        previous = span.last;
    }
    return note;
}
void App::loadNote(Tab& tab, string_view content, const Ini* state) {
    if (content.empty() || tab.large || tab.readonly || tab.path.empty())
        return;
    Ini local;
    if (!state && !readState(local))
        return;
    const auto& notes = state ? *state : local;
    auto key = noteKey(tab);
    auto spans = notes.get(key, L"Spans");
    if (!spans.empty() && notes.get(key, L"Path") == lower(tab.path) &&
        notes.get(key, L"Fingerprint") == noteFingerprint(content))
        tab.note = decodeNoteSpans(spans, content);
}
bool App::saveNote(const Tab& tab, string_view content) {
    if (!tab.note)
        return true;
    const auto key = noteKey(tab);
    return updateState([&](Ini& notes) {
        if (tab.note->spans.empty())
            return notes.data.erase(key) != 0;
        notes.put(key, L"Path", lower(tab.path));
        notes.put(key, L"Fingerprint", noteFingerprint(content));
        notes.put(key, L"Spans", encodeNoteSpans(tab.note->spans));
        return true;
    });
}
} // namespace lp
