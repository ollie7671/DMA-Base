#!/usr/bin/env python3
"""Marathon 249798 offset / pointer self-check and update-recovery helper.

Read-only, MemProcFS (vmm) python, no ref and no game-side HTTP API.

Usage (from the DMA-Base/scripts folder):
  python marathon_offsets.py check [--pid PID]
  python marathon_offsets.py sig                 # re-derive anchor RVAs from game .text signatures
  python marathon_offsets.py edges               # pose_handle -> pose entity -> skeleton handle graph
  python marathon_offsets.py scan-window [LO HI] # locate the 0x50 pose-descriptor heap window

MemProcFS python folder (vmm.dll, vmmpyc.pyd, memprocfs.py):
  default C:\\Users\\ollie\\Downloads\\MemProcFS_files_and_binaries-win_x64-latest
  override with --sdk PATH or env MARATHON_MEMPROFS.
"""
import argparse
import os
import struct
import sys
import time

DEFAULT_SDK = r"C:\Users\ollie\Downloads\MemProcFS_files_and_binaries-win_x64-latest"

# ---------------------------------------------------------------------------
# Offsets for build 249798.26.12.10.2300.gol_retail.rc (module RVAs; base is ASLR)
# ---------------------------------------------------------------------------
RVA_PLAYER_ARRAY = 0x34F047C0      # header: u64 ptr@+8, u32 stride@+0x10, u32 count@+0x14, u32 in-use@+0x18
RVA_MASTER_TABLE = 0x34600F20       # header: u64 ptr@+8, u32 stride@+0x10, u32 count@+0x14
RVA_HANDLE_POOL = 0x3659B6B0        # qword -> pool object -> descriptor table at pool+0
RVA_CAMERA_ROOT = 0x36AE5358        # -> +0x10 -> +0x8 -> object {view +0x10, proj +0x50, pos +0xBE0}
RVA_LOCAL_POS = 0x369A9560          # float4 local (camera) position

PLAYER_SLOT_STRIDE = 0x370
PLAYER_SLOTS = 32
OFF_SLOT_POSE_HANDLE = 0x90         # u32 pose handle -> descriptor 972 (0x3CC)
OFF_SLOT_ENC_POS = 0x100            # encrypted float4 (both qwords XOR key)
OFF_SLOT_TEAM = 0x120               # u32 actor/team id
OFF_SLOT_KEY_RVA = 0x124            # u32 module RVA of the key stub (u64 key in RAX at ret)
OFF_SLOT_PLAIN_POS = 0x310          # float4 plain position (local player slot only)

DESC_POSE_ENTITY = 972              # stride 0x150, id 0x80872; object +0x4C = skeleton handle (u32)
DESC_SKELETON = 964                 # stride 0x20, id 0x209087a (and 963 / id 0x209087b)
OFF_POSE_ENTITY_SKELETON = 0x4C

# Anchor byte signatures (game .text; the [rip+disp32] operand decodes the global RVA)
SIG_PLAYER_ARRAY = bytes.fromhex("488B4808488B5910488BCF")
SIG_PLAYER_ARRAY_PRE = bytes.fromhex("4883EC40488B05")
SIG_HANDLE_POOL = bytes.fromhex(
    "4181E0FF1F0000C1F80D8BD00FB7C081CA0000FC0FC1EA1223D0488B05")
SIG_MASTER_TABLE = bytes.fromhex("488D6424084C8B05")

TEXT_RVA = 0x1000
TEXT_SIZE = 0x32D9EEBC
IMAGE_SIZE = 0x3ACEF000

# 0x50-byte pose descriptor (skeleton instance), base = world-position float4 addr - 0x40:
#   +0x18 int64 bone count (81/85/88/96/103; 105 also seen), +0x28 bone array ptr,
#   +0x30 world quat (4 f32), +0x40 world pos (f32 x,y,z,1.0)
# bone record = 0x20 bytes: [quat 4f][x y z w=1.0]
ACTOR_WINDOW_DEFAULT = (0x1B9DB400000, 0x4700000)   # session 2026-12-19 PID 31080
ACTOR_WINDOW_PREV = (0x1BAD3800000, 0x4700000)      # session 2026-12-18 PID 21520


def load_memprocfs(sdk):
    sys.path.insert(0, sdk)
    import memprocfs  # noqa: F401
    return memprocfs


