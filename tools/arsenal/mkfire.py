#!/usr/bin/env python3
"""Arsenal: builds the mod's fire sprites from filmed fire, so every flame has one, realistic look.

    mkfire.py <colormap.pcx or a .pak holding pics/colormap.pcx> <source dir> <outdir> [--png <file>]

The source is "Fire FX - Burning Fire Animation" by Mikodrak (opengameart.org/content/
fire-fx-burning-fire-animation, CC0): 40 frames in two layers, fire_1b_40_<n>.png (back) and
fire_1f_40_<n>.png (front).  It is not in this repository; fetch FIRE.zip from that page and unpack it.

Writes into <outdir>/sprites/:
  arsflame.sp2   a standing fire, FLAME_FRAMES frames, its foot at the entity's origin
                 (a burning player, a lit fuel patch)
  arsflame_s.sp2 the same at 0.4 of the size (the flame on a flare)
  arspuff.sp2    a flamethrower puff, PUFF_FRAMES frames: a ball cut from the same fire that grows
                 and thins out, centred
each frame as a .png (soft edge; Q2PRO uses it in place of the .pcx when it can) and a .pcx (Quake 2
palette, dithered, for a client that cannot).  The film is graded from yellow toward orange.
(Flames drawn by formula were tried twice before this and read as a cartoon.)
The frame counts here and FIRE_LOOPN / FLAMER_FRAMES in src/arsenal belong together.
--png draws every frame on a dark background, soft above and palette below.
"""
import struct, sys, os
import numpy as np
from PIL import Image

FLAME_FRAMES, PUFF_FRAMES = 10, 6
RES = 2                     # picture pixels a game unit: the sprite's size in the world is the .sp2's
FLAME_W, FLAME_H = 72, 84   # game units
GRADE = (1.06, 0.70, 0.45)  # red, green, blue: the film is yellow-green, a flame in a dark map wants orange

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
    return np.frombuffer(data[-768:], np.uint8).reshape(256, 3).astype(float)

def source(src):
    """the 40 filmed frames, back and front layers put together, cut to the fire and graded: RGBA floats"""
    frames = []
    for n in range(1, 41):
        im = Image.open(os.path.join(src, "fire_1b_40_%d.png" % n)).convert("RGBA")
        im.alpha_composite(Image.open(os.path.join(src, "fire_1f_40_%d.png" % n)).convert("RGBA"))
        frames.append(np.asarray(im).astype(float))
    cover = np.max([f[..., 3] for f in frames], axis=0) > 24
    ys, xs = np.where(cover)
    out = []
    for f in frames:
        f = f[ys.min():ys.max() + 1, xs.min():xs.max() + 1].copy()
        for c in range(3):
            f[..., c] = np.clip(f[..., c] * GRADE[c], 0, 255)
        out.append(f)
    return out

def resize(f, w, h):
    return np.asarray(Image.fromarray(f.astype(np.uint8), "RGBA").resize((w, h), Image.LANCZOS)).astype(float)

