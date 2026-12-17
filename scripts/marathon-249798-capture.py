"""Page-granular whole-process snapshot for Marathon 249798 (pte()-based).

Earlier snapshots (snap1..8) enumerated regions from p.maps.vad(), which omits
the large heap ranges (0x1BBE... state region with PlayerArray/ammo anchor,
0x1BAC... handle pool, 0x1BAD... descriptor storages, module .data).  This
script enumerates p.maps.pte() instead (writable, pages>0) so every readable
heap page is included (~18 GB, takes a few minutes).

Usage:  python scripts/marathon-249798-capture.py [out.bin]

Output format matches the snapread.Snap helper: repeated
`<QQ start,size>` headers each followed by `size` bytes of page data.
"""
import struct
import sys
import time

sys.path.insert(0, r"C:\Users\ollie\AppData\Local\Temp\opencode")
from live_scan import connect  # noqa: E402

PAGE = 4096
BATCH = 8192
OUT = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\ollie\AppData\Local\Temp\opencode\snap9.bin"
BASE = 0x7FF72D360000


def rd(p, a, s):
    r = p.memory.read(a, s)
    return r if r and len(r) == s else None


def cam(p):
    """Return (camera object, pos) when the view/proj look valid, else None."""
    for _ in range(6):
        r = rd(p, BASE + 0x36AE5358, 8)
        if r:
            v = struct.unpack('<Q', r)[0]
            if v > 0x10000:
                ab = rd(p, v + 0x10, 8)
                a = struct.unpack('<Q', ab)[0] if ab else 0
                bb = rd(p, a + 8, 8) if a > 0x10000 else None
                b = struct.unpack('<Q', bb)[0] if bb else 0
                if b > 0x10000:
                    buf = rd(p, b + 0x10, 0x80)
                    if buf:
                        f = struct.unpack('<32f', buf)
                        if 0.4 < f[16] < 1.0 and 1.0 < f[21] < 1.8 and abs(f[26] + 1) < 0.05:
                            pos = rd(p, b + 0xBE0, 12)
                            if pos:
                                return b, tuple(round(x, 2) for x in struct.unpack('<3f', pos))
    return None


def main():
    vmm, p = connect()
    pte = p.maps.pte()
    sel = [e for e in pte if e.get('pages', 0) > 0 and not e.get('wow64', False)
           and 'w' in e.get('flags', '')]
    sel.sort(key=lambda e: e['va'])
    tot = sum(e['size'] for e in sel)
    print("pte writable regions: %d, total %.1f GB" % (len(sel), tot / 1073741824.0), flush=True)
    c0 = cam(p)
    print("camera before: %r" % (c0,), flush=True)

    t0 = time.time()
    okp = failp = nz = 0
    with open(OUT, 'wb') as f:
        for ri, e in enumerate(sel):
            start, size = e['va'], e['size']
            f.write(struct.pack('<QQ', start, size))
            pages = list(range(start, start + size, PAGE))
            for i in range(0, len(pages), BATCH):
                ch = pages[i:i + BATCH]
                res = p.memory.read([[a, PAGE] for a in ch])
                if res is None:
                    res = [None] * len(ch)
                res = list(res) + [None] * (len(ch) - len(res))
                for buf in res:
                    if buf and len(buf) == PAGE:
                        f.write(buf)
                        okp += 1
                        nz += sum(1 for c in buf if c)
                    else:
                        f.write(b'\x00' * PAGE)
                        failp += 1
            if ri % 200 == 0:
                print("  region %d/%d ok=%d fail=%d nzMB=%.0f t=%.0fs" % (
                    ri, len(sel), okp, failp, nz // 1048576, time.time() - t0), flush=True)
    c1 = cam(p)
    print("DONE %.0fs okpages=%d failpages=%d nonzeroMB=%d camera after: %r" % (
        time.time() - t0, okp, failp, nz // 1048576, c1), flush=True)


if __name__ == '__main__':
    main()