class V:
    def __init__(self, sdk, pid=0):
        self.mp = load_memprocfs(sdk)
        self.vmm = self.mp.Vmm(["-device", "fpga"])
        self.pid = pid or self._find_pid()
        self.proc = self.vmm.process(self.pid)
        self.base = None
        for m in self.proc.module_list():
            if str(m.name).lower() == "marathon.exe":
                self.base = m.base
                break
        if not self.base:
            raise SystemExit("Marathon.exe module not found")

    def _find_pid(self):
        for pr in self.vmm.process_list():
            if str(pr.name).lower() == "marathon.exe":
                return pr.pid
        raise SystemExit("Marathon.exe not running")

    def rd(self, va, sz, retries=3):
        for _ in range(retries):
            try:
                b = bytes(self.proc.memory.read(va, sz))
                if len(b) == sz:
                    return b
            except Exception:
                pass
            time.sleep(0.02)
        return None

    def u32(self, va):
        b = self.rd(va, 4)
        return struct.unpack("<I", b)[0] if b else None

    def u64(self, va):
        b = self.rd(va, 8)
        return struct.unpack("<Q", b)[0] if b else None


def decode_desc(v, handle):
    """handle -> (desc_index, entry_index, obj_va, base, stride, id)"""
    idx = handle & 0x1FFF
    desc = (handle >> 13) & 0x3FF
    pool = v.u64(v.base + RVA_HANDLE_POOL)
    if not pool:
        return None
    dt = v.u64(pool)
    d = v.rd(dt + desc * 0x40, 0x40)
    if not d:
        return None
    bp = struct.unpack_from("<Q", d, 8)[0]
    st = struct.unpack_from("<I", d, 0x30)[0]
    did = struct.unpack_from("<I", d, 0x38)[0]
    if not bp or not st:
        return None
    return desc, idx, bp + idx * st, bp, st, did


def camera_ok(v):
    """Transient root slot: retry like GojiWare read_camera_point."""
    for _ in range(24):
        a = v.u64(v.base + RVA_CAMERA_ROOT)
        if a and a > 0x10000:
            b = v.u64(a + 0x10)
            if b and b > 0x10000:
                c = v.u64(b + 8)
                if c and c > 0x10000:
                    m = v.rd(c + 0x10, 0x80)
                    if m and len(m) == 0x80:
                        mf = struct.unpack("<32f", m)
                        if 0.4 < mf[16] < 1.0 and 1.0 < mf[21] < 1.8 and abs(mf[26] + 1.0) < 0.05:
                            pos = v.rd(c + 0xBE0, 12)
                            pf = struct.unpack("<3f", pos) if pos else (0, 0, 0)
                            return True, a, (round(mf[16], 4), round(mf[21], 4)), tuple(round(x, 2) for x in pf)
        time.sleep(0.004)
    return False, 0, None, None


def cmd_check(v, args):
    print("pid %d  module base %#x  (image %#x)" % (v.pid, v.base, IMAGE_SIZE))
    ok = True
    h = v.rd(v.base + RVA_PLAYER_ARRAY, 0x20)
    ptr = struct.unpack_from("<Q", h, 8)[0]
    stride, count = struct.unpack_from("<II", h, 0x10)
    print("PlayerArray RVA %#x: ptr=%#x stride=%#x count=%d  %s" % (
        RVA_PLAYER_ARRAY, ptr, stride, count,
        "OK" if (0x10000 < ptr < 0x7FFFFFFFFFFF and stride == PLAYER_SLOT_STRIDE and count == PLAYER_SLOTS) else "MISMATCH"))
    ok &= stride == PLAYER_SLOT_STRIDE and count == PLAYER_SLOTS
    m = v.rd(v.base + RVA_MASTER_TABLE, 0x18)
    mp_, ms, mc = struct.unpack_from("<Q", m, 8)[0], struct.unpack_from("<I", m, 0x10)[0], struct.unpack_from("<I", m, 0x14)[0]
    print("Master table RVA %#x: ptr=%#x stride=%#x count=%#x" % (RVA_MASTER_TABLE, mp_, ms, mc))
    pool = v.u64(v.base + RVA_HANDLE_POOL)
    dt = v.u64(pool) if pool else None
    print("Handle pool RVA %#x: pool=%#x desc_table=%#x" % (RVA_HANDLE_POOL, pool or 0, dt or 0))
    for name, di in (("pose_entity", DESC_POSE_ENTITY), ("skeleton", DESC_SKELETON)):
        d = v.rd(dt + di * 0x40, 0x40)
        bp = struct.unpack_from("<Q", d, 8)[0]
        st = struct.unpack_from("<I", d, 0x30)[0]
        did = struct.unpack_from("<I", d, 0x38)[0]
        print("  desc %d (%s): base=%#x stride=%#x id=%#x" % (di, name, bp, st, did))
    okk, root, proj, pos = camera_ok(v)
    print("Camera chain RVA %#x -> +0x10 -> +0x8: ok=%s root=%#x proj[0,5]=%s pos=%s" % (
        RVA_CAMERA_ROOT, okk, root or 0, proj, pos))
    ok &= bool(okk)
    # occupied slots & pose handles
    occ = 0
    ph = []
    for s in range(count):
        r = v.rd(ptr + s * stride, 0x128)
        if not r:
            continue
        team = struct.unpack_from("<I", r, OFF_SLOT_TEAM)[0]
        key = struct.unpack_from("<I", r, OFF_SLOT_KEY_RVA)[0]
        if team or key:
            occ += 1
        hph = struct.unpack_from("<I", r, OFF_SLOT_POSE_HANDLE)[0]
        if hph not in (0, 0xFFFFFFFF):
            ph.append((s, hph))
    print("occupied-ish slots: %d ; slots with pose_handle: %d" % (occ, len(ph)))
    print("RESULT:", "PASS" if ok else "CHECK")