def puff(f, size, k):
    """a round piece of the fire, frame k of PUFF_FRAMES: tight and bright when young, ragged and thin later"""
    h, w = f.shape[:2]
    s = min(h, w)
    f = resize(f[h - s:h, (w - s) // 2:(w - s) // 2 + s], size, size)   # the hot lower middle of the fire
    c = (size - 1) / 2.0
    yy, xx = np.mgrid[0:size, 0:size]
    r = np.hypot(xx - c, yy - c) / (size / 2.0)
    age = k / (PUFF_FRAMES - 1.0)
    f[..., 3] *= np.clip((1 - r) * 3.0, 0, 1) * (1.0 - 0.45 * age)
    f[..., 3] = np.clip(f[..., 3] * (1.8 - 0.6 * age), 0, 255)          # the film is thin: a young puff is solid
    f[..., 1] *= 1.0 - 0.25 * age                                       # it cools toward red
    return f

BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0

def pcx(pal, f):
    """Quake 2 palette picture, error-diffused: the palette has few fire colours"""
    h, w = f.shape[:2]
    err = f[..., :3].copy(); idx = np.zeros((h, w), np.uint8)
    lit = pal[:255]
    use = np.unique(((f[..., :3].reshape(-1, 1, 3)[::7] - lit[None]) ** 2).sum(axis=2).argmin(axis=1))
    sub = lit[use]
    for y in range(h):
        sgn = 1 if y % 2 == 0 else -1
        for x in (range(w) if sgn > 0 else range(w - 1, -1, -1)):
            c = np.clip(err[y, x], 0, 255)
            j = ((sub - c) ** 2).sum(axis=1).argmin(); idx[y, x] = use[j]
            e = c - sub[j]
            if 0 <= x + sgn < w: err[y, x + sgn] += e * 7 / 16
            if y + 1 < h:
                if 0 <= x - sgn < w: err[y + 1, x - sgn] += e * 3 / 16
                err[y + 1, x] += e * 5 / 16
                if 0 <= x + sgn < w: err[y + 1, x + sgn] += e * 1 / 16
    thr = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    idx[f[..., 3] / 255.0 < 0.30 + 0.3 * thr] = 255     # 255 is the transparent index
    bpl = w + (w & 1)
    head = struct.pack("<4B6H48sBBHH58s", 10, 5, 1, 8, 0, 0, w - 1, h - 1, 72, 72, b"", 0, 1, bpl, 1, b"")
    body = b""
    for row in idx:
        body += b"".join(bytes([0xC1, v]) for v in list(row) + [255] * (bpl - w))
    return head + body + b"\x0c" + pal.astype(np.uint8).tobytes(), idx

def sp2(frames):
    out = struct.pack("<4sii", b"IDS2", 2, len(frames))
    for w, h, ox, oy, name in frames:
        out += struct.pack("<4i64s", w, h, ox, oy, name.encode())
    return out

def main():
    a = sys.argv[1:]
    sheet = None
    if "--png" in a:
        i = a.index("--png"); sheet = a[i + 1]; del a[i:i + 2]
    pal = palette(a[0]); film = source(a[1]); out = os.path.join(a[2], "sprites"); os.makedirs(out, exist_ok=True)
    step = len(film) // FLAME_FRAMES
    big = [resize(film[k * step], FLAME_W * RES, FLAME_H * RES) for k in range(FLAME_FRAMES)]
    # a sprite is drawn from -origin_y to height - origin_y above the entity: 0 stands it on its origin
    sets = {"arsflame": [(f, FLAME_W, FLAME_H, FLAME_W // 2, 0) for f in big]}
    sw, sh = int(FLAME_W * 0.4), int(FLAME_H * 0.4)
    sets["arsflame_s"] = [(resize(f, sw * RES, sh * RES), sw, sh, sw // 2, 0) for f in big]
    sizes = [22, 32, 44, 54, 62, 64]
    sets["arspuff"] = [(puff(film[(k * 7) % len(film)], sizes[k] * RES, k), sizes[k], sizes[k], sizes[k] // 2, sizes[k] // 2)
                       for k in range(PUFF_FRAMES)]
    hard = {}
    for name, frames in sets.items():
        recs = []
        for k, (f, w, h, ox, oy) in enumerate(frames):
            base = "%s_%d" % (name, k)
            data, idx = pcx(pal, f); hard[base] = idx
            open(os.path.join(out, base + ".pcx"), "wb").write(data)
            Image.fromarray(np.clip(f, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(out, base + ".png"))
            recs.append((w, h, ox, oy, "sprites/%s.pcx" % base))
        open(os.path.join(out, name + ".sp2"), "wb").write(sp2(recs))
    if sheet:
        cw, fh = FLAME_W * RES + 4, FLAME_H * RES + 4
        im = Image.new("RGBA", (FLAME_FRAMES * cw, 2 * (fh + 132)), (38, 40, 46, 255))
        for half in (0, 1):
            yo = half * (fh + 132)
            for name in ("arsflame", "arspuff"):
                for k, (f, w, h, ox, oy) in enumerate(sets[name]):
                    if half:
                        ix = hard["%s_%d" % (name, k)]
                        rgba = np.dstack([pal[ix].astype(np.uint8), np.where(ix == 255, 0, 255).astype(np.uint8)])
                    else:
                        rgba = np.clip(f, 0, 255).astype(np.uint8)
                    im.alpha_composite(Image.fromarray(rgba, "RGBA"), (k * cw + 2, yo))
                yo += fh
        im.convert("RGB").save(sheet)

main()
