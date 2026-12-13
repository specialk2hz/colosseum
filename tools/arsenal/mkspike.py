#!/usr/bin/env python3
"""Arsenal: generates the flare gun's flare, a red-hot railroad spike (MD2), with its skin.

    mkspike.py <colormap.pcx or a .pak holding pics/colormap.pcx> <outdir> [--png <file>]

Writes <outdir>/models/objects/arspike/tris.md2 and COOL skins, skin.pcx (red hot) then skin1.pcx .. (each
cooler, the last cold grey iron), each with its _glow.pcx (the glow map keeps the hot end bright in dark
rooms on clients that read one).  The game picks the skin by the planted spike's age (FLARE_COOL in
ars_flare.c must equal COOL here).  One frame.  Model space: x forward; the
point is SUNK ahead of the origin and the spike runs back along -x to its head, so an entity placed where the
flare hit and turned to face the way it flew looks driven in.
The length here and FLARE_LEN in src/arsenal/ars_flare.c belong together.
--png draws the spike from the side and from above, to check the shape without a client.
"""
import math, struct, sys, os

LEN, HALF, TAPER = 15.0, 1.1, 4.5           # length, half the shaft's thickness, length of the point
HEAD_X, HEAD_Y, HEAD_Z, HEAD_OFF = 1.2, 2.4, 1.9, 0.6    # the head: a flat block, set off to one side
SKIN_W, SKIN_H = 64, 8
SUNK = 3.0      # the point is this far ahead of the origin, so a planted spike looks driven in while its
                # entity stays outside the wall (one inside a wall is not sent to clients at all)
DIR = "models/objects/arspike"
COOL = 5        # skins, from red hot to cold
skin_name = lambda k: "skin.pcx" if k == 0 else "skin%d.pcx" % k

def build():
    """verts [(x,y,z)], st [(s,t)] one per vert, tris [(a,b,c)]"""
    verts, tris = [], []
    def ring(x, hy, hz, oz=0.0):
        i = len(verts)
        for sy, sz in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
            verts.append((x, sy * hy, sz * hz + oz))
        return i
    def band(a, b):
        for i in range(4):
            j = (i + 1) % 4
            tris.append((a + i, a + j, b + i)); tris.append((a + j, b + j, b + i))
    def cap(a, flip):
        t = [(a, a + 1, a + 2), (a, a + 2, a + 3)]
        tris.extend([(x, z, y) for x, y, z in t] if flip else t)
    head_back = ring(-LEN, HEAD_Y, HEAD_Z, HEAD_OFF)
    head_front = ring(-LEN + HEAD_X, HEAD_Y, HEAD_Z, HEAD_OFF)
    neck = ring(-LEN + HEAD_X, HALF, HALF)
    shaft = ring(-TAPER, HALF, HALF)
    edge = ring(0.0, HALF, 0.15)            # a chisel point: full width, no height
    cap(head_back, False); band(head_back, head_front); cap(head_front, True)
    band(neck, shaft); band(shaft, edge); cap(edge, True)
    st = [(int(round((1 + v[0] / LEN) * (SKIN_W - 1))), SKIN_H // 2) for v in verts]
    verts = [(x + SUNK, y, z) for x, y, z in verts]     # the point lies ahead of the origin: see SUNK
    return verts, st, tris + [(a, c, b) for a, b, c in tris]    # both windings: no culling hides a side

def md2(names):
    verts, st, tris = build()
    lo = [min(v[i] for v in verts) for i in range(3)]; hi = [max(v[i] for v in verts) for i in range(3)]
    sc = [max((hi[i] - lo[i]) / 255.0, 1e-4) for i in range(3)]
    fr = struct.pack("<6f16s", *sc, *lo, b"spike")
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

# from the head (cold iron) to the point (white hot); the glow map is dark where the iron is cold
HOT = [(0.00, (58, 50, 50)), (0.30, (120, 28, 12)), (0.55, (215, 55, 10)), (0.78, (255, 140, 25)), (1.00, (255, 232, 130))]
GLOW = [(0.00, (0, 0, 0)), (0.30, (70, 8, 0)), (0.55, (200, 45, 5)), (0.78, (255, 135, 20)), (1.00, (255, 232, 130))]

def ramp(stops, t):
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        if t <= t1:
            k = (t - t0) / (t1 - t0)
            return [c0[i] + k * (c1[i] - c0[i]) for i in range(3)]
    return list(stops[-1][1])

def nearest(pal, rgb):
    best, bd = 0, 1e9
    for i in range(255):        # 255 is the transparent index
        d = sum((pal[3 * i + c] - rgb[c]) ** 2 for c in range(3))
        if d < bd:
            best, bd = i, d
    return best

def pcx(pal, stops, heat=1.0):
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, SKIN_W - 1, SKIN_H - 1, 72, 72, b"", 0, 1, SKIN_W, 1, b"")
    row = b"".join(bytes([0xC1, nearest(pal, ramp(stops, heat * x / (SKIN_W - 1.0)))]) for x in range(SKIN_W))
    return head + row * SKIN_H + b"\x0c" + pal

def render(pal, path):
    from PIL import Image, ImageDraw
    verts, st, tris = build()
    W, H, S = 640, 360, 26.0
    im = Image.new("RGB", (W, H), (30, 34, 40)); dr = ImageDraw.Draw(im)
    col = lambda vi: tuple(int(c) for c in ramp(HOT, st[vi][0] / (SKIN_W - 1.0)))
    for row, (ax, depth) in enumerate(((2, 1), (1, 2))):    # from the side (x,z), from above (x,y)
        oy = H * (0.28 + 0.44 * row)
        pr = lambda v: (W * 0.82 + v[0] * S, oy - v[ax] * S)
        for a, b, c in sorted(tris[:len(tris) // 2], key=lambda t: sum(verts[i][depth] for i in t)):
            m = [sum(col(i)[k] for i in (a, b, c)) // 3 for k in range(3)]
            dr.polygon([pr(verts[a]), pr(verts[b]), pr(verts[c])], fill=tuple(m), outline=(0, 0, 0))
        dr.text((6, oy - 60), "from the side" if row == 0 else "from above", fill=(255, 255, 255))
    im.save(path)

def main():
    a = sys.argv[1:]
    png = None
    if "--png" in a:
        i = a.index("--png"); png = a[i + 1]; del a[i:i + 2]
    pal = palette(a[0]); out = os.path.join(a[1], DIR); os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "tris.md2"), "wb").write(md2([DIR + "/" + skin_name(k) for k in range(COOL)]))
    for k in range(COOL):       # cooling: the heat draws back toward the head's cold end of the ramp
        heat = 1.0 - k / (COOL - 1.0)
        open(os.path.join(out, skin_name(k)), "wb").write(pcx(pal, HOT, heat))
        open(os.path.join(out, skin_name(k).replace(".pcx", "_glow.pcx")), "wb").write(pcx(pal, GLOW, heat))
    if png:
        render(pal, png)

main()
