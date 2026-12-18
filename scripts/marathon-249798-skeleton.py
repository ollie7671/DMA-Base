"""Marathon 249798 skeleton-instance reader + projection (read-only).

Skeleton-instance layout (verified in snap9, 2026-12-17):
  struct @ ST = pos_addr - 0x40
    +0x18  count N (e.g. 81)
    +0x28  ptr -> N x 32-byte records [unit quat (4f)][pos x,y,z,1.0]  (local/model)
    +0x30  world quat (x,y,z,w)
    +0x40  world pos (x,y,z,1.0)   == camera XY, z-1.5 for the local player
  world bone = world_pos + qrot(world_quat, local_pos)

CLI:
  python scripts/marathon-249798-skeleton.py snap9   # offline (default)
  python scripts/marathon-249798-skeleton.py live    # read-only FPGA DMA
"""
import struct
import sys

import numpy as np

sys.path.insert(0, r'C:\Users\ollie\AppData\Local\Temp\opencode')
BASE = 0x7FF72D360000
PAGE = 4096
CAM_OBJ_SNAP9 = 0x1BAD6945180


def scan_instances(read_page, region_iter):
    """Yield (pos_addr, x, y, z, count) for skeleton-instance candidates."""
    for st, sz in region_iter:
        for pg in range(st, st + sz, PAGE):
            buf = read_page(pg)
            if not buf:
                continue
            f = np.frombuffer(buf, dtype='<f4')
            n = len(f)
            if n < 16:
                continue
            w = n - 4
            m = ((f[3:3 + w] == 1.0) & (np.abs(f[0:w]) < 2000) &
                 (np.abs(f[1:1 + w]) < 2000) & (np.abs(f[2:2 + w]) < 2000))
            for j in np.flatnonzero(m):
                if j < 10:
                    continue
                q = f[j - 4:j]
                qn = float(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3])
                if not (0.95 < qn < 1.05):
                    continue
                cnt = struct.unpack_from('<q', buf, (int(j) - 10) * 4)[0]
                if not (10 <= cnt < 300):
                    continue
                ptr = struct.unpack_from('<Q', buf, (int(j) - 6) * 4)[0]
                if not (0x10000000000 < ptr < 0x800000000000):
                    continue
                yield (pg + int(j) * 4, float(f[j]), float(f[j + 1]), float(f[j + 2]), int(cnt))


def read_inst(read, pos_addr):
    st = pos_addr - 0x40
    b = read(st, 0x50)
    cnt = struct.unpack_from('<q', b, 0x18)[0]
    ptr = struct.unpack_from('<Q', b, 0x28)[0]
    wq = struct.unpack_from('<4f', b, 0x30)
    wp = struct.unpack_from('<3f', b, 0x40)
    arr = read(ptr, 32 * cnt)
    f = np.frombuffer(arr, dtype='<f4').reshape(cnt, 8).astype(float)
    return cnt, ptr, wq, wp, f


def qrot(q, v):
    x, y, z, w = q
    qv = np.array([x, y, z], dtype=float)
    t = 2.0 * np.cross(qv, v)
    return v + w * t + np.cross(qv, t)


def world_bones(inst):
    cnt, ptr, wq, wp, f = inst
    loc = f[:, 4:7]
    return np.array([np.array(wp, dtype=float) + qrot(wq, p) for p in loc])


def project(P, view, proj):
    c = np.array([P[0], P[1], P[2], 1.0]) @ view @ proj
    if abs(c[3]) < 1e-9:
        return None
    return c[0] / c[3], c[1] / c[3], c[3]


def ascii_plot(world, view, proj, W=70, H=26):
    g = [[' '] * W for _ in range(H)]
    for P in world:
        r = project(P, view, proj)
        if not r:
            continue
        nx, ny, w = r
        if w <= 0:
            continue
        sx = int((nx * 0.5 + 0.5) * (W - 1))
        sy = int((0.5 - ny * 0.5) * (H - 1))
        if 0 <= sx < W and 0 <= sy < H:
            g[sy][sx] = '*' if g[sy][sx] == ' ' else '#'
    return g


