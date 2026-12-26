// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "core.h"
#include <bit>
#include <cwctype>
#include <emmintrin.h>

namespace lp {
wstring full(wstring path) {
    if (path.empty())
        return {};
    wchar_t small[MAX_PATH];
    DWORD n = GetFullPathNameW(path.c_str(), MAX_PATH, small, nullptr);
    if (n && n < MAX_PATH)
        return wstring(small, n);
    if (n < MAX_PATH || n > 32768)
        return path;
    wstring longPath(n, 0);
    n = GetFullPathNameW(path.c_str(), DWORD(longPath.size()), longPath.data(), nullptr);
    if (!n || n >= longPath.size())
        return path;
    longPath.resize(n);
    return longPath;
}
wstring folder(const wstring& p) {
    return p.substr(0, p.find_last_of(L"\\/") + 1);
}
wstring leaf(const wstring& p) {
    return p.substr(p.find_last_of(L"\\/") + 1);
}
const wstring& exePath() {
    static const wstring path = [] {
        wchar_t small[MAX_PATH];
        DWORD n = GetModuleFileNameW(nullptr, small, MAX_PATH);
        if (n < MAX_PATH)
            return wstring(small, n);
        wstring fullPath(32768, 0);
        n = GetModuleFileNameW(nullptr, fullPath.data(), DWORD(fullPath.size()));
        fullPath.resize(n < fullPath.size() ? n : 0);
        return fullPath;
    }();
    return path;
}
wstring lower(wstring s) {
    if (!s.empty())
        CharLowerBuffW(s.data(), DWORD(s.size()));
    return s;
}
wstring quote(const wstring& s) {
    return L"\"" + s + L"\"";
}
wstring errorText(DWORD code) {
    wchar_t buf[600]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, buf, 600,
                   nullptr);
    return *buf ? buf : L"Windows 错误 " + to_wstring(code);
}
wstring wide(string_view s, UINT cp, bool strict) {
    if (s.empty() || s.size() > INT_MAX)
        return {};
    const DWORD flags = strict ? MB_ERR_INVALID_CHARS : 0;
    int n = MultiByteToWideChar(cp, flags, s.data(), int(s.size()), nullptr, 0);
    wstring out(n, 0);
    if (n && !MultiByteToWideChar(cp, flags, s.data(), int(s.size()), out.data(), n))
        return {};
    return out;
}
static string narrow(wstring_view s, UINT cp) {
    if (s.empty() || s.size() > INT_MAX)
        return {};
    DWORD flags = (cp == CP_UTF8 || cp == 54936) ? WC_ERR_INVALID_CHARS : 0;
    int n = WideCharToMultiByte(cp, flags, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    string out(n, 0);
    if (n && !WideCharToMultiByte(cp, flags, s.data(), int(s.size()), out.data(), n, nullptr, nullptr))
        return {};
    return out;
}
string utf8(wstring_view s) {
    return narrow(s, CP_UTF8);
}
bool isFile(const wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static uint64_t stampOf(FILETIME f) {
    return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}
uint64_t modified(const wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) ? stampOf(a.ftLastWriteTime) : 0;
}
uint64_t fileSize(const wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)
               ? (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow
               : 0;
}
static bool ascii(string_view data) {
    constexpr uint64_t highBits = 0x8080808080808080ull;
    while (data.size() >= sizeof(uint64_t)) {
        uint64_t word;
        memcpy(&word, data.data(), sizeof(word));
        if (word & highBits)
            return false;
        data.remove_prefix(sizeof(word));
    }
    return std::none_of(data.begin(), data.end(), [](unsigned char c) { return c >= 0x80; });
}
static bool continuation(unsigned char c) {
    return (c & 0xc0) == 0x80;
}
i64 countUtf8(string_view text) {
    return std::count_if(text.begin(), text.end(), [](unsigned char c) { return !continuation(c); });
}
bool validUtf8(string_view s) {
    while (!s.empty()) {
        size_t n = std::min<size_t>(1 << 20, s.size());
        if (n < s.size())
            while (n && continuation(s[n]))
                --n;
        if (!n || (!ascii(s.substr(0, n)) &&
                   !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(n), nullptr, 0)))
            return false;
        s.remove_prefix(n);
    }
    return true;
}
namespace {
struct LineScan {
    size_t count[3]{};
    size_t previousBytes = 0, longest = 0;
    bool trailingCr = false;

