#!/usr/bin/env python3
"""Arsenal: generates the shared gauge's pictures, one bar in 11 fill states per gun-type colour.

    mkgauge.py <colormap.pcx or a .pak holding pics/colormap.pcx> <outdir> [--png <file>]

Writes <outdir>/pics/arsg_<c><n>.pcx, c = the gun type's letter (COLOURS below), n = 0..10 segments lit.
The game draws one with `picn arsg_<c><n>` in the strip's layout (ARS_Hud in src/arsenal/ars_select.c),
so the pictures use none of the 256 image slots.  A set is made only for gun types that use the gauge.
GAUGE_W here and ARS_GAUGE_W in ars_select.c belong together.
--png draws every state of every colour, enlarged, to check them without a client.
"""
import struct, sys, os

SEG, SEG_W, GAP, H = 10, 8, 1, 12
GAUGE_W = 4 + SEG * SEG_W + (SEG - 1) * GAP     # a 1-pixel frame and a 1-pixel margin each side: 93
COLOURS = {"k": (0xb4, 0xbc, 0xc8)}             # kit grey; add a gun type here when it gets a gauge
FRAME, BACK, SLOT = (150, 150, 150), (12, 12, 14), (44, 46, 52)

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
    best, bd = 0, 1e9
    for i in range(255):        # 255 is the transparent index
        d = sum((pal[3 * i + c] - rgb[c]) ** 2 for c in range(3))
        if d < bd:
            best, bd = i, d
    return best

def bar(colour, lit):
    """rows of (r, g, b)"""
    shade = lambda k: tuple(min(255, int(c * k)) for c in colour)
    img = [[BACK] * GAUGE_W for _ in range(H)]
    for x in range(GAUGE_W):
        img[0][x] = img[H - 1][x] = FRAME
    for y in range(H):
        img[y][0] = img[y][GAUGE_W - 1] = FRAME
    for s in range(SEG):
        x0 = 2 + s * (SEG_W + GAP)
        for y in range(2, H - 2):
            for x in range(x0, x0 + SEG_W):
                if s >= lit:
                    img[y][x] = SLOT
                elif y == 2:
                    img[y][x] = shade(1.25)         # a lit segment: bright along the top,
                elif y >= H - 4:
                    img[y][x] = shade(0.62)         # darker along the bottom
                else:
                    img[y][x] = shade(1.0)
    return img

def pcx(pal, img):
    w, h = len(img[0]), len(img)
    bpl = w + (w & 1)
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, w - 1, h - 1, 72, 72, b"", 0, 1, bpl, 1, b"")
    cache, body = {}, b""
    for row in img:
        idx = [cache.setdefault(c, nearest(pal, c)) for c in row]
        idx += [idx[-1]] * (bpl - w)
        body += b"".join(bytes([0xC1, i]) for i in idx)
    return head + body + b"\x0c" + pal

def main():
    a = sys.argv[1:]
    png = None
    if "--png" in a:
        i = a.index("--png"); png = a[i + 1]; del a[i:i + 2]
    pal = palette(a[0]); out = os.path.join(a[1], "pics"); os.makedirs(out, exist_ok=True)
    for c, colour in COLOURS.items():
        for n in range(SEG + 1):
            open(os.path.join(out, "arsg_%s%d.pcx" % (c, n)), "wb").write(pcx(pal, bar(colour, n)))
    if png:
        from PIL import Image
        Z = 4
        im = Image.new("RGB", (len(COLOURS) * (GAUGE_W + 8) * Z, (SEG + 1) * (H + 4) * Z), (70, 60, 50))
        for ci, colour in enumerate(COLOURS.values()):
            for n in range(SEG + 1):
                img = bar(colour, n)
                for y in range(H):
                    for x in range(GAUGE_W):
                        i = nearest(pal, img[y][x]); rgb = tuple(pal[3 * i:3 * i + 3])
                        for dy in range(Z):
                            for dx in range(Z):
                                im.putpixel(((ci * (GAUGE_W + 8) + 4 + x) * Z + dx, (n * (H + 4) + 2 + y) * Z + dy), rgb)
        im.save(png)

main()