def run_offline(which='snap9'):
    from snapread import Snap
    s = Snap(which)

    def read_page(pg):
        return s.read(pg, PAGE)

    def read(a, n):
        return s.read(a, n)

    regs = [(st, sz) for st, sz, off in s.idx]
    cands = list(scan_instances(read_page, regs))
    print("%s: skeleton instances=%d" % (which, len(cands)))
    # camera from the known snap9 camera object
    cf = struct.unpack('<32f', read(CAM_OBJ_SNAP9 + 0x10, 0x80))
    view = np.array(cf[:16]).reshape(4, 4)
    proj = np.array(cf[16:]).reshape(4, 4)
    cam = struct.unpack('<3f', read(CAM_OBJ_SNAP9 + 0xBE0, 12))
    gx, gy, gz = cam[0], cam[1], cam[2] - 1.5
    print("camera pos", tuple(round(x, 2) for x in cam), "ground point", (round(gx, 2), round(gy, 2), round(gz, 2)))
    loc = [c for c in cands if abs(c[1] - gx) < 0.3 and abs(c[2] - gy) < 0.3 and abs(c[3] - gz) < 0.3]
    print("instances at ground point:", [(hex(c[0]), c[4]) for c in loc])
    if not loc:
        return
    inst = read_inst(read, loc[0][0])
    wb = world_bones(inst)
    print("bones=%d ptr=%x wq=%s wp=%s" % (inst[0], inst[1], tuple(round(x, 3) for x in inst[2]), tuple(round(x, 2) for x in inst[3])))
    print("world bbox:", np.round(wb.min(0), 2), np.round(wb.max(0), 2))
    for row in ascii_plot(wb, view, proj):
        print("   |" + ''.join(row))


def run_live():
    from live_scan import connect
    from cam_util import get_cam, rd
    vmm, p = connect()
    c = get_cam(p, tries=120)
    if not c:
        print("camera None (not in loaded world)")
        return
    b, vf, pf, pos = c
    view = np.array(vf).reshape(4, 4)
    proj = np.array(pf).reshape(4, 4)
    gx, gy, gz = pos[0], pos[1], pos[2] - 1.5
    print("camera", b, pos, "ground", (round(gx, 2), round(gy, 2), round(gz, 2)))
    pte = [e for e in p.maps.pte() if e.get('pages', 0) > 0 and not e.get('wow64', False) and 'w' in e.get('flags', '')]
    regs = [(e['va'], e['size']) for e in sorted(pte, key=lambda e: e['va'])]

    def read_page(pg):
        r = p.memory.read(pg, PAGE)
        return r if r and len(r) == PAGE else None

    def read(a, n):
        p0 = a & ~0xFFF
        out = b''
        for pg in range(p0, a + n, PAGE):
            buf = read_page(pg)
            out += buf if buf else b'\0' * PAGE
        st = a - p0
        return out[st:st + n]

    # Instances are transient: parse + read the bone array the instant a
    # near-ground candidate is seen, not after the whole scan.
    n_cand = 0
    done = False
    for cnd in scan_instances(read_page, regs):
        n_cand += 1
        if abs(cnd[1] - gx) < 0.5 and abs(cnd[2] - gy) < 0.5 and abs(cnd[3] - gz) < 0.5:
            try:
                inst = read_inst(read, cnd[0])
                wb = world_bones(inst)
                if len(wb) == 0:
                    continue
            except Exception as e:
                print("  near-ground candidate", hex(cnd[0]), "read failed:", e)
                continue
            print("near-ground instance", hex(cnd[0]), "count", inst[0])
            print("bones=%d wq=%s wp=%s bbox=%s..%s" % (inst[0], tuple(round(x, 3) for x in inst[2]), tuple(round(x, 2) for x in inst[3]), np.round(wb.min(0), 2), np.round(wb.max(0), 2)))
            for row in ascii_plot(wb, view, proj):
                print("   |" + ''.join(row))
            done = True
            break
    print("live instances seen:", n_cand, "matched:", done)
    if not done:
        print("no near-ground instance could be read live (transient)")


if __name__ == '__main__':
    mode = sys.argv[1] if len(sys.argv) > 1 else 'snap9'
    if mode == 'live':
        run_live()
    else:
        run_offline(mode)
