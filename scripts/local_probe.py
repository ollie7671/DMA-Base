#!/usr/bin/env python3
"""Direct (no DMA) local-process memory probe for Marathon offset work.

Read-only user-mode access: OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_INFORMATION)
+ ReadProcessMemory + VirtualQueryEx + module list.  No driver, no injection,
no writes, no thread suspension.  Works on the PC that runs the game.

The three anchor signatures and the validation rules are copied from the ref
payload DLL analysis (docs/REF-PAYLOAD-ANCHORS.md); they are resolved at run
time from the game's unpacked .text so they survive patches that only move
globals.

Examples (game running locally):
    python local_probe.py info Marathon.exe
    python local_probe.py anchors Marathon.exe
    python local_probe.py sig Marathon.exe "48 83 EC 40 48 8B 05 ?? ?? ?? ??"
    python local_probe.py posedump Marathon.exe
    python local_probe.py read Marathon.exe 0x7FF72D360000 64
    python local_probe.py regions Marathon.exe
"""
import ctypes
import ctypes.wintypes as wt
import re
import struct
import sys
import time

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
MEM_COMMIT = 0x1000
MEM_PRIVATE = 0x20000
PAGE_GUARD = 0x100
PAGE_NOACCESS = 0x01
READABLE = {0x02, 0x04, 0x08, 0x20, 0x40, 0x80}  # R, RW, WC, XR, XRW, XWC

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)


class MODULEINFO(ctypes.Structure):
    _fields_ = [("lpBaseOfDll", ctypes.c_void_p), ("SizeOfImage", wt.DWORD),
                ("EntryPoint", ctypes.c_void_p)]


class MEMORY_BASIC_INFORMATION64(ctypes.Structure):
    _fields_ = [("BaseAddress", ctypes.c_ulonglong), ("AllocationBase", ctypes.c_ulonglong),
                ("AllocationProtect", wt.DWORD), ("__alignment1", wt.DWORD),
                ("RegionSize", ctypes.c_ulonglong), ("State", wt.DWORD),
                ("Protect", wt.DWORD), ("Type", wt.DWORD), ("__alignment2", wt.DWORD)]


k32.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k32.OpenProcess.restype = wt.HANDLE
k32.CloseHandle.argtypes = [wt.HANDLE]
k32.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
                                  ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.ReadProcessMemory.restype = wt.BOOL
k32.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_void_p,
                               ctypes.POINTER(MEMORY_BASIC_INFORMATION64), ctypes.c_size_t]
k32.VirtualQueryEx.restype = ctypes.c_size_t
psapi.EnumProcessModulesEx.argtypes = [wt.HANDLE, ctypes.POINTER(ctypes.c_void_p),
                                       wt.DWORD, ctypes.POINTER(wt.DWORD), wt.DWORD]
psapi.EnumProcessModulesEx.restype = wt.BOOL
psapi.GetModuleBaseNameW.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.LPWSTR, wt.DWORD]
psapi.GetModuleBaseNameW.restype = wt.DWORD
psapi.GetModuleInformation.argtypes = [wt.HANDLE, ctypes.c_void_p,
                                       ctypes.POINTER(MODULEINFO), wt.DWORD]
psapi.GetModuleInformation.restype = wt.BOOL


