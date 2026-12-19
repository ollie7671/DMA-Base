#!/usr/bin/env python3
"""Locate live skeleton objects (SKEL) by reading the ref process directly.

No ref HTTP API and no DMA access: uses ReadProcessMemory on the ref process
(which caches the DMA-read skeleton records in its own heap).

Chain (ref payload build of Dec 15 2026, image base 0x180000000):
  payload_base + 0xbcf980          state struct (DAT_180bcf980)
    +0xd0  vector {begin,end,cap}  of 0x7a0-byte entity-info records
    +0xe8  vector {begin,end,cap}  of 0x180-byte animated-skeleton records
  record (0x180 stride):
    +0x00 f32 x,y,z      world position
    +0x10 u32            handle (matches /skeletons "handle")
    +0x110 u64           SKEL pointer   (gate: byte +0x161 != 0, +0x15a == 0)
  SKEL:
    +0x00 u32 type_id (rig key, e.g. 0x80AA0D7A)
    +0x04 u32 bone_count N
    +0x08 u32 vertex_count (hull vertices, matches /skeletons)
    +0x10 u64 ptr -> N x 0x30-byte 3x4 float bone matrices (row-major, R|t)
    +0x18 u64 end == ptr + N*0x30
    +0x20 u64 cap

Usage:
  python ref_skel_finder.py [--pid PID] [--json OUT] [--bones N]
"""
import argparse
import json
import struct
import sys

sys.path.insert(0, __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0])
import local_probe as lp  # noqa: E402

STATE_RVA = 0xBCF980
VEC_ENTITY = 0xD0      # 0x7a0-stride records
VEC_SKEL = 0xE8        # 0x180-stride records
REC_STRIDE = 0x180
REC_HANDLE = 0x10
REC_SKEL = 0x110
REC_FLAG_SET = 0x161
REC_FLAG_CLEAR = 0x15A


def find_payload_base(proc):
    for name, base, size in proc.modules():
        if name.startswith("~") and size > 0x1000000:
            return base, name
    return None, None


def read_skel(proc, rec):
    if rec[REC_FLAG_SET] == 0 or rec[REC_FLAG_CLEAR] != 0:
        return None
    sk_va = struct.unpack_from("<Q", rec, REC_SKEL)[0]
    if not sk_va:
        return None
    hdr = proc.read(sk_va, 0x28)
    if not hdr or len(hdr) < 0x28:
        return None
    tid, n, vc, pad, ptr, end, cap = struct.unpack("<IIIIQQQ", hdr)
    ok = n != 0 and end == ptr + n * 0x30
    return {
        "skel": sk_va, "type_id": tid, "bone_count": n, "vertex_count": vc,
        "ptr": ptr, "end": end, "cap": cap, "valid": ok,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int, default=0)
    ap.add_argument("--json", default="")
    ap.add_argument("--bones", type=int, default=3)
    a = ap.parse_args()
    proc = lp.Process(a.pid if a.pid else "ref Universal.exe")
    base, modname = find_payload_base(proc)
    if not base:
        print("ref payload module (~*.tmp) not found in pid", proc.pid)
        return 1
    state = base + STATE_RVA
    raw = proc.read(state + VEC_ENTITY, 0x30)
    ent_b, ent_e, ent_c = struct.unpack_from("<QQQ", raw, 0)
    sk_b, sk_e, sk_c = struct.unpack_from("<QQQ", raw, 0x18)
    out = {"pid": proc.pid, "payload_base": base, "state": state,
           "entity_vec": {"begin": ent_b, "end": ent_e, "count": (ent_e - ent_b) // 0x7A0 if ent_e > ent_b else 0},
           "skeletons": []}
    print("ref pid %d payload %#x (%s) state %#x" % (proc.pid, base, modname, state))
    print("0x7a0 entity records: %#x..%#x (%d)" % (ent_b, ent_e, out["entity_vec"]["count"]))
    print("0x180 skeleton records: %#x..%#x (%d)" % (sk_b, sk_e, (sk_e - sk_b) // REC_STRIDE if sk_e > sk_b else 0))
    if sk_e > sk_b:
        for i in range((sk_e - sk_b) // REC_STRIDE):
            va = sk_b + i * REC_STRIDE
            rec = proc.read(va, REC_STRIDE)
            if not rec:
                continue
            info = read_skel(proc, rec)
            handle = struct.unpack_from("<I", rec, REC_HANDLE)[0]
            pos = struct.unpack_from("<fff", rec, 0)
            if not info:
                continue
            entry = {"index": i, "record": va, "handle": handle, "pos": pos, **info}
            print("  rec[%d] @%#x handle=%#010x pos=(%.2f,%.2f,%.2f) SKEL=%#x type=%#x N=%d vc=%d ptr=%#x end=%#x valid=%s" % (
                i, va, handle, pos[0], pos[1], pos[2], info["skel"], info["type_id"],
                info["bone_count"], info["vertex_count"], info["ptr"], info["end"], info["valid"]))
            if info["valid"] and a.bones:
                bones = proc.read(info["ptr"], info["bone_count"] * 0x30)
                if bones:
                    for j in range(min(a.bones, info["bone_count"])):
                        f = struct.unpack_from("<12f", bones, j * 0x30)
                        print("      bone[%d] %s" % (j, " ".join("%8.4f" % v for v in f)))
            out["skeletons"].append(entry)
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(out, f, indent=1)
        print("wrote", a.json)
    proc.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
