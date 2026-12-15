#!/usr/bin/env python3
"""mkslick.py -- the flamethrower's fuel puddle: a flat film with petrol's rainbow sheen.

    mkslick.py <colormap.pcx or a .pak holding pics/colormap.pcx> <outdir> [--png <file>]

Writes models/objects/arsslick/tris<n>.md2, one film per entry of SIZES, each with SKINS skins, under <outdir>.  The model is a flat,
uneven blob lying in the plane across its X axis, so an entity whose angles point along a surface's
normal lays it on that surface; it sits BACK units behind the origin, because the puddle's entity
stays a few units off the surface (one inside a wall is not sent to clients).  The skins are the
same film with its colour bands moved on, so stepping the skin number makes it shimmer.
"""
import colorsys, math, os, struct, sys

DIR = "models/objects/arsslick"
SIZES = (18.0, 36.0, 42.0, 50.0)  # one film per size: the blob's mean radius, units.  The film fades out at about 0.75 of it,
                            # and puddles lie at least 36 apart (FUEL_MERGE_R), so neighbours always overlap into one.
                            # The first, small one is for places the others do not fit: a stair, a ledge, a beam
                            # (ars_flamer.c picks; its fit[] table goes with these sizes)
R = SIZES[0]
VAR = 0         # which film is being made: each has its own swirls
BACK = 2.2      # how far behind the origin the film lies (the entity is 3 off the surface)
RIM = 18        # points around the edge
SKINS = 6
SKIN = 128      # skin width and height, pixels
skin_name = lambda k: "skin%d_%d.pcx" % (VAR, k)
model_name = lambda: "tris%d.md2" % VAR

def edge(a):
    """the blob's radius toward angle a, as a share of R"""
    return 0.86 + 0.14 * math.sin(3 * a + 0.6) + 0.10 * math.sin(5 * a + 2.1) + 0.05 * math.sin(8 * a)

def build():
    verts = [(-BACK, 0.0, 0.0)]
    for i in range(RIM):
        a = 2 * math.pi * i / RIM
        verts.append((-BACK, math.cos(a) * R * edge(a), math.sin(a) * R * edge(a)))
    tris = [(0, 1 + i, 1 + (i + 1) % RIM) for i in range(RIM)]
    ext = R * 1.15
    st = [(int(round((v[1] / ext * 0.5 + 0.5) * (SKIN - 1))), int(round((v[2] / ext * 0.5 + 0.5) * (SKIN - 1)))) for v in verts]
    return verts, st, tris + [(a, c, b) for a, b, c in tris]    # both windings: seen from either side

