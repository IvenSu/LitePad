// Copyright (C) 2026 IvenSu
// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"
#include <LexerModule.h>
#include <SciLexer.h>
using Lexilla::LexerModule;
extern const LexerModule lmBash, lmBatch, lmCPP, lmCss, lmHTML, lmXML, lmJSON, lmMarkdown, lmPerl, lmPowerShell,
    lmProps, lmPython, lmRust, lmSQL, lmYAML;
namespace lp {
Scintilla::ILexer5* createLexer(const char* name) {
    static const LexerModule* const modules[] = {&lmBash,  &lmBatch,  &lmCPP,      &lmCss,  &lmHTML,
                                                 &lmXML,   &lmJSON,   &lmMarkdown, &lmPerl, &lmPowerShell,
                                                 &lmProps, &lmPython, &lmRust,     &lmSQL,  &lmYAML};
    for (auto m : modules)
        if (!strcmp(m->languageName, name))
            return m->Create();
    return nullptr;
}
#define C_KEY                                                                                                  \
    "auto break case const continue default do else enum extern for goto if inline register return sizeof "    \
    "static struct switch typedef union volatile while "
#define JS_KEY                                                                                                 \
    "as async await break case catch class const continue debugger default delete do else export extends "     \
    "false finally for from function get if import in instanceof let new null of return set static super "     \
    "switch this throw true try typeof undefined var void while with yield "
static const char js[] = JS_KEY;
static const char htmlTags[] =
    "html head body title meta link style script header nav main aside footer section article span div p ul ol "
    "li dl dt dd table tr th td caption form input button textarea select option a img video audio source "
    "canvas svg path br hr strong em i b u pre code h1 h2 h3 h4 h5 h6 label template slot component "
    "router-view router-link id class src href rel type value alt name width height disabled scoped lang "
    "charset content target";
static const char cssProps[] =
    "color background background-color background-image background-position background-size font font-size "
    "font-family font-weight font-style text-align text-decoration line-height letter-spacing padding margin "
    "border border-radius box-shadow display position width height min-width min-height max-width max-height "
    "left right top bottom flex flex-direction justify-content align-items gap grid grid-template-columns "
    "overflow opacity transition transform animation cursor z-index box-sizing visibility vertical-align "
    "white-space content";
static const char cssPseudo[] =
    "active any-link checked disabled empty enabled first-child first-of-type focus focus-visible hover is "
    "last-child link not nth-child root target visited where";
const Language languages[LangCount] = {
    {L"纯文本", L"txt log text", ""},
    {L"JSON", L"json jsonc jsonl ipynb", "json", "true false null"},
    {L"YAML", L"yaml yml", "yaml", "true false null yes no on off True False NULL"},
    {L"XML", L"xml svg xaml csproj config xsd xsl plist pom", "xml"},
    {L"INI", L"ini cfg conf env properties toml", "props"},
    {L"Markdown", L"md markdown mdx", "markdown"},
    {L"C", L"c h", "cpp", C_KEY "_Bool _Atomic _Alignas _Alignof _Generic _Static_assert restrict",
     "void int unsigned signed long short double float char size_t bool uint32_t int32_t FILE"},
    {L"C++", L"cpp cc cxx hpp hxx hh inl ipp", "cpp",
     C_KEY
     "alignas alignof and asm bool catch class concept constexpr consteval constinit const_cast co_await "
     "co_return co_yield decltype delete dynamic_cast explicit export false final friend mutable namespace new "
     "noexcept nullptr operator or override private protected public reinterpret_cast requires static_assert "
     "static_cast template this thread_local throw true try typeid typename using virtual wchar_t",
     "void int unsigned signed long short double float char size_t string string_view wstring vector array map "
     "set unique_ptr shared_ptr span optional pair tuple uint32_t int32_t uint64_t int64_t"},
    {L"Rust", L"rs", "rust",
     "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match "
     "mod move mut pub ref return self Self static struct super trait true type unsafe use where while yield",
     "bool char str String Option Result Vec Some None Ok Err i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 "
     "usize f32 f64"},
    {L"Java", L"java", "cpp",
     "abstract assert break case catch class const continue default do else enum extends false final finally "
     "for if implements import instanceof interface native new null package private protected public record "
     "return static strictfp super switch synchronized this throw throws transient true try volatile while var",
     "boolean byte char double float int long short void String Integer Object List Map Set Exception"},
    {L"Go", L"go", "cpp",
     "break case chan const continue default defer else fallthrough for func go goto if import interface map "
     "package range return select struct switch type var true false nil iota",
     "bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 "
     "uint16 uint32 uint64 uintptr any comparable"},
    {L"Python", L"py pyw pyi", "python",
     "False None True and as assert async await break case class continue def del elif else except finally for "
     "from global if import in is lambda match nonlocal not or pass raise return try while with yield",
     "abs all any bool bytes callable chr dict enumerate filter float format int isinstance len list map max "
     "min object open print property range repr reversed round set sorted str sum super tuple type zip self "
     "cls Exception ValueError"},
    {L"HTML", L"html htm shtml", "hypertext", htmlTags, js},
    {L"Vue", L"vue", "hypertext", htmlTags, js},
    {L"CSS", L"css", "css", cssProps, cssPseudo},
    {L"SCSS", L"scss", "css", cssProps, cssPseudo},
    {L"Less", L"less", "css", cssProps, cssPseudo},
    {L"JavaScript", L"js jsx mjs cjs", "cpp", js,
     "Array Object Number String Promise Date Map Set JSON Math console document window"},
    {L"TypeScript", L"ts tsx mts cts", "cpp",
     JS_KEY "abstract declare enum implements infer interface is keyof module namespace override private "
            "protected public readonly satisfies type unique",
     "any bigint boolean never number object string symbol unknown Array Object Promise Record Partial Pick "
     "Omit Readonly"},
    {L"SQL", L"sql", "sql",
     "add all alter and as asc begin between by case cast check column commit constraint create cross database "
     "default delete desc distinct drop else end exists false fetch foreign from full function grant group "
     "having if in index inner insert into is join key left like limit not null offset on or order outer over "
     "partition primary procedure references replace return right rollback schema select set table then top "
     "transaction true union unique update use values view when where with",
     "avg count min max sum coalesce datediff date now concat lower upper length round substring convert "
     "varchar int text integer bigint timestamp boolean decimal"},
    {L"Shell", L"sh bash zsh ksh", "bash",
     "if then else elif fi case esac in for while do done until function select time break cd continue echo "
     "eval exec exit export false getopts local printf pwd read return set shift source test trap true type "
     "unset wait alias declare readonly let sudo grep awk sed cat ls rm cp mv mkdir"},
    {L"PowerShell", L"ps1 psm1 psd1", "powershell",
     "begin break catch class continue data do dynamicparam else elseif end enum exit filter finally for "
     "foreach from function if in param process return switch throw trap try until using var while workflow",
     "add-content convertfrom-json convertto-json copy-item foreach-object get-childitem get-command "
     "get-content get-date get-help get-item get-member get-process get-service import-module invoke-command "
     "join-path measure-object move-item new-item out-file remove-item resolve-path select-object set-content "
     "set-location sort-object start-process stop-process test-path where-object write-error write-host "
     "write-output"},
    {L"Batch", L"bat cmd", "batch",
     "assoc break call cd chcp chdir cls color copy date del dir do echo else endlocal erase exit for goto if "
     "in md mkdir move not off on path pause popd prompt pushd rd rem ren rename rmdir set setlocal shift "
     "start time title type ver verify vol"},
    {L"Perl", L"pl pm t", "perl",
     "my sub use strict warnings undef shift if else elsif unless while until for foreach do next last redo "
     "return package require die warn print printf say open close local our eval map grep split join push pop "
     "scalar chomp length bless defined exists keys values sort"}};
Lang detectLanguage(const wstring& path, string_view text) {
    wstring file = lower(leaf(path));
    size_t dot = file.rfind(L'.');
    if (dot != wstring::npos && dot + 1 < file.size()) {
        auto ext = wstring_view(file).substr(dot + 1);
        for (int i = 0; i < LangCount; ++i) {
            wstring_view extensions = languages[i].extensions;
            while (!extensions.empty()) {
                auto end = extensions.find(L' ');
                if (extensions.substr(0, end) == ext)
                    return Lang(i);
                if (end == wstring_view::npos)
                    break;
                extensions.remove_prefix(end + 1);
            }
        }
    }
    auto line = text.substr(0, 128);
    line = line.substr(0, line.find_first_of("\r\n"));
    if (line.starts_with("#!")) {
        for (auto [token, id] :
             {std::pair{"python", Python}, {"perl", Perl}, {"node", Js}, {"pwsh", PowerShell}, {"sh", Shell}})
            if (line.find(token) != string_view::npos)
                return id;
    }
    return Plain;
}
void App::setupLexer() {
    auto d = current();
    if (!d)
        return;
    auto& lang = languages[d->lang];
    auto lexer = createLexer(lang.lexer);
    sci(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(lexer));
    sci(SCI_CLEARDOCUMENTSTYLE);
    if (!lexer)
        return;
    auto prop = [&](const char* key, const char* value = "1") {
        str(SCI_SETPROPERTY, reinterpret_cast<WPARAM>(key), value);
    };
    prop("fold");
    prop("fold.comment");
    prop("fold.compact", "0");
    string_view lexerName = lang.lexer;
    if (lexerName == "hypertext" || lexerName == "xml")
        prop("fold.html");
    else if (lexerName == "cpp") {
        prop("lexer.cpp.backquoted.strings", d->lang == Go || d->lang == Js || d->lang == Ts ? "1" : "0");
        prop("lexer.cpp.escape.sequence");
        prop("lexer.cpp.track.preprocessor", "0");
    } else if (lexerName == "python")
        prop("lexer.python.strings.f");
    else if (lexerName == "json") {
        prop("lexer.json.allow.comments");
        prop("lexer.json.escape.sequence");
    } else if (lexerName == "css") {
        prop("lexer.css.scss.language", d->lang == Scss ? "1" : "0");
        prop("lexer.css.less.language", d->lang == Less ? "1" : "0");
    } else if (lexerName == "props")
        prop("lexer.props.allow.initial.spaces");
    str(SCI_SETKEYWORDS, 0, lang.words);
    str(SCI_SETKEYWORDS, 1, lang.types);
    if (d->lang == Css || d->lang == Scss || d->lang == Less)
        str(SCI_SETKEYWORDS, 4, "before after first-letter first-line selection placeholder marker");
    if (d->lang == PowerShell)
        str(SCI_SETKEYWORDS, 2, "cat cd cls cp dir echo ls mv pwd rm select sort where");
    sci(SCI_COLOURISE, 0, std::min<sptr_t>(length(), 65536));
}
void App::style() {
    auto d = current();
    if (!d)
        return;
    enum Role {
        Normal,
        Comment,
        Keyword,
        Type,
        Function,
        Variable,
        String,
        Escape,
        Number,
        Operator,
        Macro,
        Attribute,
        Heading,
        Error,
        Link
    };
    constexpr unsigned light[] = {0x202a38, 0x606e7d, 0xba2340, 0x92410b, 0x7041bf,
                                  0x0755a7, 0x08703b, 0xad307b, 0x875900, 0x495b6b,
                                  0x6437b5, 0x096b80, 0x0856a9, 0x9c142c, 0x0863c5};
    constexpr unsigned night[] = {0xe6edf3, 0x98a6b5, 0xff8791, 0xffb26b, 0xd1afff,
                                  0x86c6ff, 0x89dfad, 0xfb8ac5, 0xf3cc77, 0xc0c8d2,
                                  0xc69ffa, 0x71dcdf, 0x83c8ff, 0xff9c9c, 0x6cb9ff};
    auto ink = [&](Role r) { return color((dark ? night : light)[r]); };
    sci(SCI_STYLERESETDEFAULT);
    str(SCI_STYLESETFONT, STYLE_DEFAULT, utf8(cfg.font).c_str());
    sci(SCI_STYLESETSIZE, STYLE_DEFAULT, cfg.point);
    sci(SCI_STYLESETBOLD, STYLE_DEFAULT, cfg.bold);
    sci(SCI_STYLESETITALIC, STYLE_DEFAULT, cfg.italic);
    sci(SCI_STYLESETFORE, STYLE_DEFAULT, ink(Normal));
    sci(SCI_STYLESETBACK, STYLE_DEFAULT, colors.bg);
    sci(SCI_STYLECLEARALL);
    auto paint = [&](Role role, std::initializer_list<int> styles) {
        for (int st : styles) {
            sci(SCI_STYLESETFORE, st, ink(role));
            if (role == Comment)
                sci(SCI_STYLESETITALIC, st, 1);
            if (role == Macro || role == Heading)
                sci(SCI_STYLESETBOLD, st, 1);
            if (role == Error || role == Link)
                sci(SCI_STYLESETUNDERLINE, st, 1);
        }
    };
    // Style indices follow the pinned SciLexer.h. They are scoped to the current lexer.
    switch (d->lang) {
    case C:
    case Cpp:
    case Java:
    case Go:
    case Js:
    case Ts:
        paint(Comment, {1, 2, 3, 15, 17, 18, 23, 24});
        paint(Number, {4});
        paint(Keyword, {5});
        paint(Type, {16});
        paint(String, {6, 7, 12, 13, 20, 21, 22});
        paint(Macro, {9});
        paint(Escape, {14, 27});
        paint(Operator, {10});
        paint(Variable, {19});
        break;
    case Python:
        paint(Comment, {1, 12});
        paint(Number, {2});
        paint(String, {3, 4, 6, 7, 13, 16, 17, 18, 19});
        paint(Attribute, {20});
        paint(Keyword, {5});
        paint(Type, {8});
        paint(Function, {9, 14});
        paint(Operator, {10});
        paint(Macro, {15});
        break;
    case Rust:
        paint(Comment, {1, 2, 3, 4});
        paint(Number, {5});
        paint(Keyword, {6});
        paint(Type, {7, 8});
        paint(String, {13, 14, 15, 21, 22, 23, 24, 25});
        paint(Operator, {16});
        paint(Variable, {18});
        paint(Macro, {19});
        paint(Error, {20});
        break;
    case Json:
        paint(Number, {1});
        paint(String, {2});
        paint(Attribute, {4});
        paint(Escape, {5});
        paint(Comment, {6, 7});
        paint(Operator, {8});
        paint(Keyword, {11, 12});
        paint(Error, {3, 13});
        paint(Link, {9, 10});
        break;
    case Yaml:
        paint(Comment, {1});
        paint(Attribute, {2});
        paint(Keyword, {3, 6});
        paint(Number, {4});
        paint(Variable, {5});
        paint(String, {7});
        paint(Error, {8});
        paint(Operator, {9});
        break;
    case IniFile:
        paint(Comment, {1});
        paint(Heading, {2});
        paint(Operator, {3});
        paint(String, {4});
        paint(Attribute, {5});
        break;
    case Markdown:
        paint(Heading, {6, 7, 8, 9, 10, 11});
        paint(Keyword, {13, 14, 17, 22});
        paint(Comment, {15});
        paint(Link, {18});
        paint(String, {19, 20, 21});
        paint(Attribute, {24});
        for (int n : {2, 3})
            sci(SCI_STYLESETBOLD, n, 1);
        for (int n : {4, 5})
            sci(SCI_STYLESETITALIC, n, 1);
        break;
    case Xml:
    case Html:
    case Vue:
        paint(Type, {1, 2, 11, 12, 13, 14});
        paint(Attribute, {3, 4});
        paint(Number, {5, 45, 60});
        paint(String, {6, 7, 17, 19, 24, 25, 48, 49, 53, 63, 64});
        paint(Comment, {9, 20, 29, 30, 42, 43, 44, 57, 58, 59});
        paint(Escape, {10, 52, 67});
        paint(Keyword, {22, 47, 62});
        paint(Operator, {50, 65});
        break;
    case Css:
    case Less:
    case Scss:
        paint(Type, {1, 2, 3, 4, 10, 17});
        paint(Operator, {5});
        paint(Attribute, {6, 7, 15, 16, 18, 19, 20});
        paint(String, {8, 13, 14});
        paint(Comment, {9});
        paint(Keyword, {11, 12, 22});
        paint(Variable, {23});
        break;
    case Sql:
        paint(Comment, {1, 2, 3, 13, 15});
        paint(Number, {4});
        paint(Keyword, {5, 8});
        paint(Function, {16});
        paint(String, {6, 7, 23});
        paint(Operator, {10});
        break;
    case Shell:
        paint(Error, {1});
        paint(Comment, {2});
        paint(Number, {3});
        paint(Keyword, {4});
        paint(String, {5, 6, 11, 12, 13});
        paint(Operator, {7});
        paint(Variable, {9, 10});
        break;
    case PowerShell:
        paint(Comment, {1, 13, 16});
        paint(String, {2, 3, 14, 15});
        paint(Number, {4});
        paint(Variable, {5});
        paint(Operator, {6});
        paint(Keyword, {8});
        paint(Function, {9, 10, 11});
        break;
    case Batch:
        paint(Comment, {1, 8});
        paint(Keyword, {2, 4});
        paint(Heading, {3});
        paint(Function, {5});
        paint(Variable, {6});
        paint(Operator, {7});
        break;
    case Perl:
        paint(Error, {1});
        paint(Comment, {2, 3, 31});
        paint(Number, {4});
        paint(Keyword, {5});
        paint(String, {6, 7, 19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30});
        paint(Variable, {12, 13, 14, 15, 16, 43, 54, 55, 57});
        paint(Operator, {8, 10});
        paint(Escape, {17, 18});
        paint(Macro, {9});
        break;
    default:
        break;
    }
    sci(SCI_STYLESETFORE, STYLE_LINENUMBER, colors.sub);
    sci(SCI_STYLESETBACK, STYLE_LINENUMBER, colors.bg);
    sci(SCI_STYLESETSIZE, STYLE_LINENUMBER, std::max(8, cfg.point - 1));
    sci(SCI_STYLESETFORE, STYLE_BRACELIGHT, colors.accent);
    sci(SCI_STYLESETBACK, STYLE_BRACELIGHT, colors.select);
    sci(SCI_STYLESETBOLD, STYLE_BRACELIGHT, 1);
    sci(SCI_STYLESETFORE, STYLE_BRACEBAD, colors.red);
    sci(SCI_SETCARETFORE, colors.text);
    sci(SCI_SETCARETWIDTH, px(2));
    sci(SCI_SETELEMENTCOLOUR, SC_ELEMENT_CARET_LINE_BACK, colors.activeLine | 0xff000000u);
    sci(SCI_SETELEMENTCOLOUR, SC_ELEMENT_SELECTION_BACK, colors.select | 0xff000000u);
    sci(SCI_SETWHITESPACEFORE, 1, colors.sub);
    sci(SCI_SETFOLDMARGINCOLOUR, 1, colors.bg);
    sci(SCI_SETFOLDMARGINHICOLOUR, 1, colors.bg);
    for (int i = SC_MARKNUM_FOLDEREND; i <= SC_MARKNUM_FOLDEROPEN; ++i) {
        sci(SCI_MARKERDEFINE, i,
            (i == SC_MARKNUM_FOLDER || i == SC_MARKNUM_FOLDEREND)           ? SC_MARK_ARROW
            : (i == SC_MARKNUM_FOLDEROPEN || i == SC_MARKNUM_FOLDEROPENMID) ? SC_MARK_ARROWDOWN
                                                                            : SC_MARK_EMPTY);
        sci(SCI_MARKERSETFORE, i, colors.sub);
        sci(SCI_MARKERSETBACK, i, colors.sub);
    }
    sci(SCI_INDICSETSTYLE, urlIndicator, INDIC_PLAIN);
    sci(SCI_INDICSETFORE, urlIndicator, ink(Link));
    const int spacing = px(cfg.lineSpacing);
    sci(SCI_SETEXTRAASCENT, (spacing + 1) / 2);
    sci(SCI_SETEXTRADESCENT, spacing / 2);
    sci(SCI_SETMARGINLEFT, 0, px(12));
    sci(SCI_SETMARGINRIGHT, 0, px(10));
    sci(SCI_SETWRAPMODE, cfg.wrap && !d->large ? SC_WRAP_WORD : SC_WRAP_NONE);
    sci(SCI_SETTABWIDTH, cfg.tab);
    sci(SCI_SETUSETABS, !cfg.spaces);
    sci(SCI_SETINDENT, 0);
    sci(SCI_SETZOOM, cfg.zoom);
    if (d->lang == Plain && d->note)
        applyNoteFonts();
    margins();
}
} // namespace lp
