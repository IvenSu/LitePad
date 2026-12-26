# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Compare live Shell icon pixels with the first icon stored in LitePad.exe."""
import argparse
import ctypes as C
from ctypes import wintypes as W
from datetime import datetime
from pathlib import Path
import winreg

from PIL import Image

root = Path(__file__).resolve().parents[1]
shell = C.WinDLL("shell32")
user = C.WinDLL("user32")
gdi = C.WinDLL("gdi32")
ole = C.WinDLL("ole32")

class ShellFileInfo(C.Structure):
    _fields_ = [("icon", W.HICON), ("index", C.c_int), ("attrs", W.DWORD),
                ("name", W.WCHAR * 260), ("type", W.WCHAR * 80)]

class BitmapHeader(C.Structure):
    _fields_ = [("size", W.DWORD), ("width", W.LONG), ("height", W.LONG),
                ("planes", W.WORD), ("depth", W.WORD), ("compression", W.DWORD),
                ("bytes", W.DWORD), ("horizontal", W.LONG), ("vertical", W.LONG),
                ("colors", W.DWORD), ("important", W.DWORD)]

shell.SHGetFileInfoW.argtypes = [W.LPCWSTR, W.DWORD, C.POINTER(ShellFileInfo), W.UINT, W.UINT]
shell.SHGetFileInfoW.restype = C.c_size_t
shell.ExtractIconExW.argtypes = [W.LPCWSTR, C.c_int, C.POINTER(W.HICON), C.POINTER(W.HICON), W.UINT]
shell.ExtractIconExW.restype = W.UINT
user.DrawIconEx.argtypes = [W.HDC, C.c_int, C.c_int, W.HICON, C.c_int, C.c_int, W.UINT, W.HBRUSH, W.UINT]
user.DestroyIcon.argtypes = [W.HICON]
gdi.CreateCompatibleDC.argtypes = [W.HDC]
gdi.CreateCompatibleDC.restype = W.HDC
gdi.CreateDIBSection.argtypes = [W.HDC, C.POINTER(BitmapHeader), W.UINT, C.POINTER(C.c_void_p), W.HANDLE, W.DWORD]
gdi.CreateDIBSection.restype = W.HBITMAP
gdi.SelectObject.argtypes = [W.HDC, W.HGDIOBJ]
gdi.SelectObject.restype = W.HGDIOBJ
gdi.DeleteObject.argtypes = [W.HGDIOBJ]
gdi.DeleteDC.argtypes = [W.HDC]

def shell_icon(path: Path):
    info = ShellFileInfo()
    assert shell.SHGetFileInfoW(str(path), 0, C.byref(info), C.sizeof(info), 0x100) and info.icon
    return info.icon

def resource_icon(path: Path):
    icon = W.HICON()
    assert shell.ExtractIconExW(str(path), 0, C.byref(icon), None, 1) == 1 and icon
    return icon

def pixels(icon):
    side = 32
    dc = gdi.CreateCompatibleDC(None)
    ptr = C.c_void_p()
    header = BitmapHeader(C.sizeof(BitmapHeader), side, -side, 1, 32)
    dib = gdi.CreateDIBSection(dc, C.byref(header), 0, C.byref(ptr), None, 0)
    assert dib
    previous = gdi.SelectObject(dc, dib)
    try:
        C.memset(ptr, 32, side * side * 4)
        assert user.DrawIconEx(dc, 0, 0, icon, side, side, 0, None, 3)
        gdi.GdiFlush()
        return Image.frombytes("RGB", (side, side), C.string_at(ptr, side * side * 4), "raw", "BGRX")
    finally:
        gdi.SelectObject(dc, previous)
        gdi.DeleteObject(dib)
        gdi.DeleteDC(dc)
        user.DestroyIcon(icon)

def bundled_prog_id():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                           r"Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\.txt\UserChoice") as key:
            return winreg.QueryValueEx(key, "ProgId")[0]
    except FileNotFoundError:
        return ""



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expect-match", action="store_true")
    parser.add_argument("--file", type=Path, help="Also read the Shell icon of this existing text file")
    args = parser.parse_args()
    sample_dir = root / "build" / "checks" / ("icons-" + datetime.now().strftime("%Y%m%d-%H%M%S-%f"))
    sample_dir.mkdir()
    sample = sample_dir / "关联图标样本.txt"
    sample.write_text("LitePad\n", encoding="utf-8")
    exe = root / "LitePad.exe"
    assert ole.CoInitializeEx(None, 2) >= 0
    try:
        image = pixels(resource_icon(exe))
        actual_exe = pixels(shell_icon(exe))
        actual_txt = pixels(shell_icon(sample))
        results = {"EXE 内嵌图标": image, "EXE Shell 图标": actual_exe, "TXT Shell 图标": actual_txt}
        actual_file_ok = None
        if args.file is not None:
            existing_icon = pixels(shell_icon(args.file.resolve(strict=True)))
            results["现有 TXT Shell 图标"] = existing_icon
            actual_file_ok = existing_icon.tobytes() == image.tobytes()
        for label, icon in results.items():
            icon.save(sample_dir / (label + ".png"))
        prog_id = bundled_prog_id()
        exe_ok = actual_exe.tobytes() == image.tobytes()
        txt_ok = actual_txt.tobytes() == image.tobytes()
        report = f"TXT ProgID = {prog_id}\nEXE pixels match = {exe_ok}\nTXT pixels match = {txt_ok}\n"
        if actual_file_ok is not None:
            report += f"Existing TXT pixels match = {actual_file_ok}\n"
        (sample_dir / "图标验证.txt").write_text(report, encoding="utf-8")
        print(report + str(sample_dir), flush=True)
        if args.expect_match:
            assert exe_ok and (prog_id != "LitePad.Text" or (txt_ok and actual_file_ok is not False))
    finally:
        ole.CoUninitialize()

if __name__ == "__main__":
    main()