class Process:
    def __init__(self, name_or_pid):
        self.pid = self._find_pid(name_or_pid)
        self.h = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, self.pid)
        if not self.h:
            raise OSError("OpenProcess failed for pid %d: %d" % (self.pid, ctypes.get_last_error()))

    @staticmethod
    def _find_pid(name_or_pid):
        try:
            return int(name_or_pid)
        except ValueError:
            pass
        import subprocess
        out = subprocess.check_output(["tasklist", "/FO", "CSV", "/NH"], text=True, errors="replace")
        want = name_or_pid.lower()
        if not want.endswith(".exe"):
            want += ".exe"
        for line in out.splitlines():
            parts = [p.strip('"') for p in line.split('","')]
            if len(parts) >= 2 and parts[0].lower() == want:
                return int(parts[1])
        raise SystemExit("process not found: " + name_or_pid)

    def close(self):
        if self.h:
            k32.CloseHandle(self.h)
            self.h = None

    def modules(self):
        arr = (ctypes.c_void_p * 1024)()
        need = wt.DWORD()
        if not psapi.EnumProcessModulesEx(self.h, arr, ctypes.sizeof(arr), ctypes.byref(need), 3):
            return []
        n = need.value // ctypes.sizeof(ctypes.c_void_p)
        out = []
        for i in range(n):
            base = arr[i]
            buf = ctypes.create_unicode_buffer(260)
            psapi.GetModuleBaseNameW(self.h, base, buf, 260)
            mi = MODULEINFO()
            sz = 0
            if psapi.GetModuleInformation(self.h, base, ctypes.byref(mi), ctypes.sizeof(mi)):
                sz = mi.SizeOfImage
            out.append((buf.value, base or 0, sz))
        return out

    def module(self, name):
        want = name.lower()
        if not want.endswith(".exe"):
            want += ".exe"
        for mname, base, size in self.modules():
            if mname.lower() == want:
                return mname, base, size
        raise SystemExit("module not found: " + name)

    def read(self, addr, size):
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_size_t()
        ok = k32.ReadProcessMemory(self.h, ctypes.c_void_p(addr), buf, size, ctypes.byref(got))
        if not ok and got.value == 0:
            return None
        return buf.raw[:got.value]

    def read_u64(self, addr):
        b = self.read(addr, 8)
        return struct.unpack("<Q", b)[0] if b and len(b) == 8 else None

    def read_u32(self, addr):
        b = self.read(addr, 4)
        return struct.unpack("<I", b)[0] if b and len(b) == 4 else None

    def regions(self, private_only=False, writable_only=False):
        out = []
        addr = 0x10000
        mbi = MEMORY_BASIC_INFORMATION64()
        while addr < 0x7FFFFFFFFFFF:
            r = k32.VirtualQueryEx(self.h, ctypes.c_void_p(addr), ctypes.byref(mbi), ctypes.sizeof(mbi))
            if not r:
                break
            if (mbi.State == MEM_COMMIT and (not private_only or mbi.Type == MEM_PRIVATE)
                    and (not writable_only or (mbi.Protect & 0xCC) in (0x04, 0x08, 0x40, 0x80))
                    and not (mbi.Protect & PAGE_GUARD) and mbi.Protect != PAGE_NOACCESS):
                out.append((mbi.BaseAddress, mbi.RegionSize, mbi.Protect, mbi.Type))
            nxt = mbi.BaseAddress + mbi.RegionSize
            if nxt <= addr:
                break
            addr = nxt
        return out


def parse_pattern(pat):
    out = []
    for tok in pat.split():
        t = tok.strip()
        if "?" in t:
            out.append(b".")
        else:
            out.append(("\\x%02x" % int(t, 16)).encode())
    return b"".join(out)


def find_pattern(proc, base, size, pat, chunk=64 << 20, limit=200):
    """Find byte pattern (?? wildcards) in [base, base+size)."""
    rx = re.compile(parse_pattern(pat), re.DOTALL)
    res = []
    off = 0
    while off < size and len(res) < limit:
        n = min(chunk + 64, size - off)
        b = proc.read(base + off, n)
        if b is not None and len(b) < n and len(b) >= (1 << 20):
            step = len(b)  # partial read before a hole: scan what we got, continue after it
        elif b is None or len(b) < n:
            b2 = proc.read(base + off, min(1 << 20, size - off))
            if not b2:
                off += 1 << 20
                continue
            b = b2
            step = len(b2)
        else:
            step = chunk
        for m in rx.finditer(b):
            pos = m.start()
            if pos < step:
                res.append(base + off + pos)
                if len(res) >= limit:
                    break
        off += step
    return res


def ok_ptr(v):
    return v is not None and 0x10000 < v < 0x7FEFFFFF0000


def check_playerarray(proc, hdr):
    b = proc.read(hdr, 0x20)
    if not b or len(b) < 0x20:
        return None
    ptr = struct.unpack_from("<Q", b, 8)[0]
    stride, count = struct.unpack_from("<II", b, 0x10)
    if ok_ptr(ptr) and 0x40 <= stride < 0x2000 and 1 <= count <= 0x40 and count <= stride:
        return {"ptr": ptr, "stride": stride, "count": count}
    return None