def cmd_edges(v, args):
    ptr = v.u64(v.base + RVA_PLAYER_ARRAY + 8)
    stride = v.u32(v.base + RVA_PLAYER_ARRAY + 0x10)
    n = 0
    for s in range(PLAYER_SLOTS):
        r = v.rd(ptr + s * stride, 0x128)
        if not r:
            continue
        ph = struct.unpack_from("<I", r, OFF_SLOT_POSE_HANDLE)[0]
        if ph in (0, 0xFFFFFFFF):
            continue
        d = decode_desc(v, ph)
        if not d:
            continue
        desc, idx, obj, bp, st, did = d
        o = v.rd(obj, 0x50)
        if not o:
            continue
        sk = struct.unpack_from("<I", o, OFF_POSE_ENTITY_SKELETON)[0]
        print("slot %2d pose_handle=%#010x desc=%d obj=%#x skeleton_handle=%#x" % (s, ph, desc, obj, sk))
        n += 1
    print("edges resolved:", n)


def cmd_sig(v, args):
    """Scan the game .text for the anchor signatures and print the RVAs they reference."""
    found = {"player_array": {}, "handle_pool": {}}
    step = 0x10000
    for off in range(TEXT_RVA, TEXT_RVA + TEXT_SIZE, step):
        n = min(step, TEXT_RVA + TEXT_SIZE - off)
        b = v.rd(v.base + off, n, retries=2)
        if not b or len(b) != n:
            continue
        # PlayerArray signature: 48 83 EC 40 48 8B 05 <disp> 48 8D 3D <disp> 48 8B 48 08 48 8B 59 10 48 8B CF
        pos = 0
        while True:
            i = b.find(SIG_PLAYER_ARRAY, pos)
            if i < 0:
                break
            pos = i + 1
            if i >= 20 and b[i - 18:i - 14] == SIG_PLAYER_ARRAY_PRE[:4] and b[i - 14:i - 11] == b"\x48\x8B\x05" \
                    and b[i - 7:i - 4] == b"\x48\x8D\x3D":
                disp = struct.unpack_from("<i", b, i - 11)[0]
                g = (v.base + off + i - 14 + 7 + disp) - v.base
                found["player_array"][g] = found["player_array"].get(g, 0) + 1
        # Handle pool (poolB) signature ends in 48 8B 05 <disp>
        pos = 0
        while True:
            i = b.find(SIG_HANDLE_POOL, pos)
            if i < 0:
                break
            pos = i + 1
            disp = struct.unpack_from("<i", b, i + len(SIG_HANDLE_POOL))[0]
            g = (v.base + off + i + len(SIG_HANDLE_POOL) + 4 + disp) - v.base
            found["handle_pool"][g] = found["handle_pool"].get(g, 0) + 1
    print("PlayerArray sig -> candidate global RVAs (validating headers):")
    for g, c in sorted(found["player_array"].items()):
        h = v.rd(v.base + g, 0x20)
        if not h:
            continue
        p8 = struct.unpack_from("<Q", h, 8)[0]
        st, cnt = struct.unpack_from("<II", h, 0x10)
        if 0x10000 < p8 < 0x7FFFFFFFFFFF and st == PLAYER_SLOT_STRIDE and cnt == PLAYER_SLOTS:
            print("  RVA %#x (hits=%d) ptr=%#x stride=%#x count=%d  <-- PlayerArray" % (g, c, p8, st, cnt))
        elif 0x10000 < p8 < 0x7FFFFFFFFFFF and 0x40 <= st <= 0x2000 and 1 <= cnt <= 0x2000:
            print("  RVA %#x (hits=%d) ptr=%#x stride=%#x count=%#x" % (g, c, p8, st, cnt))
    print("Handle pool sig -> candidate global RVAs:")
    for g, c in sorted(found["handle_pool"].items()):
        q = v.u64(v.base + g)
        print("  RVA %#x (hits=%d) -> %#x" % (g, c, q or 0))


