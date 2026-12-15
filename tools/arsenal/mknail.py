#!/usr/bin/env python3
"""mknail.py -- the Nailgun's nail: a small steel needle, in the manner of the first Quake's.

    mknail.py <colormap.pcx or a .pak holding pics/colormap.pcx> <outdir>

Writes models/objects/arsnail/tris.md2 and skin.pcx under <outdir>.  The nail points along +X; its
point lies SUNK units ahead of the origin, so one stuck in a wall looks driven in while its entity
stays outside the surface (an entity inside a wall is sent to nobody).  It is small on purpose: it
leaves from just under the shooter's eye, and the Riveter's spike, used at first, filled the view.
"""
import os, struct, sys

DIR = "models/objects/arsnail"
LEN = 9.0       # head to point, units
HALF = 0.45     # the shaft's half-width
HEAD = 1.0      # the head's half-width
SUNK = 2.0
SKIN_W, SKIN_H = 32, 4

def build():
    verts, tris = [], []
    def ring(x, h):
        i = len(verts)
        for sy, sz in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
            verts.append((x, sy * h, sz * h))
        return i
    def band(a, b):
        for i in range(4):
            j = (i + 1) % 4
            tris.append((a + i, a + j, b + i)); tris.append((a + j, b + j, b + i))
    def cap(a):
        tris.extend([(a, a + 1, a + 2), (a, a + 2, a + 3)])
    hb = ring(-LEN, HEAD); hf = ring(-LEN + 0.6, HEAD); nk = ring(-LEN + 0.6, HALF); sh = ring(-2.2, HALF)
    tip = len(verts); verts.append((0.0, 0.0, 0.0))
    cap(hb); band(hb, hf); cap(hf); band(nk, sh)
    for i in range(4):
        tris.append((sh + i, sh + (i + 1) % 4, tip))
    st = [(int(round((1 + v[0] / LEN) * (SKIN_W - 1))), SKIN_H // 2) for v in verts]
    verts = [(x + SUNK, y, z) for x, y, z in verts]
    return verts, st, tris + [(a, c, b) for a, b, c in tris]

def md2(names):
    verts, st, tris = build()
    lo = [min(v[i] for v in verts) for i in range(3)]; hi = [max(v[i] for v in verts) for i in range(3)]
    sc = [max((hi[i] - lo[i]) / 255.0, 1e-4) for i in range(3)]
    fr = struct.pack("<6f16s", *sc, *lo, b"nail")
    for v in verts:
        fr += struct.pack("4B", *[min(255, max(0, int(round((v[i] - lo[i]) / sc[i])))) for i in range(3)], 5)
    cmds = b""
    for t in tris:
        cmds += struct.pack("<i", 3)
        for vi in t:
            cmds += struct.pack("<ffi", (st[vi][0] + 0.5) / SKIN_W, (st[vi][1] + 0.5) / SKIN_H, vi)
    cmds += struct.pack("<i", 0)
    skins = b"".join(n.encode().ljust(64, b"\0") for n in names)
    stb = b"".join(struct.pack("<hh", *x) for x in st)
    trb = b"".join(struct.pack("<6h", a, b, c, a, b, c) for a, b, c in tris)
    o = 68; ofs = []
    for blob in (skins, stb, trb, fr, cmds):
        ofs.append(o); o += len(blob)
    head = struct.pack("<4s16i", b"IDP2", 8, SKIN_W, SKIN_H, 40 + 4 * len(verts), len(names), len(verts), len(st), len(tris),
                       len(cmds) // 4, 1, ofs[0], ofs[1], ofs[2], ofs[3], ofs[4], o)
    return head + skins + stb + trb + fr + cmds

def palette(path):
    data = open(path, "rb").read()
    if data[:4] == b"PACK":
        off, n = struct.unpack("<ii", data[4:12])
        for i in range(n // 64):
            name, fo, fl = struct.unpack("<56sii", data[off + 64 * i: off + 64 * i + 64])
            if name.rstrip(b"\0") == b"pics/colormap.pcx":
                data = data[fo:fo + fl]; break
        else:
            sys.exit("no pics/colormap.pcx in the pak")
    return data[-768:]

def nearest(pal, rgb):
    return min(range(255), key=lambda i: sum((pal[3 * i + c] - rgb[c]) ** 2 for c in range(3)))

def pcx(pal):
    """steel: a dark head, a bright shaft, a brighter point"""
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, SKIN_W - 1, SKIN_H - 1, 72, 72, b"", 0, 1, SKIN_W, 1, b"")
    row = b""
    for x in range(SKIN_W):
        t = x / (SKIN_W - 1.0)
        g = 95 + 110 * t
        row += bytes([0xC1, nearest(pal, (g, g, g + 12))])
    return head + row * SKIN_H + b"\x0c" + pal

def main():
    pal = palette(sys.argv[1]); out = os.path.join(sys.argv[2], DIR); os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "tris.md2"), "wb").write(md2([DIR + "/skin.pcx"]))
    open(os.path.join(out, "skin.pcx"), "wb").write(pcx(pal))

main()