    void add(string_view text) {
        if (text.empty())
            return;
        size_t start = 0;
        if (trailingCr && text.front() == '\n') {
            --count[1];
            ++count[0];
            start = 1;
        }
        auto lineEnd = [&](size_t i) {
            if (i < start)
                return; // The LF was already consumed as part of a CRLF pair.
            const char c = text[i];
            longest = std::max(longest, previousBytes + i - start);
            previousBytes = 0;
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
                ++count[0];
                ++i;
            } else
                ++count[c == '\r' ? 1 : 2];
            start = i + 1;
        };
        size_t i = start;
        const auto cr = _mm_set1_epi8('\r'), lf = _mm_set1_epi8('\n');
        for (; i + sizeof(__m128i) <= text.size(); i += sizeof(__m128i)) {
            const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i*>(text.data() + i));
            const auto breaks = _mm_or_si128(_mm_cmpeq_epi8(bytes, cr), _mm_cmpeq_epi8(bytes, lf));
            unsigned mask = _mm_movemask_epi8(breaks);
            while (mask) {
                lineEnd(i + std::countr_zero(mask));
                mask &= mask - 1;
            }
        }
        for (; i < text.size(); ++i)
            if (text[i] == '\r' || text[i] == '\n')
                lineEnd(i);
        previousBytes += text.size() - start;
        trailingCr = text.back() == '\r';
    }
    void finish(Format& f, bool& large, int limit) const {
        large |= std::max(longest, previousBytes) > size_t(limit);
        if (count[0] + count[1] + count[2])
            f.eol = int(std::max_element(count, count + 3) - count);
        f.mixed = (!!count[0] + !!count[1] + !!count[2]) > 1;
    }
};
struct EncodingProbe {
    Encoding encoding;
    size_t skip = 0;
    bool binary = false;
};
EncodingProbe probeEncoding(string_view prefix, size_t size, Encoding forced) {
    Encoding tag = Auto;
    size_t skip = 0;
    if (prefix.starts_with("\xef\xbb\xbf")) {
        tag = UTF8BOM;
        skip = 3;
    } else if (prefix.starts_with("\xff\xfe")) {
        tag = UTF16LE;
        skip = 2;
    } else if (prefix.starts_with("\xfe\xff")) {
        tag = UTF16BE;
        skip = 2;
    }
    size_t sample = std::min<size_t>(4096, prefix.size());
    size_t zeros[2]{};
    for (size_t i = 0; i < sample; ++i)
        if (!prefix[i])
            ++zeros[i & 1];
    Encoding enc = forced == Auto ? tag : forced;
    if (enc == Auto && sample >= 2 && size % 2 == 0) {
        if (zeros[1] > sample / 12 && zeros[1] > zeros[0] * 4)
            enc = UTF16LE;
        else if (zeros[0] > sample / 12 && zeros[0] > zeros[1] * 4)
            enc = UTF16BE;
    }
    if (tag == UTF8BOM && enc == UTF8)
        enc = UTF8BOM;
    bool binary = enc != UTF16LE && enc != UTF16BE && zeros[0] + zeros[1] > sample / 32;
    return {enc, tag == enc ? skip : 0, binary};
}
} // namespace

