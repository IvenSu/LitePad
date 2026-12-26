# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Compare packaged builds. Only run private copies, never the workspace user's executable."""
from pathlib import Path
import ctypes as ct
import ctypes.wintypes as w
import argparse, time, subprocess, shutil, hashlib, os, platform, statistics, re
from portable import root, user, window, msg, caption, close, fingerprint

checks=root/"build"/"checks"
folder=checks/("bench-"+str(time.time_ns()))
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("rounds",type=int,nargs="?",default=9)
parser.add_argument("--baseline",choices=["1.0","1.2.0","1.3.3","1.3.4"],default="1.3.4")
args=parser.parse_args()
repeats=args.rounds
baseline=args.baseline
if repeats<=0: parser.error("rounds must be positive")
project=(root/"CMakeLists.txt").read_text(encoding="utf-8")
current=re.search(r"project\(LitePad VERSION ([0-9.]+)",project).group(1)
before={"1.0":("v1.0-baseline","34ad5c062f265982f85576375d86f4be098c1659c490a5fca0f02c38a48eb01c"),
        "1.2.0":("v1.2-baseline","c5409688359a55cb538a2ff362fc695b32afce8cb4e577528a8bbec9d565a357"),
        "1.3.3":("v1.3.3-baseline","695a3cf44c38972d371d30ff5357cb9647640f23ef7e32d66dbfd9a895dd0c1c"),
        "1.3.4":("v1.3.4-baseline","022fb5b5162c7c3bf4c71392f786430b5523bd831dfed2526042bdbaae3e9bc8")}
archive,expected=before[baseline]
source={baseline:checks/archive/"LitePad.exe",current:root/"LitePad.exe"}
def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
if not source[baseline].is_file() or digest(source[baseline]) != expected:
    parser.error(f"Optional benchmark requires {source[baseline]} (SHA256 {expected}).")
folder.mkdir(parents=True)
targets={}
for name,src in source.items():
    exe=folder/name/"LitePad.exe"
    exe.parent.mkdir()
    shutil.copyfile(src,exe)
    targets[name]=exe

class Counters(ct.Structure):
    _fields_=[("cb",w.DWORD),("faults",w.DWORD)]+[(s,ct.c_size_t) for s in (
        "peak","ws","paged_peak","paged","pool_peak","pool","pagefile","pagefile_peak","private")]
psapi=ct.WinDLL("psapi")
user.WaitForInputIdle.argtypes=[w.HANDLE,w.DWORD]
def memory(handle):
    counters=Counters()
    counters.cb=ct.sizeof(counters)
    assert psapi.GetProcessMemoryInfo(handle,ct.byref(counters),counters.cb)
    return (counters.ws/1048576,counters.private/1048576,counters.peak/1048576)

def probe(exe,sample,session=None):
    config = session if session is not None else b"[Editor]\r\nRestoreSession=0\r\nRecent=0\r\n"
    (exe.parent/"LitePad.ini").write_bytes(config)
    si=subprocess.STARTUPINFO()
    si.dwFlags|=subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow=0
    args=[exe]+([sample] if sample and session is None else [])
    size=sample.stat().st_size if sample else 0
    env={**os.environ,"TMP":str(exe.parent),"TEMP":str(exe.parent)}
    start=time.perf_counter_ns()
    proc=subprocess.Popen(args,cwd=exe.parent,startupinfo=si,env=env)
    try:
        handle=w.HANDLE(int(proc._handle))
        assert user.WaitForInputIdle(handle,15000)==0
        h=window(proc.pid)
        limit=time.monotonic()+12
        while True:
            if not h: h=window(proc.pid)
            if h and " – " in caption(h) and (not sample or sample.name in caption(h)):
                edit=user.FindWindowExW(h,None,"Scintilla",None)
                if edit and msg(edit,2006)==size:
                    if session is None or msg(edit,2010,0)==4:  # SCI_GETSTYLEAT
                        break
            assert proc.poll() is None and time.monotonic()<limit
            time.sleep(.001)
        ms=(time.perf_counter_ns()-start)*1e-6
        time.sleep(.25)
        assert msg(edit,2006)==size
        data=memory(handle)
        close(proc,h)
        return (ms,*data)
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(5)

