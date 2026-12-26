// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lp {
using std::string;
using std::string_view;
using std::to_wstring;
using std::vector;
using std::wstring;
using std::wstring_view;
using i64 = long long;

struct Handle {
    HANDLE h;
    explicit Handle(HANDLE p = nullptr) : h(p) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { close(); }
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
    void close() {
        if (*this)
            CloseHandle(h);
        h = nullptr;
    }
};
wstring full(wstring path);
wstring folder(const wstring& path);
wstring leaf(const wstring& path);
const wstring& exePath();
wstring lower(wstring s);
wstring errorText(DWORD error);
wstring wide(string_view bytes, UINT cp = CP_UTF8, bool strict = false);
string utf8(wstring_view text);
wstring quote(const wstring& path);
bool isFile(const wstring& path);
uint64_t modified(const wstring& path);
uint64_t fileSize(const wstring& path);
constexpr size_t maxFile = 1024ull * 1024 * 1024;
enum Encoding { Auto = -1, UTF8, UTF8BOM, UTF16LE, UTF16BE, GB18030, ANSI, EncodingCount };
inline constexpr const wchar_t* encNames[] = {L"UTF-8",     L"UTF-8 BOM", L"UTF-16 LE",
                                              L"UTF-16 BE", L"GB18030",   L"ANSI"};
inline constexpr const wchar_t* endNames[] = {L"CRLF", L"CR", L"LF"};
struct Format {
    Encoding enc = UTF8;
    bool bom = false;
    int eol = 0;
    bool mixed = false;
};
struct Loaded {
    Format format;
    string text;
    uint64_t stamp = 0;
    bool binary = false, large = false, lossy = false;
    wstring error;
};
struct Progress {
    std::atomic<int> percent{0};
    std::atomic<bool> cancel{false};
};
struct Limits {
    int mb = 20;
    int line = 100000;
    bool fallbackAnsi = false;
};
bool validUtf8(string_view b);
i64 countUtf8(string_view text);
void inspectLines(string_view text, Format& format, bool& large, int limit);
Loaded readText(const wstring& path, Encoding forced = Auto, Limits limits = {}, Progress* progress = nullptr);
// Only size-protected UTF-8 is eligible. A missing result asks the caller to fall back to readText().
bool shouldStream(uint64_t size, const Limits& limits);
using Utf8Writer = std::function<bool(size_t size, string_view chunk)>;
std::optional<Loaded> readLargeUtf8(const wstring& path, Encoding forced, Limits limits, Progress& progress,
                                    const Utf8Writer& write);
bool encode(string_view text, Format format, string& bytes);
DWORD writeSafe(const wstring& path, string_view bytes);
struct Ini {
    std::map<wstring, std::map<wstring, wstring>> data;
    wstring get(const wstring& group, const wstring& key, wstring def = L"") const;
    i64 number(const wstring& group, const wstring& key, i64 def, i64 lo = 0, i64 hi = INT_MAX) const;
    void put(const wstring& group, const wstring& key, const wstring& value);
    void put(const wstring& group, const wstring& key, i64 value);
    bool read(const wstring& path);
    bool write(const wstring& path) const;
};
struct Url {
    size_t start, end;
};
vector<Url> links(string_view text);
wstring safeLink(string_view url);
struct Request {
    wstring path;
    Encoding encoding = Auto;
};
vector<Request> parseArgs(int count, wchar_t** argv, bool& separate);
} // namespace lp