def check_three(proc, ptr_g, stride_g, count_g):
    ptr = proc.read_u64(ptr_g)
    stride = proc.read_u32(stride_g)
    count = proc.read_u32(count_g)
    if ok_ptr(ptr) and stride is not None and 0x40 <= stride < 0x2000 \
            and count is not None and 1 <= count <= 50000:
        return {"ptr": ptr, "stride": stride, "count": count}
    return None


SIG_PLAYERARRAY = ("48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? "
                   "48 8B 48 08 48 8B 59 10 48 8B CF E9")
SIG_MASTERTABLE = "48 8D 64 24 08 4C 8B 05 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? E9"
SIG_POOLB = ("41 81 E0 FF 1F 00 00 C1 F8 0D 8B D0 0F B7 C0 81 CA 00 00 FC 0F "
             "C1 EA 12 23 D0 48 8B 05 ?? ?? ?? ?? C1 E2 06")


def cmd_anchors(proc, modname):
    mname, base, size = proc.module(modname)
    print("module %s base %#x size %#x" % (mname, base, size))
    # PlayerArray: candidate global at hit+11+disp32 -> header at global
    hits = find_pattern(proc, base + 0x1000, size - 0x1000, SIG_PLAYERARRAY, limit=100)
    print("PlayerArray sig hits:", len(hits))
    for h in hits:
        disp = struct.unpack("<i", proc.read(h + 7, 4))[0]
        g = h + 11 + disp
        v = check_playerarray(proc, g)
        if v:
            print("  PlayerArray global RVA %#x -> ptr %#x stride %#x count %d" %
                  (g - base, v["ptr"], v["stride"], v["count"]))
    # master table: mov r8,[rip+d0] at +5 -> stride/count pair; mov rdx,[rip+d1] at +12 -> ptr.
    # ref reads ptr global at g_ptr, stride u32 at g_stride, count u32 at g_stride+8.
    hits = find_pattern(proc, base + 0x1000, size - 0x1000, SIG_MASTERTABLE, limit=100)
    print("master-table sig hits:", len(hits))
    for h in hits:
        d0 = struct.unpack("<i", proc.read(h + 8, 4))[0]
        d1 = struct.unpack("<i", proc.read(h + 15, 4))[0]
        g_stride = h + 12 + d0
        g_ptr = h + 19 + d1
        v = check_three(proc, g_ptr, g_stride, g_stride + 8)
        if v:
            print("  master-table globals RVA ptr %#x stride %#x count %#x -> ptr %#x stride %#x count %d" %
                  (g_ptr - base, g_stride - base, g_stride + 8 - base, v["ptr"], v["stride"], v["count"]))
    # poolB: handle-pool global at hit+33+disp32 (mov rax,[rip+disp] at +26)
    hits = find_pattern(proc, base + 0x1000, size - 0x1000, SIG_POOLB, limit=100)
    print("poolB sig hits:", len(hits))
    for h in hits:
        disp = struct.unpack("<i", proc.read(h + 29, 4))[0]
        g = h + 33 + disp
        pool = proc.read_u64(g)
        if ok_ptr(pool):
            head = proc.read(pool, 0x40)
            if head:
                q = struct.unpack("<8Q", head)
                print("  poolB global RVA %#x -> pool %#x head %s" % (g - base, pool, [hex(x) for x in q]))
                desc = q[0]
                print("    descriptor table %#x" % desc)


def cmd_sig(proc, modname, pat, maxhits=40):
    mname, base, size = proc.module(modname)
    hits = find_pattern(proc, base + 0x1000, size - 0x1000, pat, limit=maxhits)
    print("%d hit(s) in %s .text:" % (len(hits), mname))
    for h in hits:
        print("  RVA %#x  (%#x)" % (h - base, h))


def cmd_read(proc, addr, size):
    b = proc.read(addr, size)
    if b is None:
        print("unreadable")
        return
    for o in range(0, len(b), 16):
        row = b[o:o + 16]
        asc = "".join(chr(c) if 32 <= c < 127 else "." for c in row)
        print("%#x %-47s |%s|" % (addr + o, row.hex(" "), asc))


def cmd_info(proc, modname):
    print("pid", proc.pid)
    for mname, base, size in proc.modules():
        if modname is None or mname.lower() == (modname.lower() if modname.lower().endswith(".exe") else modname.lower() + ".exe"):
            print("  %-24s %#x  size %#x" % (mname, base, size))


