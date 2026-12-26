# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise only the private copy of the built GUI and its own window handles."""
from configparser import ConfigParser
from pathlib import Path
import ctypes as ct
import ctypes.wintypes as w
import os, subprocess, shutil, time
root=Path(__file__).resolve().parents[1]
tmp=root/"build"/"checks"/("portable-"+str(time.time_ns()))
exe=tmp/"LitePad.exe"

user=ct.WinDLL("user32",use_last_error=True)
enum=ct.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
user.EnumWindows.argtypes=[enum,w.LPARAM]
user.GetWindowThreadProcessId.argtypes=[w.HWND,ct.POINTER(w.DWORD)]
user.FindWindowExW.argtypes=[w.HWND,w.HWND,w.LPCWSTR,w.LPCWSTR]
user.FindWindowExW.restype=w.HWND
user.GetClassNameW.argtypes=[w.HWND,w.LPWSTR,ct.c_int]
user.GetWindowTextW.argtypes=[w.HWND,w.LPWSTR,ct.c_int]
user.PostMessageW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM]
user.SendMessageTimeoutW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM,w.UINT,w.UINT,ct.POINTER(ct.c_size_t)]
def start(*args):
    si=subprocess.STARTUPINFO()
    si.dwFlags|=subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow=0
    return subprocess.Popen([exe,*args],cwd=tmp,startupinfo=si,env={**os.environ,"TEMP":str(tmp),"TMP":str(tmp)})
def window(pid):
    found=[]
    @enum
    def visitor(h,arg):
        actual=w.DWORD()
        user.GetWindowThreadProcessId(h,ct.byref(actual))
        if actual.value==pid:
            name=ct.create_unicode_buffer(200)
            user.GetClassNameW(h,name,200)
            if name.value.startswith("LitePad.Main."):found.append(h)
        return True
    user.EnumWindows(visitor,0)
    return found[0] if found else None
def wait(proc,fn):
    limit=time.perf_counter()+12
    while time.perf_counter()<limit:
        assert proc.poll() is None, ("process exited",proc.returncode)
        v=fn()
        if v:return v
        time.sleep(.005)
    raise TimeoutError("Private LitePad test window timed out")
def msg(h,m,wparam=0,lparam=0):
    value=ct.c_size_t()
    if not user.SendMessageTimeoutW(h,m,wparam,lparam,2,2500,ct.byref(value)):
        raise OSError("target did not respond")
    return value.value
def caption(h):
    title=ct.create_unicode_buffer(256)
    user.GetWindowTextW(h,title,len(title))
    return title.value
def memory(proc):
    class Counters(ct.Structure):
        _fields_=[("cb",w.DWORD),("faults",w.DWORD)]+[(s,ct.c_size_t) for s in (
            "peak","working_set","paged_peak","paged","pool_peak","pool","pagefile","pagefile_peak","private")]
    counters=Counters()
    counters.cb=ct.sizeof(counters)
    psapi=ct.WinDLL("psapi")
    assert psapi.GetProcessMemoryInfo(w.HANDLE(int(proc._handle)),ct.byref(counters),counters.cb)
    print("Hidden blank window memory: %.2f MiB working set, %.2f MiB private commit" % (
        counters.working_set/1048576,counters.private/1048576),flush=True)
def close(proc,h):
    assert h==window(proc.pid)
    assert user.PostMessageW(h,0x10,0,0)
    assert proc.wait(10)==0
def read_ini(path):
    state = ConfigParser(interpolation=None)
    state.read(path, encoding="utf-8")
    return state