void inspectLines(string_view text, Format& f, bool& large, int limit) {
    LineScan scan;
    scan.add(text);
    scan.finish(f, large, limit);
}
static bool decode(string& bytes, Loaded& out, Encoding forced, bool ansi) {
    const auto probe = probeEncoding(bytes, bytes.size(), forced);
    auto enc = probe.encoding;
    string_view s(bytes);
    s.remove_prefix(probe.skip);
    if (enc == Auto)
        enc = validUtf8(s) ? UTF8 : (ansi ? ANSI : GB18030);
    else if ((enc == UTF8 || enc == UTF8BOM) && !validUtf8(s))
        return false;
    out.format.enc = enc;
    out.format.bom = probe.skip != 0;
    out.binary = probe.binary;
    if (enc == UTF8 || enc == UTF8BOM) {
        if (probe.skip)
            bytes.erase(0, probe.skip);
        out.text = std::move(bytes);
        return true;
    }
    wstring w;
    if (enc == UTF16LE || enc == UTF16BE) {
        if (s.size() % 2)
            return false;
        w.resize(s.size() / 2);
        if (!s.empty())
            memcpy(w.data(), s.data(), s.size());
        if (enc == UTF16BE)
            for (auto& c : w)
                c = wchar_t((c << 8) | (c >> 8));
    } else {
        UINT cp = enc == ANSI ? GetACP() : 54936;
        w = wide(s, cp, true);
        if (!s.empty() && w.empty()) {
            w = wide(s, cp, false);
            out.lossy = true;
        }
    }
    out.text = utf8(w);
    return s.empty() || !out.text.empty();
}
bool shouldStream(uint64_t size, const Limits& limits) {
    return size > uint64_t(limits.mb) * 1024 * 1024;
}
namespace {
constexpr DWORD readBlock = 1 << 20;
struct TextInput {
    Handle file;
    Loaded& result;
    size_t size = 0;

    TextInput(const wstring& path, Loaded& out)
        : file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)),
          result(out) {
        LARGE_INTEGER fileSize{};
        FILETIME time{};
        if (!file || !GetFileSizeEx(file.h, &fileSize) || !GetFileTime(file.h, nullptr, nullptr, &time)) {
            result.error = errorText(GetLastError());
            return;
        }
        if (fileSize.QuadPart < 0 || uint64_t(fileSize.QuadPart) > maxFile) {
            result.error = L"此文件超过 1 GB 的打开上限。";
            return;
        }
        size = size_t(fileSize.QuadPart);
        result.stamp = stampOf(time);
    }
    bool read(char* dest, DWORD count, Progress* progress) {
        while (count) {
            if (progress && progress->cancel) {
                result.error = L"已取消";
                return false;
            }
            DWORD got = 0;
            if (!ReadFile(file.h, dest, count, &got, nullptr) || !got) {
                result.error = L"读文件失败，文件可能已被其他程序更改。";
                return false;
            }
            dest += got;
            count -= got;
        }
        return true;
    }
    bool unchanged() {
        LARGE_INTEGER after{};
        FILETIME time{};
        if (GetFileSizeEx(file.h, &after) && after.QuadPart == i64(size) &&
            GetFileTime(file.h, nullptr, nullptr, &time) && stampOf(time) == result.stamp)
            return true;
        result.error = L"文件在加载期间发生变化，请重试。";
        return false;
    }
};
// Only the last code point can be incomplete. Validation still rejects malformed sequences.
size_t completePrefix(string_view data) {
    size_t start = data.size() - 1;
    while (start && data.size() - start < 4 && continuation(data[start]))
        --start;
    const auto lead = static_cast<unsigned char>(data[start]);
    size_t expected = lead >= 0xf0 && lead <= 0xf4   ? 4
                      : lead >= 0xe0 && lead <= 0xef ? 3
                      : lead >= 0xc2 && lead <= 0xdf ? 2
                                                     : 1;
    return start + expected > data.size() ? start : data.size();
}
} // namespace