def resolve_handle(v, h):
    """handle -> (object_or_component, (desc, stride, mask, id)); applies the back-pointer decode
    (component = raw - int32(raw+8 & mask)) when the descriptor mask is not zero."""
    d = decode_desc(v, h)
    if not d:
        return None
    desc, idx, raw, base, stride, did = d
    dt = v.u64(v.u64(v.base + RVA_HANDLE_POOL))
    db = v.rd(dt + desc * 0x40, 0x40) if dt else None
    if not db:
        return None
    mask = struct.unpack_from("<I", db, 0x34)[0]
    info = (desc, stride, mask, did)
    if mask == 0:
        return raw, info
    bp = v.u64(raw + 8)
    if bp is None:
        return None
    off = struct.unpack("<i", struct.pack("<I", bp & mask & 0xFFFFFFFF))[0]
    return (raw - off) & 0xFFFFFFFFFFFFFFFF, info


def cmd_direct(v, args):
    """Verify the direct chain (section 4b of docs/MARATHON-OFFSETS.md) and the colleague's
    player-object leads (name +0x253A, health/shield handle +0x7688 -> +0x1058/+0xF78,
    shield level handle +0x77C0 -> +0xDC8)."""
    ptr = v.u64(v.base + RVA_PLAYER_ARRAY + 8)
    stride = v.u32(v.base + RVA_PLAYER_ARRAY + 0x10)
    print("PlayerArray %#x stride %#x" % (ptr or 0, stride or 0))
    if not ptr or not stride:
        print("RESULT: CHECK (no player array)")
        return
    found = 0
    for s in range(PLAYER_SLOTS):
        r = v.rd(ptr + s * stride, 0x130)
        if not r:
            continue
        ph = struct.unpack_from("<I", r, OFF_SLOT_POSE_HANDLE)[0]
        if ph in (0, 0xFFFFFFFF):
            continue
        pose = resolve_handle(v, ph)
        if not pose:
            continue
        so, pinfo = pose
        o = v.rd(so, 0xD0)
        if not o:
            continue
        selfh = struct.unpack_from("<I", o, 0x0C)[0]
        skh = struct.unpack_from("<I", o, 0x4C)[0]
        q = struct.unpack_from("<4f", o, 0xC0)
        print("slot %2d pose_handle=%#010x SObject=%#x desc=%d stride=%#x mask=%#x id=%#x self_ok=%s skeleton=%#x quat=(%.3f %.3f %.3f %.3f)" %
              (s, ph, so, pinfo[0], pinfo[1], pinfo[2], pinfo[3], selfh == ph, skh, *q))
        if selfh != ph or skh in (0, 0xFFFFFFFF):
            continue
        sk = resolve_handle(v, skh)
        if not sk:
            continue
        comp, sinfo = sk
        c2 = v.rd(comp + 0x220, 0x40)
        if not c2:
            continue
        ca = struct.unpack_from("<I", c2, 0)[0]
        cb = struct.unpack_from("<I", c2, 0x30)[0]
        n = ca if 1 <= ca <= 512 else (cb if 1 <= cb <= 512 else 0)
        bones = v.rd(comp + 0x260, n * 0x20) if n else None
        zmax = 0.0
        if bones and len(bones) == n * 0x20:
            zmax = max(struct.unpack_from("<3f", bones, i * 0x20 + 16)[2] for i in range(n))
            xyz = [struct.unpack_from("<3f", bones, i * 0x20 + 16) for i in range(n)]
            skd = decode_desc(v, skh)
            raw = skd[2] if skd else 0
            print("   skeleton desc=%d stride=%#x mask=%#x id=%#x raw=%#x component=%#x countA=%d countB=%d bone0=(%.3f %.3f %.3f) bone1=(%.3f %.3f %.3f) zmax=%.3f" %
                  (sinfo[0], sinfo[1], sinfo[2], sinfo[3], raw, comp, ca, cb, *xyz[0], *xyz[1 if n > 1 else 0], zmax))
        # colleague leads: health / shield / shield level / encrypted name in the player object
        hh = v.u32(so + 0x7688)
        sh = v.u32(so + 0x77C0)
        nm = v.rd(so + 0x253A, 48)
        line = "   leads: hp_handle=%#x shieldlevel_handle=%#x" % (hh or 0, sh or 0)
        if hh not in (None, 0, 0xFFFFFFFF):
            hc = resolve_handle(v, hh)
            if hc:
                hcomp, hinfo = hc
                hb = v.rd(hcomp + 0x1058, 4)
                sb = v.rd(hcomp + 0xF78, 4)
                line += " hpcomp=%#x desc=%d id=%#x health=%s shield=%s" % (
                    hcomp, hinfo[0], hinfo[3],
                    ("%.2f/%d" % (struct.unpack("<f", hb)[0], struct.unpack("<i", hb)[0])) if hb else "?",
                    ("%.2f/%d" % (struct.unpack("<f", sb)[0], struct.unpack("<i", sb)[0])) if sb else "?")
        if sh not in (None, 0, 0xFFFFFFFF):
            sc = resolve_handle(v, sh)
            if sc:
                scomp, sinf = sc
                lb = v.rd(scomp + 0xDC8, 4)
                line += " slcomp=%#x desc=%d id=%#x level=%s" % (
                    scomp, sinf[0], sinf[3],
                    ("%.2f/%d" % (struct.unpack("<f", lb)[0], struct.unpack("<i", lb)[0])) if lb else "?")
        if nm:
            line += " name_raw=%s ascii=%r" % (nm[:32].hex(" "), bytes(nm).split(b"\0")[0][:32])
        print(line)
        found += 1
    print("direct chains resolved:", found)
    print("RESULT:", "PASS" if found else "CHECK")


