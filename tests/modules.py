# Copyright (C) 2026 IvenSu
# SPDX-License-Identifier: GPL-3.0-only
"""Resident code/data of the isolated LitePad image and its Windows libraries."""
from portable import *
from ctypes import wintypes as t
ps=ct.WinDLL("psapi")
class Mod(ct.Structure):
    _fields_=[("base",ct.c_size_t),("size",w.DWORD),("entry",ct.c_size_t)]
class Page(ct.Structure):
    _fields_=[("address",ct.c_size_t),("flags",ct.c_size_t)]
def modules(proc):
    h=t.HANDLE(int(proc._handle))
    mods=(t.HMODULE*512)()
    n=t.DWORD()
    assert ps.EnumProcessModules(h,mods,ct.sizeof(mods),ct.byref(n))
    tally=[]
    for addr in mods[:n.value//ct.sizeof(t.HMODULE)]:
        path=ct.create_unicode_buffer(2048)
        m=Mod()
        module=t.HMODULE(addr)
        if not ps.GetModuleFileNameExW(h,module,path,len(path)): continue
        if not ps.GetModuleInformation(h,module,ct.byref(m),ct.sizeof(m)): continue
        pages=(Page*((m.size+4095)//4096))()
        for i,p in enumerate(pages): p.address=m.base+i*4096
        if not ps.QueryWorkingSetEx(h,pages,ct.sizeof(pages)): continue
        tally.append((sum(4 for p in pages if p.flags&1),Path(path.value).name))
    print("KiB resident",sum(a for a,b in tally))
    for kb,name in sorted(tally,reverse=True)[:40]: print(kb,name)
if __name__=="__main__":
    tmp.mkdir(parents=True)
    shutil.copyfile(root/"LitePad.exe",exe)
    proc=start()
    try:
        h=wait(proc,lambda:window(proc.pid))
        wait(proc,lambda:" – " in caption(h))
        time.sleep(.25)
        memory(proc)
        modules(proc)
        close(proc,h)
    finally:
        if proc.poll() is None: proc.terminate()
