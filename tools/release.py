# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Stage LitePad source, documentation and release assets locally. No Git or network access."""
import argparse
import hashlib
import os
from pathlib import Path
import re
from datetime import date
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
EXE = "LitePad.exe"
GUIDE = "LitePad使用说明.txt"
GPL_HASH = "3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986"
SOURCE = "01-GitHub源码"
DOCS = "02-GitHub文档"
ASSETS = "03-Releases"


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def collect(names):
    result = {}
    for name in sorted(names):
        path = ROOT / name
        require(path.is_file() and path.resolve() == path, f"Missing or redirected input: {name}")
        result[name] = path.read_bytes()
    return result


def source_files(cmake):
    # Only publish audited source types and individual release resources.
    names = {
        ".gitignore", ".gitattributes", "LICENSE", "THIRD_PARTY_NOTICES.txt",
        "CMakeLists.txt", "resource.h", "res/LitePad.rc", "res/LitePad.ico", "res/LitePad.manifest",
        "tools/build.py", "tools/icon.py", "tools/release.py", "tools/构建与验证说明.txt",
        "tests/checks.cpp", "tests/portable.py", "tests/benchmark.py", "tests/modules.py",
        "tests/shell_icons.py", ".github/workflows/build.yml", ".github/PULL_REQUEST_TEMPLATE.md",
        ".github/ISSUE_TEMPLATE/问题反馈.md", ".github/ISSUE_TEMPLATE/功能建议.md",
    }
    for project in ("scintilla", "lexilla"):
        names.update(f"third_party/{project}/{file}" for file in ("License.txt", "version.txt"))
    for pattern in ("src/*.cpp", "src/*.h", "third_party/*/include/*.iface",
                    "third_party/*/include/*.h", "third_party/scintilla/src/*.h",
                    "third_party/scintilla/src/*.cxx", "third_party/scintilla/win32/*.h",
                    "third_party/scintilla/win32/*.cxx", "third_party/lexilla/lexlib/*.h",
                    "third_party/lexilla/lexlib/*.cxx"):
        for path in ROOT.glob(pattern):
            name = path.relative_to(ROOT).as_posix()
            if name.startswith("third_party/") and name.split("/")[1] not in ("lexilla", "scintilla"):
                continue
            if path.name != "ScintillaDLL.cxx":
                names.add(name)
    lexers = re.search(r"foreach\(LEXER ([A-Za-z ]+)\)", cmake).group(1).split()
    names.update(f"third_party/lexilla/lexers/Lex{lexer}.cxx" for lexer in lexers)
    return collect(names)


def docs_files():
    names = {"README.md", "README_EN.md", "CHANGELOG.md", "CONTRIBUTING.md", "SECURITY.md", GUIDE}
    names.update(f"docs/{title}.md" for title in ("使用说明", "构建说明", "性能测试", "发行说明"))
    names.update(f"docs/images/{title}.png" for title in
                 ("浅色笔记", "深色笔记", "代码高亮", "字体和行距", "查找替换", "关于LitePad"))
    return collect(names)


def check_inputs(files, exe, version):
    require(sha256(files["LICENSE"]) == GPL_HASH, "Check the unmodified GPLv3 text")
    require(exe[:2] == b"MZ" and files["LICENSE"] in exe and files["THIRD_PARTY_NOTICES.txt"] in exe,
            "Rebuild the EXE with the current license resources")
    for value in (version + ".0", "作者 IvenSu", "GPL-3.0-only", f"/releases/tag/v{version}"):
        require(value.encode("utf-16le") in exe, f"EXE metadata missing: {value}")
    for file in ("res/LitePad.rc", "res/LitePad.manifest", "README.md", "README_EN.md",
                 "docs/发行说明.md", "CHANGELOG.md", GUIDE):
        require(version.encode() in files[file], f"Inconsistent version: {file}")
    for file, data in files.items():
        if file.endswith(".md"):
            links = re.findall(r'\]\(([^)]+)\)|(?:src|srcset)="([^"]+)"', data.decode("utf-8"))
            for inline, image in links:
                link = (inline or image).split("#", 1)[0]
                if link and not link.startswith("https://"):
                    target = os.path.normpath(os.path.join(os.path.dirname(file), link)).replace("\\", "/")
                    require(target in files, f"Broken local reference in {file}: {link}")