def sample(name,chunk,n):
    p=folder/name
    p.write_bytes((chunk*(n//len(chunk)+1))[:n])
    return p
def session_fixture():
    tabs, styled_notes = 24, 240
    text = b"Project notes\r\n" * 250
    end = text.index(b"\r")
    content_key = fingerprint(text)
    paths = [folder / f"会话笔记-{i + 1}.txt" for i in range(styled_notes)]
    for p in paths[:tabs]:
        p.write_bytes(text)
    sections = ["[Editor]\nRestoreSession=1\nRecent=0\n"]
    for scope in ("User", "Admin"):
        group = f"Session.{scope}"
        sections.append(f"[{group}]\nCount={tabs}\nActive={tabs - 1}\n")
        for i,p in enumerate(paths[:tabs]):
            sections.append(f"[{group}.Tab{i}]\nPath={p}\nLanguage=0\n")
    for p in paths:
        key = str(p).lower()
        sections.append(f"[Note.{fingerprint(key.encode('utf-8'))}]\n"
                        f"Path={key}\nFingerprint={content_key}\nSpans=0,{end},4;\n")
    return paths[tabs - 1], "\n".join(sections).encode("utf-8")
code=sample("source.py",b"def get_line(items):\r\n    return [item for item in items if item.startswith('INFO')]\r\n\r\n",512*1024)
log=sample("large.log",b"2026-12-11 10:05:15 INFO app=LitePad channel=ui request=1800 status=200 duration=24ms size=8192\r\n",50*1024*1024)
report=[f"LitePad {baseline} 与 {current} 性能对比",platform.platform()+"  "+platform.machine(),
        "分别启动两个 x64 发布程序的独立副本。每项预热一轮，再交替先后顺序各测 %d 次，取中位数。"%repeats,
        "计时从创建进程前到主窗口标题就绪、Scintilla 响应且字节数与输入一致。关闭最近记录，各场景使用相同设置。",
        "隐藏窗口，使用系统文件缓存，不含桌面合成与首帧显示，未清空缓存。此值不能证明冷启动达标。",
        "就绪后等待 250 ms 测工作集、专用提交和峰值工作集。全程不调用工作集裁剪或清理缓存。1 MiB = 1,048,576 字节。"]
for version,exe in targets.items(): report.append(f"{version}  {exe.stat().st_size} bytes  SHA256 {digest(exe)}")
raw=[]
scenes = [("空白页", None, None), ("512 KiB Python", code, None), ("50 MiB 日志", log, None)]
if baseline in ("1.3.3", "1.3.4"):
    target,session = session_fixture()
    scenes.append(("恢复 24 个笔记标签", target, session))
    report.append("会话样本包含 24 个小型纯文本文件和 240 项样式记录。以最后一个标签及其标题样式就绪为准。")
for scene,s,session in scenes:
    rows={name:[] for name in targets}
    for i in range(repeats+1):
        for version in list(targets)[::1 if i%2 else -1]:
            data=probe(targets[version],s,session)
            raw.append(f"{scene}\t{version}\t{i}\t"+"\t".join(f"{x:.3f}" for x in data))
            if i: rows[version].append(data)
    report.append("\n"+scene)
    med={}
    for version,row in rows.items():
        med[version]=[statistics.median(col) for col in zip(*row)]
        report.append("%s    %.2f ms    工作集 %.2f MiB    专用提交 %.2f MiB    峰值工作集 %.2f MiB"%(version,*med[version]))
    report.append("变化    耗时 %+.1f%%    工作集 %+.1f%%    专用提交 %+.1f%%    峰值工作集 %+.1f%%"%tuple((b/a-1)*100 for a,b in zip(med[baseline],med[current])))
    print("\n".join(report[-4:]),flush=True)
report+=["\n原始数据（第 0 轮为预热，不计入中位数）","场景\t版本\t轮次\t耗时 ms\t工作集 MiB\t专用提交 MiB\t峰值工作集 MiB",*raw]
(folder/"LitePad性能对比.txt").write_text("\n".join(report)+"\n",encoding="utf-8-sig")
if repeats>=9:
    shutil.copyfile(folder/"LitePad性能对比.txt",checks/f"LitePad {baseline} 与 {current} 性能对比.txt")
print(folder)
log.unlink()
