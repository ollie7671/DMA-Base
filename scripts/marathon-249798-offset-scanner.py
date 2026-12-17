# Run the user-supplied March 2026 offset_scanner patterns against the flat
# 249798 image dump (RVA == file offset, .text 0x1000..0x32D9EEBC).
# Usage: python scripts/marathon-249798-offset-scanner.py [path-to-marathon-249798.img]
# Matches (2026-12-17): MainManager 0x36AE5358 (= verified camera root),
# GameSyncMgr 0x3A1F32A8, ViewProjMatrix 0x39901AC0/0x39901A80 (candidates),
# PlayerArray 0x34F047C0 (DatumArray, 13 records, stride 0x370),
# WorldContext 0x3526C690 (weak, 1 pattern). See docs/MARATHON-249798-NOTES.md.
import struct, mmap

import sys, os
IMG = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'scout-out', 'marathon-249798.img')
f = open(IMG, 'rb'); mm = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
TEXT_START, TEXT_END = 0x1000, 0x32D9EEBC   # flat image: file offset == RVA

TARGETS = [
    {"name": "PlayerArray", "old_rva": 0x343EF840, "patterns": [
        ("48 8D 64 24 08 48 8B 05 ?? ?? ?? ?? 48 8D 3D", 8, 7, 5),
        ("C5 F8 11 01 48 8B 05 ?? ?? ?? ?? 4C 8D 35", 7, 7, 4),
        ("48 89 74 24 18 57 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 8D 2D", 13, 7, 10)]},
    {"name": "WorldContext", "old_rva": 0x346D8000, "patterns": [
        ("48 8D 64 24 08 C5 FA 10 0D ?? ?? ?? ?? C5 FA 10 05", 9, 8, 5),
        ("C5 F8 29 74 24 40 C5 FA 10 35 ?? ?? ?? ?? 48 8D 0D", 10, 8, 6)]},
    {"name": "MainManager", "old_rva": 0x35E8EA98, "patterns": [
        ("48 8B C3 90 48 87 05 ?? ?? ?? ?? E9", 7, 7, 4),
        ("48 8D 64 24 08 48 8B 1D ?? ?? ?? ?? F0 83 0C 24 00 90 48 85", 8, 7, 5),
        ("48 8D 64 24 08 48 8B 05 ?? ?? ?? ?? F0 83 0C 24 00 33 C9 90", 8, 7, 5)]},
    {"name": "ViewProjMatrix", "old_rva": 0x379A33A0, "patterns": [
        ("48 8D 64 24 08 C5 FC 10 05 ?? ?? ?? ?? C5 FC 10 0D", 9, 8, 5),
        ("C5 FC 11 05 ?? ?? ?? ?? C5 FC 11 0D", 4, 8, 0)]},
    {"name": "GameSyncMgr", "old_rva": 0x3846AF58, "patterns": [
        ("41 0F 10 4F 10 48 8B 0D ?? ?? ?? ?? 0F 11 45 C7 4C 89 4C 24", 8, 7, 5),
        ("48 8B D9 48 8B 0D ?? ?? ?? ?? 41 0F 10 48 20 4C 8D 48", 6, 7, 3),
        ("48 8D 64 24 08 48 8B 0D ?? ?? ?? ?? 4C 8D 44 24 40 40 88 6C", 8, 7, 5)]},
]

def parse(p):
    return [(0, True) if x == '??' else (int(x, 16), False) for x in p.strip().split()]

def scan(parsed):
    matches = []
    n = len(parsed)
    anchor = next(i for i, (v, w) in enumerate(parsed) if not w)
    ab = bytes([parsed[anchor][0]])
    pos = TEXT_START
    while pos < TEXT_END - n:
        idx = mm.find(ab, pos, TEXT_END)
        if idx < 0: break
        s = idx - anchor
        if s >= TEXT_START and s + n <= TEXT_END:
            if all(w or mm[s + j] == v for j, (v, w) in enumerate(parsed)):
                matches.append(s)
        pos = idx + 1
    return matches

for t in TARGETS:
    per = {}
    for pi, (pat, disp, ilen, istart) in enumerate(t["patterns"]):
        ms = scan(parse(pat))
        for m in ms:
            instr_rva = m + istart
            d = struct.unpack_from('<i', mm, m + disp)[0]
            rva = (instr_rva + ilen + d) & 0xffffffffffffffff
            per.setdefault(rva, [set(), 0])
            per[rva][0].add(pi); per[rva][1] += 1
    print("=== %s (old 0x%X)" % (t["name"], t["old_rva"]))
    for rva, (ps, cnt) in sorted(per.items(), key=lambda kv: (-len(kv[1][0]), -kv[1][1]))[:8]:
        print("   candidate rva 0x%X  patterns=%s hits=%d" % (rva, sorted(ps), cnt))
    if not per: print("   no pattern matches")
mm.close()