def write_tree(folder, files):
    for name, data in files.items():
        path = folder / name
        path.parent.mkdir(exist_ok=True, parents=True)
        with path.open("xb") as stream:
            stream.write(data)


def write_zip(path, files, build_date):
    with ZipFile(path, "x") as archive:
        for name in sorted(files):
            # Independent of the local machine's time zone, file permissions and absolute paths.
            info = ZipInfo(name, (build_date.year, build_date.month, build_date.day, 0, 0, 0))
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, files[name], compress_type=ZIP_DEFLATED, compresslevel=9)


def verify_tree(folder, files):
    entries = [p for p in folder.rglob("*") if p.is_file()]
    require({p.relative_to(folder).as_posix() for p in entries} == set(files),
            f"Unexpected or missing files: {folder}")
    for name, data in files.items():
        require((folder / name).read_bytes() == data, f"Content mismatch: {name}")


def verify_zip(path, files):
    with ZipFile(path) as archive:
        require(sorted(archive.namelist()) == sorted(files), f"Unexpected ZIP members: {path.name}")
        for name, data in files.items():
            require(archive.read(name) == data, f"ZIP mismatch: {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="only check an existing release")
    parser.add_argument("--output", type=Path, help="new release folder relative to project root")
    args = parser.parse_args()
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(LitePad VERSION (\d+\.\d+\.\d+) ", cmake).group(1)
    tag = "v" + version
    if os.environ.get("GITHUB_REF_TYPE") == "tag":
        require(os.environ.get("GITHUB_REF_NAME") == tag, f"Tag must match {tag}")
    base = (ROOT / (args.output or Path("开源发布", tag))).resolve()
    require(base.is_relative_to(ROOT) and base != ROOT, "Use an output directory inside the project")
    source, docs = source_files(cmake), docs_files()
    exe = collect([EXE])[EXE]
    repo = source | docs
    check_inputs(repo, exe, version)
    build_date = date.fromisoformat(re.search(r"构建日期 (\d{4}-\d{2}-\d{2})",
                                              docs["CHANGELOG.md"].decode("utf-8")).group(1))
    assets = base / ASSETS
    portable = {EXE: exe, "使用说明.txt": docs[GUIDE], "LICENSE": source["LICENSE"],
                "THIRD_PARTY_NOTICES.txt": source["THIRD_PARTY_NOTICES.txt"]}
    archives = {
        f"LitePad-{version}-win-x64.zip": portable,
        f"LitePad-{version}-source.zip": {f"LitePad-{version}/{k}": v for k, v in repo.items()},
    }
    if not args.verify:
        require(not base.exists(), f"Already exists: {base}. Use --verify or a new --output.")
        base.mkdir(parents=True)
        write_tree(base / SOURCE, source)
        write_tree(base / DOCS, docs)
        write_tree(assets, {EXE: exe})
        for name, items in archives.items():
            write_zip(assets / name, items, build_date)
    verify_tree(base / SOURCE, source)
    verify_tree(base / DOCS, docs)
    for name, items in archives.items():
        verify_zip(assets / name, items)
    payloads = {EXE: exe, **{name: (assets / name).read_bytes() for name in archives}}
    sums = "".join(f"{sha256(data)}  {name}\n" for name, data in payloads.items()).encode("ascii")
    if not args.verify:
        write_tree(assets, {"SHA256SUMS.txt": sums})
    verify_tree(assets, payloads | {"SHA256SUMS.txt": sums})
    print(f"PASS {tag}: {len(source)} source files, {len(docs)} documents/images, 4 assets")
    print(sums.decode("ascii"), base, sep="")


if __name__ == "__main__":
    main()
