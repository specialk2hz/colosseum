#!/usr/bin/env python3
"""Arsenal: generates the saber's view model (MD2), one per blade colour, with its skins.

    mksaber.py <colormap.pcx or a .pak holding pics/colormap.pcx> <outdir> [--png <dir>]

Writes <outdir>/models/weapons/v_arsaber/<colour>.md2, <colour>.pcx and <colour>_glow.pcx (the glow
map keeps the blade bright in dark rooms on clients that read one).  Frames: 0 = at rest, 1..7 = a
swing from the right over the top to the left, 8..14 = the same from the left.  The client blends
between frames, so the swing is smooth although the server steps it ten times a second.
--png renders every frame as the player would see it, to check the shape without a client.
The poses here and the cut's timing in src/arsenal/ars_saber.c belong together.
"""
import math, struct, sys, os

SWING = 7
COLOURS = [("red", 0xf2), ("green", 0xd0), ("blue", 0xf3), ("yellow", 0xdc), ("orange", 0xe0), ("white", 0x0f)]
HILT_LEN, HILT_R, BLADE_LEN, BLADE_R, SIDES = 5.0, 0.75, 27.0, 0.55, 6
DIR = "models/weapons/v_arsaber"

def norm(v):
    l = math.sqrt(sum(c * c for c in v)); return [c / l for c in v]
def cross(a, b):
    return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def ma(a, s, b):
    return [a[i] + s * b[i] for i in range(3)]

def pose(frame):
    """hand position and blade direction; model space: x forward, y left, z up, origin = the eye"""
    if frame == 0:
        phi, hr, hz, lean, fwd = -14.0, 9.0, -10.0, 0.30, 20.0
    else:
        n = (frame - 1) % SWING
        side = 1.0 if frame <= SWING else -1.0
        t = n / (SWING - 1.0)
        e = t * t * (3 - 2 * t)                 # eased: slow wind-up, fast middle, follow-through
        phi = side * (-55 + 160 * e)            # from tilted back on one side to pointing down-out on the other
        hr = side * (12 - 21 * e)               # the hand crosses the view
        hz = -9.0 + 3.5 * math.sin(math.pi * e) - 1.5 * e
        lean = 0.20 + 0.70 * math.sin(math.pi * e)  # leans out toward the enemy in the middle
        fwd = 20.0 + 3 * math.sin(math.pi * e)
    p = math.radians(phi)
    d = norm([lean, math.sin(p), math.cos(p)])
    return [fwd, -hr, hz], d

def mesh(frame):
    h, d = pose(frame)
    u = norm(cross(d, [1, 0, 0])); v = cross(d, u)
    rings = [(-HILT_LEN, HILT_R), (0, HILT_R), (0, BLADE_R), (BLADE_LEN, BLADE_R)]
    verts = []
    for along, r in rings:
        c = ma(h, along, d)
        for i in range(SIDES):
            a = 2 * math.pi * i / SIDES
            verts.append(ma(ma(c, r * math.cos(a), u), r * math.sin(a), v))
    verts.append(ma(h, -HILT_LEN - 0.4, d))         # pommel
    verts.append(ma(h, BLADE_LEN + 1.5, d))         # tip
    return verts

def tris():
    """(v0, v1, v2, st): st 0 = hilt, 1 = blade.  Both windings, so no client's culling hides a side."""
    out = []
    def quad(r0, r1, st):
        for i in range(SIDES):
            j = (i + 1) % SIDES
            a, b, c, e = r0*SIDES+i, r0*SIDES+j, r1*SIDES+i, r1*SIDES+j
            out.append((a, b, c, st)); out.append((b, e, c, st))
    quad(0, 1, 0); quad(1, 2, 0); quad(2, 3, 1)
    pom, tip = 4 * SIDES, 4 * SIDES + 1
    for i in range(SIDES):
        j = (i + 1) % SIDES
        out.append((pom, j, i, 0)); out.append((3*SIDES+i, 3*SIDES+j, tip, 1))
    return out + [(a, c, b, st) for a, b, c, st in out]