def cmd_regions(proc):
    regs = proc.regions(private_only=True)
    tot = sum(r[1] for r in regs)
    print("%d private readable regions, %.1f MB" % (len(regs), tot / 1e6))
    for base, size, prot, typ in sorted(regs, key=lambda r: -r[1])[:40]:
        print("  %#014x %8.2f MB prot %#x" % (base, size / 1e6, prot))


def cmd_posedump(proc, limit_mb=4096):
    """Scan private readable memory for the 0x50 pose descriptor (heap sweep)."""
    import numpy as np
    regs = [r for r in proc.regions(private_only=True) if 0x10000 <= r[1] <= 0x4000000]
    regs.sort(key=lambda r: -r[1])
    budget = limit_mb << 20
    done = 0
    found = []
    t0 = time.time()
    for base, size, prot, typ in regs:
        if done > budget:
            break
        b = proc.read(base, size)
        if not b or len(b) < 0x100:
            continue
        done += len(b)
        if len(b) < 0x50:
            continue
        f = np.frombuffer(b[:len(b) // 4 * 4], dtype="<f4")
        # root pos at pos_addr (w == 1.0): index fi; descriptor st = pos_addr - 0x40
        idx = np.flatnonzero(f[3::8] == 1.0) * 8  # quick coarse prefilter (8-float alignment)
        cand = []
        for i in idx:
            pos = i * 4
            if pos < 0x48 or pos + 16 > len(b):
                continue
            x, y, z = f[i], f[i + 1], f[i + 2]
            if not (abs(x) < 5000 and abs(y) < 5000 and abs(z) < 5000):
                continue
            cnt = struct.unpack_from("<q", b, pos - 0x28)[0]
            if not (70 <= cnt <= 160):
                continue
            qx, qy, qz, qw = struct.unpack_from("<4f", b, pos - 0x10)
            n = qx * qx + qy * qy + qz * qz + qw * qw
            if not (0.95 < n < 1.05):
                continue
            ptr = struct.unpack_from("<Q", b, pos - 0x18)[0]
            if not ok_ptr(ptr):
                continue
            cand.append((base + pos - 0x40, cnt, round(x, 2), round(y, 2), round(z, 2), ptr))
        found += cand
    print("scanned %.0f MB in %.1fs, pose descriptors: %d" % (done / 1e6, time.time() - t0, len(found)))
    seen = {}
    for st, cnt, x, y, z, ptr in found:
        key = (cnt, x, y, z)
        seen.setdefault(key, []).append(st)
    for (cnt, x, y, z), addrs in sorted(seen.items(), key=lambda kv: -len(kv[1]))[:60]:
        print("  count %3d root (%8.2f %8.2f %8.2f) copies %d e.g. %#x" % (cnt, x, y, z, len(addrs), addrs[0]))


def cmd_image(proc, modname, outpath):
    """Dump a module image (as mapped in memory) - feed to Ghidra/REA."""
    mname, base, size = proc.module(modname)
    with open(outpath, "wb") as f:
        off = 0
        while off < size:
            n = min(16 << 20, size - off)
            b = proc.read(base + off, n)
            if b is None:
                b = proc.read(base + off, min(1 << 20, n)) or b""
            f.write(b)
            off += n
    print("wrote %s (%#x bytes) for %s base %#x" % (outpath, size, mname, base))


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 0
    cmd, procname = argv[1], argv[2]
    proc = Process(procname)
    try:
        if cmd == "info":
            cmd_info(proc, argv[3] if len(argv) > 3 else None)
        elif cmd == "regions":
            cmd_regions(proc)
        elif cmd == "read":
            cmd_read(proc, int(argv[3], 16), int(argv[4], 0) if len(argv) > 4 else 0x100)
        elif cmd == "sig":
            cmd_sig(proc, argv[3], argv[4], int(argv[5]) if len(argv) > 5 else 40)
        elif cmd == "anchors":
            cmd_anchors(proc, argv[3] if len(argv) > 3 else "Marathon.exe")
        elif cmd == "posedump":
            cmd_posedump(proc, int(argv[3]) if len(argv) > 3 else 4096)
        elif cmd == "image":
            cmd_image(proc, argv[3], argv[4])
        else:
            print(__doc__)
    finally:
        proc.close()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