def md2(names):
    verts, st, tris = build()
    lo = [min(v[i] for v in verts) for i in range(3)]; hi = [max(v[i] for v in verts) for i in range(3)]
    sc = [max((hi[i] - lo[i]) / 255.0, 1e-4) for i in range(3)]
    fr = struct.pack("<6f16s", *sc, *lo, b"slick")
    for v in verts:
        fr += struct.pack("4B", *[min(255, max(0, int(round((v[i] - lo[i]) / sc[i])))) for i in range(3)], 5)
    cmds = b""
    for t in tris:
        cmds += struct.pack("<i", 3)
        for vi in t:
            cmds += struct.pack("<ffi", (st[vi][0] + 0.5) / SKIN, (st[vi][1] + 0.5) / SKIN, vi)
    cmds += struct.pack("<i", 0)
    skins = b"".join(n.encode().ljust(64, b"\0") for n in names)
    stb = b"".join(struct.pack("<hh", *x) for x in st)
    trb = b"".join(struct.pack("<6h", a, b, c, a, b, c) for a, b, c in tris)
    o = 68; ofs = []
    for blob in (skins, stb, trb, fr, cmds):
        ofs.append(o); o += len(blob)
    head = struct.pack("<4s16i", b"IDP2", 8, SKIN, SKIN, 40 + 4 * len(verts), len(names), len(verts), len(st), len(tris),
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

def _h(ix, iy, seed):
    seed += VAR * 101
    n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xffffffff
    n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
    return ((n ^ (n >> 16)) & 0xffff) / 65535.0

def noise(x, y, seed):
    """smooth value noise, 0..1, three octaves"""
    tot, amp, norm = 0.0, 1.0, 0.0
    for o in range(3):
        ix, iy = math.floor(x), math.floor(y); fx, fy = x - ix, y - iy
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        a, b = _h(ix, iy, seed + o), _h(ix + 1, iy, seed + o)
        c, d = _h(ix, iy + 1, seed + o), _h(ix + 1, iy + 1, seed + o)
        tot += amp * (a + (b - a) * fx + (c + (d - c) * fx - a - (b - a) * fx) * fy); norm += amp
        x, y, amp = x * 2.03 + 11.7, y * 2.03 - 5.3, amp * 0.5
    return tot / norm

def film(u, v, k):
    """(r, g, b, alpha), each 0..1, at (u, v) in -1..1 of skin k.

    The colour is the real thing in small: light reflected off the top and the bottom of a film of
    fuel interferes, and which colours survive depends on how thick the film is there.  So this
    makes a thickness that wanders (warped noise, thinner toward the edge) and asks, for red, green
    and blue light, how much comes back at that thickness.  That gives petrol's own washed pinks,
    greens and golds in swirls instead of a painted rainbow.  Each skin breathes the thickness a
    little, every spot at its own moment, and the set loops."""
    wx = u + 1.6 * (noise(u * 1.1 + 4.0, v * 1.1, 7) - 0.5)
    wy = v + 1.6 * (noise(u * 1.1, v * 1.1 + 9.0, 8) - 0.5)
    r = math.hypot(u, v)
    n1 = noise(wx * 1.25 + 20, wy * 1.25 + 20, 1)
    breathe = math.sin(2 * math.pi * (k / float(SKINS) + noise(u * 0.9 + 3, v * 0.9 + 3, 5) * 2))
    thick = 470 - 170 * r + 1250 * (n1 - 0.5) + 22 * breathe     # nanometres
    thick = max(40.0, thick)
    col = [math.sin(2 * math.pi * 1.4 * thick / lam) ** 2 for lam in (650.0, 532.0, 460.0)]
    # the sheen comes and goes over the puddle, and the fuel under it is dark
    sheen = 0.35 + 0.65 * noise(wx * 1.1 + 40, wy * 1.1 - 13, 3)
    grey = sum(col) / 3
    col = [grey + (c - grey) * 0.85 for c in col]
    dark = (0.05, 0.04, 0.03)
    rgb = [dark[i] + col[i] * 0.46 * sheen for i in range(3)]   # dim: the client brightens model skins (0.72 glared)
    # an uneven edge that fades out, so the model's own outline never shows
    rim = 0.74 + 0.75 * (noise(u * 1.4 + 70, v * 1.4 + 70, 9) - 0.5)
    alpha = max(0.0, min(1.0, (rim - r) / 0.34))     # a wide, gradual edge: neighbours melt into each other
    alpha = alpha * alpha * (3 - 2 * alpha) * 0.5    # and see-through enough that the floor shows (0.82, then 0.62, sat on top of it)
    return rgb[0], rgb[1], rgb[2], alpha

def nearest(pal, rgb, memo={}):
    key = tuple(int(c) >> 2 for c in rgb)
    if key not in memo:
        best, bd = 0, 1e9
        for i in range(255):        # 255 is the transparent index
            d = sum((pal[3 * i + c] - rgb[c]) ** 2 for c in range(3))
            if d < bd:
                best, bd = i, d
        memo[key] = best
    return memo[key]

def texels(k):
    return [[film(2.0 * x / (SKIN - 1) - 1, 2.0 * y / (SKIN - 1) - 1, k) for x in range(SKIN)] for y in range(SKIN)]

def pixels(pal, tx):
    """for a client that loads only .pcx skins: the palette's nearest colours, no soft edge"""
    return [[nearest(pal, [255 * c for c in t[:3]]) for t in row] for row in tx]

def png(tx, path):
    """true colour with the soft edge in the alpha: Q2PRO takes a .png beside a .pcx skin in its place"""
    from PIL import Image
    im = Image.new("RGBA", (SKIN, SKIN))
    im.putdata([tuple(int(255 * min(1.0, max(0.0, c)) + 0.5) for c in t) for row in tx for t in row])
    im.save(path)

def pcx(pal, px):
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, SKIN - 1, SKIN - 1, 72, 72, b"", 0, 1, SKIN, 1, b"")
    return head + b"".join(bytes([0xC1, i]) for row in px for i in row) + b"\x0c" + pal

def render(path):
    """every film's first skin, at its size, on a floor-grey ground, as a client that loads the .png sees it"""
    from PIL import Image
    global VAR
    S = 5.0
    im = Image.new("RGBA", (int(sum(2 * r * S + 16 for r in SIZES)) + 16, int(2 * SIZES[-1] * S) + 32), (96, 92, 86, 255))
    x = 16
    for VAR, r in enumerate(SIZES):
        t = Image.new("RGBA", (SKIN, SKIN))
        t.putdata([tuple(int(255 * min(1.0, max(0.0, c)) + 0.5) for c in p) for row in texels(0) for p in row])
        w = int(2 * r * S)
        im.alpha_composite(t.resize((w, w), Image.BILINEAR), (x, 16 + int((SIZES[-1] - r) * S)))
        x += w + 16
    im.convert("RGB").save(path)

def main():
    a = sys.argv[1:]
    shot = None
    if "--png" in a:
        i = a.index("--png"); shot = a[i + 1]; del a[i:i + 2]
    pal = palette(a[0]); out = os.path.join(a[1], DIR); os.makedirs(out, exist_ok=True)
    global VAR, R
    for old in os.listdir(out):
        os.remove(os.path.join(out, old))
    for VAR, R in enumerate(SIZES):
        open(os.path.join(out, model_name()), "wb").write(md2([DIR + "/" + skin_name(k) for k in range(SKINS)]))
        for k in range(SKINS):
            tx = texels(k)
            open(os.path.join(out, skin_name(k)), "wb").write(pcx(pal, pixels(pal, tx)))
            png(tx, os.path.join(out, skin_name(k).replace(".pcx", ".png")))
    if shot:
        render(shot)

main()