def md2(skin):
    t = tris(); frames = [mesh(f) for f in range(1 + 2 * SWING)]
    nv = len(frames[0]); st = [(4, 8), (12, 8), (4, 4)]      # a loader may call a model with under three an empty one
    fr = b""
    for fi, vs in enumerate(frames):
        lo = [min(v[i] for v in vs) for i in range(3)]; hi = [max(v[i] for v in vs) for i in range(3)]
        sc = [max((hi[i] - lo[i]) / 255.0, 1e-4) for i in range(3)]
        fr += struct.pack("<6f16s", *sc, *lo, (b"idle" if fi == 0 else b"swing%02d" % fi))
        for v in vs:
            fr += struct.pack("4B", *[min(255, max(0, int(round((v[i] - lo[i]) / sc[i])))) for i in range(3)], 5)
    cmds = b""
    for a, b, c, s in t:
        cmds += struct.pack("<i", 3)
        for vi in (a, b, c):
            cmds += struct.pack("<ffi", st[s][0] / 16.0, st[s][1] / 16.0, vi)
    cmds += struct.pack("<i", 0)
    skins = skin.encode().ljust(64, b"\0")
    stb = b"".join(struct.pack("<hh", *x) for x in st)
    trb = b"".join(struct.pack("<6h", a, b, c, s, s, s) for a, b, c, s in t)
    o = 68; ofs = []
    for blob in (skins, stb, trb, fr, cmds):
        ofs.append(o); o += len(blob)
    head = struct.pack("<4s16i", b"IDP2", 8, 16, 16, 40 + 4 * nv, 1, nv, len(st), len(t), len(cmds) // 4,
                       len(frames), ofs[0], ofs[1], ofs[2], ofs[3], ofs[4], o)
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

def pcx(pal, hilt, blade):
    """16x16, left half the hilt's colour, right half the blade's"""
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, 15, 15, 72, 72, b"", 0, 1, 16, 1, b"")
    body = b""
    for y in range(16):
        for c in (hilt, blade):
            body += bytes([0xC0 | 8, c])
    return head + body + b"\x0c" + pal

def render(pal, col, frame, path):
    from PIL import Image, ImageDraw
    W, H = 640, 360
    im = Image.new("RGB", (W, H), (30, 34, 40)); dr = ImageDraw.Draw(im)
    vs = mesh(frame)
    def pr(v):
        return (W / 2 - v[1] / v[0] * W / 2, H / 2 - v[2] / v[0] * W / 2)
    rgb = lambda i: tuple(pal[3 * i: 3 * i + 3])
    ts = sorted(tris()[:len(tris()) // 2], key=lambda t: -sum(vs[i][0] for i in t[:3]))
    for a, b, c, s in ts:
        dr.polygon([pr(vs[a]), pr(vs[b]), pr(vs[c])], fill=rgb(col if s else 0x06))
    dr.line([(W/2 - 6, H/2), (W/2 + 6, H/2)], fill=(200, 200, 200)); dr.line([(W/2, H/2 - 6), (W/2, H/2 + 6)], fill=(200, 200, 200))
    dr.text((6, 4), "frame %d" % frame, fill=(255, 255, 255))
    im.save(path)

def main():
    a = sys.argv[1:]
    png = None
    if "--png" in a:
        i = a.index("--png"); png = a[i + 1]; del a[i:i + 2]
    pal = palette(a[0]); out = os.path.join(a[1], DIR); os.makedirs(out, exist_ok=True)
    for name, col in COLOURS:
        open(os.path.join(out, name + ".md2"), "wb").write(md2("%s/%s.pcx" % (DIR, name)))
        open(os.path.join(out, name + ".pcx"), "wb").write(pcx(pal, 0x06, col))
        open(os.path.join(out, name + "_glow.pcx"), "wb").write(pcx(pal, 0x00, col))
    if png:
        os.makedirs(png, exist_ok=True)
        for f in range(1 + 2 * SWING):
            render(pal, COLOURS[1][1], f, os.path.join(png, "f%02d.png" % f))

main()