def fingerprint(data):
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f"{len(data)}-{value}"
def run():
    tmp.mkdir(parents=True)
    shutil.copyfile(root/"LitePad.exe",exe)
    assert len(list(tmp.iterdir()))==1
    ini=tmp/"LitePad.ini"
    start_time=time.perf_counter()
    proc=start()
    try:
        h=wait(proc,lambda:window(proc.pid))
        ed=wait(proc,lambda:user.FindWindowExW(h,None,"Scintilla",None))
        wait(proc,lambda:"LitePad" in caption(h) and " – " in caption(h))
        assert msg(ed,2006)==0
        print("PASS isolated launch, no input dependencies. Observed start to responsive hidden window %.1f ms" % ((time.perf_counter()-start_time)*1000),flush=True)
        memory(proc)
        filename=tmp/"带 空格的文本.txt"
        data="LitePad 中文\r\nline 2\n".encode("utf-8")
        filename.write_bytes(data)
        sub=start(str(filename))
        assert sub.wait(8)==0
        wait(proc,lambda:filename.name in caption(h))
        assert msg(ed,2006)==len(data)
        print("PASS single instance IPC and Unicode file path",flush=True)
        msg(ed,2004)
        wait(proc,lambda:caption(h).startswith("*"))
        assert msg(ed,2006)==0
        wait(proc,lambda:list(tmp.glob("session/*/*.tmp")))
        print("PASS autosnapshot written while editor remains open",flush=True)
        close(proc,h)
        assert filename.read_bytes()==data
        assert list(tmp.rglob("*.ini")) == [ini]
        draft_dir = next(tmp.glob("session/*/*.tmp")).parent
        group = "Session." + draft_dir.name.title()
        assert read_ini(ini)[group].getint("Count") == 1
        print("PASS session snapshot without overwriting the document",flush=True)
        proc=start()
        h=wait(proc,lambda:window(proc.pid))
        ed=wait(proc,lambda:user.FindWindowExW(h,None,"Scintilla",None))
        wait(proc,lambda:caption(h).startswith("*") and filename.name in caption(h))
        assert msg(ed,2006)==0
        close(proc,h)
        print("PASS unsaved empty draft restored in a fresh process",flush=True)
        clean=tmp/"已保存的文档.txt"
        clean.write_text("keep on disk",encoding="utf-8")
        proc=start(str(clean))
        h=wait(proc,lambda:window(proc.pid))
        wait(proc,lambda:clean.name in caption(h))
        close(proc,h)
        assert read_ini(ini)[group].getint("Count") == 2
        content=ini.read_text(encoding="utf-8")
        assert "RestoreSession=1" in content
        ini.write_text(content.replace("RestoreSession=1","RestoreSession=2"),encoding="utf-8")
        proc=start()
        h=wait(proc,lambda:window(proc.pid))
        wait(proc,lambda:caption(h).startswith("*") and filename.name in caption(h))
        ed=wait(proc,lambda:user.FindWindowExW(h,None,"Scintilla",None))
        assert msg(ed,2006)==0
        close(proc,h)
        session = read_ini(ini)
        assert session[group].getint("Count") == 1 and group + ".Tab1" not in session
        assert Path(session[group + ".Tab0"]["Path"]) == filename
        assert clean.read_bytes()==b"keep on disk" and filename.read_bytes()==data
        print("PASS drafts-only restart ignores clean files from a previous full session",flush=True)

        # Simulate an upgrade from three legacy stores next to existing preferences.
        source = "发布事项\r\n验收范围\r\n检查项目\r\n• 检查附件\r\n".encode("utf-8")
        heading_size = len("发布事项".encode("utf-8"))
        stride = heading_size + 2
        spans = f"0,{heading_size},4;{stride},{stride + heading_size},8;{2 * stride},{2 * stride + heading_size},12;"
        draft_fingerprint = fingerprint(source)
        note = draft_dir / "23-11-1.tmp"
        note.write_bytes(source)
        manifest = draft_dir / "session.ini"
        manifest.write_text(
            "[Session]\nCount=1\nActive=0\n\n[Tab0]\nName=格式草稿\n"
            f"Draft={note.name}\nLanguage=0\nNoteSpans={spans}\n"
            f"NoteFingerprint={draft_fingerprint}\n",
            encoding="utf-8",
        )
        other = "admin" if draft_dir.name == "user" else "user"
        other_group = "Session." + other.title()
        other_dir = draft_dir.parent / other
        other_dir.mkdir(exist_ok=True)
        (other_dir / "24-11-1.tmp").write_bytes(b"other window draft")
        (other_dir / "session.ini").write_text(
            "[Session]\nCount=1\nActive=0\n[Tab0]\nName=另一会话\nDraft=24-11-1.tmp\n", encoding="utf-8"
        )
        styled = (tmp / "样式文档.txt").resolve()
        source_path = str(styled).lower()
        style_group = "Note." + fingerprint(source_path.encode("utf-8"))
        styled.write_bytes(source)
        (tmp / "LitePad样式.ini").write_text(
            f"[{style_group}]\nPath={source_path}\nFingerprint={draft_fingerprint}\nSpans={spans}\n",
            encoding="utf-8",
        )
        ini.write_text("[Editor]\nRestoreSession=2\nFontSize=16\n[Custom]\nKeep=yes\n", encoding="utf-8")

        # Failed migration still loads the old data and leaves every old store recoverable.
        ini.chmod(0o444)
        proc = start()
        h = wait(proc, lambda: window(proc.pid))
        wait(proc, lambda: "格式草稿" in caption(h))
        assert len(list(tmp.rglob("*.ini"))) == 4
        proc.terminate()
        proc.wait(5)
        ini.chmod(0o666)

        proc = start()
        h = wait(proc, lambda: window(proc.pid))
        wait(proc, lambda: "格式草稿" in caption(h))
        ed = wait(proc, lambda: user.FindWindowExW(h, None, "Scintilla", None))
        assert msg(ed, 2006) == len(source)
        levels = [msg(ed, 2010, pos) for pos in (0, stride, 2 * stride)]  # SCI_GETSTYLEAT
        assert levels == [4, 8, 12]
        assert all(msg(ed, 2483, style) == 1 for style in levels)  # SCI_STYLEGETBOLD
        sizes = [msg(ed, 2485, style) for style in levels + [0]]  # SCI_STYLEGETSIZE
        assert all(a > b for a, b in zip(sizes, sizes[1:]))

        # Queue Enter through the GUI message loop, including its normal key translation.
        split = len("发布".encode("utf-8"))
        msg(ed, 2025, split)  # SCI_GOTOPOS
        assert user.PostMessageW(ed, 0x100, 0x0d, 1)
        wait(proc, lambda: msg(ed, 2006) == len(source) + 2)
        assert msg(ed, 2010, 0) == 4 and msg(ed, 2010, split + 2) == 0
        msg(ed, 2176)  # SCI_UNDO
        assert msg(ed, 2006) == len(source) and msg(ed, 2010, split) == 4

        bullet_start = len(source) - 2
        msg(ed, 2025, bullet_start)
        assert user.PostMessageW(ed, 0x100, 0x0d, 1)
        added = "\r\n• ".encode("utf-8")
        wait(proc, lambda: msg(ed, 2006) == len(source) + len(added))
        assert bytes(msg(ed, 2007, bullet_start + i) & 255 for i in range(len(added))) == added
        assert user.PostMessageW(ed, 0x100, 0x0d, 1)
        wait(proc, lambda: msg(ed, 2006) == len(source) + 2)
        msg(ed, 2176)
        msg(ed, 2176)
        assert msg(ed, 2006) == len(source)
        print("PASS GUI Enter starts body after a heading, continues a bullet, and exits an empty bullet",
              flush=True)

        close(proc, h)
        assert note.read_bytes() == source
        migrated = read_ini(ini)
        assert list(tmp.rglob("*.ini")) == [ini]
        assert migrated[group + ".Tab0"]["NoteFingerprint"] == draft_fingerprint
        assert migrated[other_group + ".Tab0"]["Draft"] == "24-11-1.tmp"
        assert migrated[style_group]["Spans"] == spans
        assert migrated["Editor"].getint("FontSize") == 16 and migrated["Custom"]["Keep"] == "yes"
        print("PASS three heading levels survive process restart alongside a plain-text draft", flush=True)
        proc = start(str(styled))
        h = wait(proc, lambda: window(proc.pid))
        wait(proc, lambda: styled.name in caption(h))
        ed = wait(proc, lambda: user.FindWindowExW(h, None, "Scintilla", None))
        assert [msg(ed, 2010, pos) for pos in (0, stride, 2 * stride)] == [4, 8, 12]
        close(proc, h)
        assert styled.read_bytes() == source and list(tmp.rglob("*.ini")) == [ini]
        assert (other_dir / "24-11-1.tmp").read_bytes() == b"other window draft"
        print("PASS migration preserves preferences, styles and both session scopes in LitePad.ini", flush=True)
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(5)
if __name__=="__main__":run()
