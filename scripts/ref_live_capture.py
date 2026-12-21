#!/usr/bin/env python3
"""Capture everything ref exposes while it is attached to Marathon.

Two independent sources, both read-only:

1. ref's own debug HTTP server (http://127.0.0.1:27183, logged by ref as
   "Debug HTTP server listening"): /info /camera /entities /ai /loot /birds
   /unknown_containers /doors /skeletons /player_list /quests /quest_targets
   /modules /regions.  These are ref's resolved live pointers and decoded
   entity structures (players with names/health/shield, AI pool, loot, hulls,
   skeletons, doors, quests).
2. ref payload's global state struct, read with ReadProcessMemory on the ref
   process itself (no DMA, no ref HTTP): payload module `~*.tmp` base +
   STATE_RVA (0xcc2df8 for the Dec 19 2026 20:50 build).  Contains the
   resolved game anchors (module base, PlayerArray header, master table,
   poolB) and ref's cached vectors (32 x 0x370 PlayerArray copy, 0x180 AI
   records, 0x180 world objects, ...).

Usage:
  python ref_live_capture.py [--out DIR] [--http http://127.0.0.1:27183]
                            [--state-rva 0xcc2df8] [--no-state]
"""
import argparse
import datetime
import json
import os
import struct
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import local_probe as lp  # noqa: E402

STATE_RVA = 0xCC2DF8          # payload build 2026-12-19 20:50:44
STATE_SIZE = 0x12EF0          # live-modified block 0xcc2df8..0xcd5ce8
HTTP_ENDPOINTS = [
    "/info", "/camera", "/entities", "/ai", "/loot", "/birds",
    "/unknown_containers", "/doors", "/skeletons", "/player_list",
    "/quests", "/quest_targets", "/modules",
]
REGIONS_QUERY = "/regions?vamin=0x0&vamax=0x100000000000"

# Anchor qword offsets inside the state struct (RVA - STATE_RVA)
ANCHORS = {
    0x0CC2F28 - STATE_RVA: ("game_module_base", "u64 absolute"),
    0x0CC2F50 - STATE_RVA: ("game_addr_0x351e80c4", "u64 absolute = base+0x351e80c4"),
    0x0CC2F60 - STATE_RVA: ("player_array_header", "u64 absolute = base+0x34f047c0"),
    0x0CC2F68 - STATE_RVA: ("master_table_header_0x34600f28", "u64 absolute"),
    0x0CC2F70 - STATE_RVA: ("master_table_0x34600f30", "u64 absolute"),
    0x0CC2F78 - STATE_RVA: ("master_table_0x34600f38", "u64 absolute"),
    0x0CC2F80 - STATE_RVA: ("handle_pool_global_0x3659b6b0", "u64 absolute"),
}
# Known vectors inside the state struct: (state offset, candidate stride, label)
VECTORS = [
    (0x0CC30F0 - STATE_RVA, 0x370, "player_array_copy_32"),
    (0x0CC3390 - STATE_RVA, 0x180, "ai_records_0x180"),
    (0x0CC3470 - STATE_RVA, 0x180, "world_objects_turret_claymore_0x180"),
    (0x0CC4240 - STATE_RVA, 0x150, "sobjects_0x150"),
    (0x0CC5778 - STATE_RVA, 0x180, "ai_records_0x180_b"),
    (0x0CC5818 - STATE_RVA, 0x180, "ai_records_0x180_c"),
    (0x0CC5900 - STATE_RVA, 0x180, "ai_records_0x180_d"),
]


def http_get(base, path, timeout=90):
    with urllib.request.urlopen(base + path, timeout=timeout) as r:
        return r.read()


