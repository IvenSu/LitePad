# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Portable x64 release builder. Run from any path with Python 3.10+."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib, os, subprocess, sys

root = Path(__file__).resolve().parents[1]
os.chdir(root)
build = Path("build")
objects = build / "obj"
for directory in [objects, build / "temp", build / "checks"]:
    directory.mkdir(exist_ok=True, parents=True)
os.environ["TEMP"] = os.environ["TMP"] = str(root / build / "temp")
toolchain = "llvm-mingw-20250114-ucrt-x86_64"
bin_dir = Path(os.environ.get("LITEPAD_TOOLCHAIN", root / build / toolchain)).resolve() / "bin"
cc = bin_dir / "x86_64-w64-mingw32-clang++.exe"
rc = bin_dir / "x86_64-w64-mingw32-windres.exe"
if not cc.exists():
    if "LITEPAD_TOOLCHAIN" in os.environ:
        sys.exit(f"Missing compiler: {cc}")
    archive = Path("packages", toolchain + ".zip")
    if not archive.exists() or hashlib.sha256(archive.read_bytes()).hexdigest() != "9395d95c089611e6cd728c9a07219ffc5ac706e0c719833a2f7e64a706a81541":
        sys.exit("Place the pinned LLVM-MinGW UCRT x86_64 archive in packages/ or use CMake.")
    subprocess.run(["tar.exe", "-xf", archive, "-C", build], check=True)
vendor = Path("third_party")
sc, lex = vendor / "scintilla", vendor / "lexilla"
for folder, version, checksum in [
    (sc, "570", "cc9a20bb7ce9fdd8f4ef32a7ba69fa252fcab47f80a149acaa4f5dd597ea1d01"),
    (lex, "560", "141f6b226e537205ae42ebbc847d912884aff7b6dc3a0b2b63a1225348ac2fb9"),
]:
    if not (folder / "version.txt").exists():
        ext = ".tgz" if folder == sc else ".zip"
        archive = Path("packages", folder.name + version + ext)
        if not archive.is_file() or hashlib.sha256(archive.read_bytes()).hexdigest() != checksum:
            sys.exit(f"Restore {folder} from the source archive or supply the original {archive}.")
        vendor.mkdir(exist_ok=True)
        subprocess.run(["tar.exe", "-xf", archive, "-C", vendor], check=True)
    if (folder / "version.txt").read_text().strip() != version:
        sys.exit(f"Unexpected version of {folder}, expected {version}.")

lexers = "JSON YAML HTML Props Markdown CPP Rust Python CSS SQL Bash PowerShell Batch Perl".split()
sources = [*sorted((sc/"src").glob("*.cxx")), *[s for s in sorted((sc/"win32").glob("*.cxx")) if s.stem not in ("ScintillaDLL","ScintillaWin")],
           *sorted((lex/"lexlib").glob("*.cxx")), *[lex/"lexers"/f"Lex{x}.cxx" for x in lexers]]
flags = ["-std=c++20", "-Os", "-DNDEBUG", "-DNOMINMAX", "-DUNICODE", "-D_UNICODE",
         "-D_WIN32_WINNT=0x0A00", "-D_WINVER=0x0A00", "-DLEXILLA_NO_EXPORT",
         "-ffunction-sections", "-fdata-sections", "-fno-ident", "-Isrc",
         "-Ithird_party/scintilla/include", "-Ithird_party/scintilla/src",
         "-Ithird_party/lexilla/include", "-Ithird_party/lexilla/lexlib"]
if "--engine" not in sys.argv:
    sources += sorted(Path("src").glob("*.cpp"))
is_test = "--check" in sys.argv
if is_test:
    sources += sorted(Path("tests").glob("*.cpp"))

def compile_one(source):
    out = objects / ("_".join(source.parts).replace(".", "_") + ".o")
    if is_test and source.parts[0] in ("src", "tests"):
        out = out.with_name("check_" + out.name)
    deps = [source, Path(__file__)]
    if source.name == "ScintillaHost.cpp":
        deps.append(sc/"win32"/"ScintillaWin.cxx")
    if source.parts[0] != "third_party":
        deps.extend(Path("src").glob("*.h"))
        deps.append(Path("resource.h"))
    if not out.exists() or "--clean" in sys.argv or any(p.stat().st_mtime > out.stat().st_mtime for p in deps):
        options = list(flags)
        if source.parts[0] != "third_party":
            options += ["-Wall", "-Wextra", "-Wno-missing-field-initializers"]
            if is_test:
                options += ["-DLITEPAD_TEST"]
        result = subprocess.run([cc, *options, "-c", source, "-o", out], capture_output=True)
        if result.stderr:
            sys.stderr.buffer.write(result.stderr)
        if result.returncode:
            return None
    return out

with ThreadPoolExecutor(max_workers=min(os.cpu_count() or 2, 8)) as pool:
    files = list(pool.map(compile_one, sources))
if None in files:
    sys.exit("C++ compilation failed.")
print("Compiled", len(files), "units.", flush=True)
if "--engine" in sys.argv:
    sys.exit(0)
resource = root / objects / "LitePad.res.o"
subprocess.run([rc, "-c", "65001", "-i", "LitePad.rc", "-o", resource, "-O", "coff"], cwd="res", check=True)
stage = build / ("checks/LitePadChecks.exe" if is_test else "LitePad.exe")
subprocess.run([cc, "-static", "-municode", "-mconsole" if is_test else "-mwindows",
                *files, resource, "-Wl,--gc-sections,--icf=all,--nxcompat,--dynamicbase,--no-insert-timestamp,-s",
                "-lcomctl32", "-lshell32", "-ladvapi32", "-lgdi32",
                "-luser32", "-ldwmapi", "-luxtheme", "-lole32", "-loleaut32", "-luuid",
                "-limm32", "-lmsimg32", "-lwinspool", "-o", stage], check=True)
if not is_test:
    stage = stage.replace("LitePad.exe")
print(stage.resolve(), stage.stat().st_size, "bytes")