def cmd_scan_window(v, args):
    lo, hi = ACTOR_WINDOW_DEFAULT[0], ACTOR_WINDOW_DEFAULT[0] + ACTOR_WINDOW_DEFAULT[1]
    if len(args) >= 2:
        lo, hi = int(args[0], 16), int(args[1], 16)
    chunk = 0x100000
    hits = []
    t0 = time.time()
    for base in range(lo, hi, chunk):
        b = v.rd(base, chunk, retries=1)
        if not b or len(b) != chunk:
            continue
        step = 4
        for p in range(0x40, len(b) - 16, step):
            f = struct.unpack_from("<4f", b, p)
            if f[3] != 1.0 or not (abs(f[0]) < 2000 and abs(f[1]) < 2000 and abs(f[2]) < 2000):
                continue
            s = b[p - 0x40:p - 0x40 + 0x50]
            cnt = struct.unpack_from("<q", s, 0x18)[0]
            if cnt < 10 or cnt > 300:
                continue
            bp = struct.unpack_from("<Q", s, 0x28)[0]
            q = struct.unpack_from("<4f", s, 0x30)
            n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]
            if not (0.95 < n < 1.05) or not (0x10000000000 < bp < 0x800000000000):
                continue
            if abs(f[0]) + abs(f[1]) + abs(f[2]) < 1.0:
                continue
            hits.append((base + p - 0x40, int(cnt)))
    print("pose-descriptor hits: %d in %.1fs over [%#x, %#x)" % (len(hits), time.time() - t0, lo, hi))
    if hits:
        mn = min(h[0] for h in hits)
        mx = max(h[0] for h in hits)
        start = mn & ~0xFFFFF
        size = ((mx - start) + 0x100000 + 0xFFFFF) & ~0xFFFFF
        print("  first=%#x last=%#x" % (mn, mx))
        print("  suggested skeleton_feed.hpp constants:")
        print("    inline constexpr std::uint64_t actor_range_start = %#xULL;" % start)
        print("    inline constexpr std::uint32_t actor_range_size = %#xu;" % size)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", nargs="?", default="check", choices=["check", "edges", "sig", "scan-window", "direct"])
    ap.add_argument("args", nargs="*")
    ap.add_argument("--sdk", default=os.environ.get("MARATHON_MEMPROFS", DEFAULT_SDK))
    ap.add_argument("--pid", type=int, default=0)
    a = ap.parse_args()
    v = V(a.sdk, a.pid)
    if a.cmd == "check":
        cmd_check(v, a.args)
    elif a.cmd == "edges":
        cmd_edges(v, a.args)
    elif a.cmd == "sig":
        cmd_sig(v, a.args)
    elif a.cmd == "scan-window":
        cmd_scan_window(v, a.args)
    elif a.cmd == "direct":
        cmd_direct(v, a.args)


if __name__ == "__main__":
    main()