def grab_http(base, outdir):
    meta = {"endpoints": {}, "ok": True}
    for ep in HTTP_ENDPOINTS + [REGIONS_QUERY]:
        name = ep.strip("/").split("?")[0].replace("/", "_")
        try:
            body = http_get(base, ep)
            p = os.path.join(outdir, name + ".json")
            with open(p, "wb") as f:
                f.write(body)
            meta["endpoints"][ep] = len(body)
            try:
                j = json.loads(body)
                if isinstance(j, dict):
                    meta.setdefault("summary", {})[name] = {
                        k: (len(v) if isinstance(v, (list, dict)) else v)
                        for k, v in j.items() if k in ("count", "connected", "pid", "module_base",
                                                       "player_count", "ai_pool_count",
                                                       "ai_slot_count", "hull_slot_count",
                                                       "names_cache_size", "camera_rva", "vp_rva",
                                                       "fields", "valid", "live", "leaves", "map")
                    }
            except Exception:
                pass
        except Exception as e:  # noqa: BLE001
            meta["endpoints"][ep] = None
            meta.setdefault("errors", {})[ep] = repr(e)
    return meta


def grab_state(outdir, state_rva, state_size):
    proc = lp.Process("ref Universal.exe")
    base = None
    modname = None
    for name, b, size in proc.modules():
        if name.startswith("~") and size > 0x1000000:
            base, modname = b, name
            break
    if base is None:
        proc.close()
        return {"ok": False, "error": "ref payload module (~*.tmp) not loaded"}
    st_va = base + state_rva
    blob = proc.read(st_va, state_size)
    proc.close()
    if not blob:
        return {"ok": False, "error": "state unreadable at %#x" % st_va}
    with open(os.path.join(outdir, "ref_state.bin"), "wb") as f:
        f.write(blob)
    anchors = {}
    for off, (name, kind) in ANCHORS.items():
        if off + 8 <= len(blob):
            v = struct.unpack_from("<Q", blob, off)[0]
            anchors[name] = {"state_off": hex(off), "state_rva": hex(state_rva + off),
                             "value": hex(v), "kind": kind}
    gbase = int(anchors.get("game_module_base", {}).get("value", "0"), 16) or 0
    if gbase:
        for name, a in anchors.items():
            try:
                v = int(a["value"], 16)
                if 0x7ff000000000 <= v <= 0x800000000000:
                    a["game_rva"] = hex(v - gbase) if gbase <= v < gbase + 0x100000000 else None
            except Exception:
                pass
    vectors = {}
    for off, stride, label in VECTORS:
        if off + 24 <= len(blob):
            b, e, c = struct.unpack_from("<QQQ", blob, off)
            n = (e - b) // stride if e > b else 0
            vectors[label] = {"state_off": hex(off), "state_rva": hex(state_rva + off),
                              "begin": hex(b), "end": hex(e), "cap": hex(c),
                              "stride": hex(stride), "count": n,
                              "total_bytes": hex(e - b) if e > b else 0}
    return {"ok": True, "payload_base": hex(base), "payload_module": modname,
            "state_va": hex(st_va), "state_rva": hex(state_rva), "state_size": hex(state_size),
            "anchors": anchors, "vectors": vectors}


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="")
    ap.add_argument("--http", default="http://127.0.0.1:27183")
    ap.add_argument("--state-rva", default=hex(STATE_RVA))
    ap.add_argument("--state-size", default=hex(STATE_SIZE))
    ap.add_argument("--no-state", action="store_true")
    a = ap.parse_args(argv)
    outdir = a.out or os.path.join(os.path.dirname(HERE), "..", "ref-live-capture",
                                   datetime.datetime.now().strftime("%Y-%m-%d-%H%M%S"))
    outdir = os.path.abspath(outdir)
    os.makedirs(outdir, exist_ok=True)
    meta = {"captured_at": datetime.datetime.now().isoformat(timespec="seconds"), "http": a.http}
    meta["http_capture"] = grab_http(a.http, outdir)
    if not a.no_state:
        try:
            meta["state_capture"] = grab_state(outdir, int(a.state_rva, 16), int(a.state_size, 16))
        except Exception as e:  # noqa: BLE001
            meta["state_capture"] = {"ok": False, "error": repr(e)}
    with open(os.path.join(outdir, "capture_meta.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=1)
    print("wrote", outdir)
    print(json.dumps(meta.get("http_capture", {}).get("summary", {}), indent=1)[:2000])
    print("state:", json.dumps(meta.get("state_capture", {}))[:1200])
    return 0


if __name__ == "__main__":
    sys.exit(main())