std::optional<Loaded> readLargeUtf8(const wstring& path, Encoding forced, Limits limits, Progress& progress,
                                    const Utf8Writer& write) {
    if (forced != Auto && forced != UTF8 && forced != UTF8BOM)
        return {};
    Loaded out;
    TextInput input(path, out);
    if (!out.error.empty())
        return out;
    if (!shouldStream(input.size, limits))
        return {};
    out.large = true;

    auto buffer = std::make_unique_for_overwrite<char[]>(readBlock + 3);
    size_t offset = 0, carry = 0;
    EncodingProbe probe{};
    LineScan scan;
    while (offset < input.size) {
        DWORD count = DWORD(std::min<size_t>(readBlock, input.size - offset));
        if (!input.read(buffer.get() + carry, count, &progress))
            return out;
        string_view data(buffer.get(), carry + count);
        if (offset == 0) {
            probe = probeEncoding(data, input.size, forced);
            if (probe.encoding == UTF16LE || probe.encoding == UTF16BE)
                return {};
            out.format.enc = probe.encoding == Auto ? UTF8 : probe.encoding;
            out.format.bom = probe.skip != 0;
            out.binary = probe.binary;
            data.remove_prefix(probe.skip);
        }
        offset += count;
        size_t complete = offset < input.size ? completePrefix(data) : data.size();
        auto chunk = data.substr(0, complete);
        if (!validUtf8(chunk)) {
            if (probe.encoding == Auto)
                return {};
            out.error = L"内容与所选编码不符。请使用其他编码重新打开。";
            return out;
        }
        if (progress.cancel) {
            out.error = L"已取消";
            return out;
        }
        scan.add(chunk);
        if (!write(input.size - probe.skip, chunk)) {
            out.error = L"内存不足，无法完整载入文件。";
            return out;
        }
        carry = data.size() - complete;
        if (carry)
            memmove(buffer.get(), data.data() + complete, carry);
        progress.percent = int(100 * offset / input.size);
    }
    if (input.unchanged())
        scan.finish(out.format, out.large, limits.line);
    return out;
}
Loaded readText(const wstring& path, Encoding forced, Limits limits, Progress* progress) {
    Loaded out;
    TextInput input(path, out);
    if (!out.error.empty())
        return out;
    out.large = shouldStream(input.size, limits);
    string bytes(input.size, 0);
    size_t pos = 0;
    while (pos < bytes.size()) {
        DWORD count = DWORD(std::min<size_t>(readBlock, bytes.size() - pos));
        if (!input.read(bytes.data() + pos, count, progress))
            return out;
        pos += count;
        if (progress)
            progress->percent = int(45 * pos / bytes.size());
    }
    if (!input.unchanged())
        return out;
    input.file.close();
    if (!decode(bytes, out, forced, limits.fallbackAnsi)) {
        out.error = L"内容与所选编码不符。请使用其他编码重新打开。";
        return out;
    }
    if (progress)
        progress->percent = 62;
    inspectLines(out.text, out.format, out.large, limits.line);
    if (out.text.size() > INT_MAX)
        out.error = L"转换后的文本过大。";
    if (progress)
        progress->percent = 72;
    return out;
}
bool encode(string_view s, Format f, string& bytes) {
    bytes.clear();
    if (f.enc == UTF8 || f.enc == UTF8BOM) {
        if (f.enc == UTF8BOM)
            bytes = "\xef\xbb\xbf";
        bytes.append(s);
        return true;
    }
    auto w = wide(s, CP_UTF8, true);
    if (!s.empty() && w.empty())
        return false;
    if (f.enc == UTF16LE || f.enc == UTF16BE) {
        if (f.bom)
            bytes = f.enc == UTF16LE ? "\xff\xfe" : "\xfe\xff";
        if (f.enc == UTF16BE)
            for (auto& c : w)
                c = wchar_t((c << 8) | (c >> 8));
        bytes.append(reinterpret_cast<const char*>(w.data()), w.size() * 2);
        return true;
    }
    UINT cp = f.enc == ANSI ? GetACP() : 54936;
    bytes = narrow(w, cp);
    return wide(bytes, cp) == w;
}
static DWORD writeHandle(HANDLE h, string_view s) {
    while (!s.empty()) {
        DWORD n = 0;
        if (!WriteFile(h, s.data(), DWORD(std::min<size_t>(s.size(), 1 << 20)), &n, nullptr))
            return GetLastError();
        if (!n)
            return ERROR_WRITE_FAULT;
        s.remove_prefix(n);
    }
    if (!SetEndOfFile(h) || !FlushFileBuffers(h))
        return GetLastError();
    return ERROR_SUCCESS;
}
DWORD writeSafe(const wstring& path, string_view bytes) {
    // Never truncate the original before the replacement or a verified backup exists.
    static std::atomic<unsigned> seq{0};
    auto temp = folder(path) + L".LitePad-" + to_wstring(GetCurrentProcessId()) + L"-" +
                to_wstring(GetTickCount64()) + L"-" + to_wstring(++seq);
    wstring spare = temp + L".bak";
    temp += L".tmp";
    DWORD attrs = GetFileAttributesW(path.c_str());
    bool exists = attrs != INVALID_FILE_ATTRIBUTES;
    if (exists && (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)))
        return ERROR_ACCESS_DENIED;
    Handle f(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!f)
        return GetLastError();
    DWORD e = writeHandle(f.h, bytes);
    f.close();
    if (e) {
        DeleteFileW(temp.c_str());
        return e;
    }
    if (!exists) {
        if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH))
            return 0;
        e = GetLastError();
        DeleteFileW(temp.c_str());
        return e;
    }
    bool link = !!(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
    {
        Handle orig(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                0, nullptr));
        BY_HANDLE_FILE_INFORMATION info{};
        if (!orig || !GetFileInformationByHandle(orig.h, &info)) {
            e = GetLastError();
            DeleteFileW(temp.c_str());
            return e;
        }
        link |= info.nNumberOfLinks > 1;
    }
    if (!link && ReplaceFileW(path.c_str(), temp.c_str(), nullptr, 0, nullptr, nullptr))
        return 0;
    if (!isFile(path)) { // Preserve the staged data if ReplaceFile failed partway through.
        if (isFile(temp) && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH))
            return 0;
        return ERROR_UNABLE_TO_MOVE_REPLACEMENT;
    }
    if (!CopyFileW(path.c_str(), spare.c_str(), TRUE)) {
        e = GetLastError();
        DeleteFileW(temp.c_str());
        return e;
    }
    Handle dst(CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
    bool opened = bool(dst);
    e = opened ? writeHandle(dst.h, bytes) : GetLastError();
    dst.close();
    if (!opened || !e || CopyFileW(spare.c_str(), path.c_str(), FALSE))
        DeleteFileW(spare.c_str());
    DeleteFileW(temp.c_str());
    return e;
}
wstring Ini::get(const wstring& g, const wstring& k, wstring def) const {
    auto s = data.find(g);
    if (s == data.end())
        return def;
    auto it = s->second.find(k);
    return it == s->second.end() ? def : it->second;
}
i64 Ini::number(const wstring& g, const wstring& k, i64 def, i64 lo, i64 hi) const {
    auto v = get(g, k);
    if (v.empty())
        return def;
    wchar_t* end = nullptr;
    auto n = wcstoll(v.c_str(), &end, 10);
    return !end || *end || n < lo || n > hi ? def : n;
}
void Ini::put(const wstring& g, const wstring& k, const wstring& v) {
    if (v.find_first_of(L"\r\n") == wstring::npos)
        data[g][k] = v;
}
void Ini::put(const wstring& g, const wstring& k, i64 v) {
    put(g, k, to_wstring(v));
}
static constexpr auto maxIniBytes = 32ull * 1024 * 1024;
bool Ini::read(const wstring& path) {
    data.clear();
    if (!isFile(path) || fileSize(path) > maxIniBytes)
        return false;
    auto f = readText(path, UTF8);
    if (!f.error.empty())
        return false;
    auto s = wide(f.text);
    wstring group;
    for (size_t p = 0; p < s.size();) {
        auto q = s.find_first_of(L"\r\n", p);
        wstring line = s.substr(p, q - p);
        p = q == wstring::npos ? s.size() : q + 1;
        if (line.empty() || line[0] == L';' || line[0] == L'#')
            continue;
        if (line[0] == L'[' && line.back() == L']')
            group = line.substr(1, line.size() - 2);
        else if (auto eq = line.find(L'='); eq != wstring::npos)
            data[group][line.substr(0, eq)] = line.substr(eq + 1);
    }
    return true;
}
bool Ini::write(const wstring& path) const {
    wstring s;
    for (auto& [g, m] : data) {
        s += L"[" + g + L"]\r\n";
        for (auto& [k, v] : m)
            s += k + L"=" + v + L"\r\n";
        s += L"\r\n";
    }
    const auto bytes = utf8(s);
    return bytes.size() <= maxIniBytes && !writeSafe(path, bytes);
}
static size_t prefix(string_view s) {
    for (auto p : {"https://", "http://", "mailto:", "www."}) {
        size_t n = strlen(p);
        if (s.size() >= n && !_strnicmp(s.data(), p, n))
            return n;
    }
    return 0;
}
vector<Url> links(string_view s) {
    vector<Url> result;
    for (size_t i = 0; i < s.size(); ++i) {
        if (!strchr("hHwWmM", s[i]) || !s[i])
            continue;
        if (i && ((s[i - 1] >= 'a' && s[i - 1] <= 'z') || (s[i - 1] >= 'A' && s[i - 1] <= 'Z') ||
                  strchr("0123456789_./\\@", s[i - 1])))
            continue;
        size_t n = prefix(s.substr(i));
        if (!n)
            continue;
        size_t j = i + n;
        int paren = 0, square = 0;
        for (; j < s.size(); ++j) {
            auto c = static_cast<unsigned char>(s[j]);
            if (c <= 32 || c >= 127 || strchr("\"'<>\x60\\{}", c))
                break;
            if (c == '(')
                ++paren;
            if (c == ')' && --paren < 0)
                break;
            if (c == '[')
                ++square;
            if (c == ']' && --square < 0)
                break;
        }
        while (j > i + n && strchr(".,;:!?", s[j - 1]))
            --j;
        if (j > i + n && j - i <= 8192)
            result.push_back({i, j});
        i = j - 1;
    }
    return result;
}
wstring safeLink(string_view url) {
    auto matches = links(url);
    if (matches.size() != 1 || matches[0].start != 0 || matches[0].end != url.size())
        return {};
    auto n = prefix(url);
    if (!n || url[n] == '/' || url[n] == '?' || url[n] == '#')
        return {};
    wstring v = wide(url);
    auto low = lower(v);
    if (low.starts_with(L"www."))
        return L"https://" + v;
    if (low.starts_with(L"mailto:") && (low.find(L'@') == wstring::npos || low.find(L"%0a") != wstring::npos ||
                                        low.find(L"%0d") != wstring::npos))
        return {};
    return v;
}
vector<Request> parseArgs(int count, wchar_t** argv, bool& separate) {
    vector<Request> out;
    Encoding enc = Auto;
    bool printTo = false;
    for (int i = 1; i < count; ++i) {
        wstring arg = argv[i], sw = lower(arg);
        if (sw == L"--new-window") {
            separate = true;
            continue;
        }
        if (sw == L"/a" || sw == L"/w") {
            enc = sw == L"/a" ? ANSI : UTF16LE;
            continue;
        }
        if (sw == L"/p" || sw == L"/pt") {
            printTo = sw == L"/pt";
            continue;
        }
        if (arg.empty())
            continue;
        out.push_back({full(arg), enc});
        if (printTo)
            break;
    }
    return out;
}
} // namespace lp
