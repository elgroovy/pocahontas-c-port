"""Contact sheets of object templates' first animation frame (renders go to scratch dirs; do NOT commit them).
usage: anim_sheet.py <rom> <type offset (dec/hex)> <out.png> [first] [count] [palette table addr]
Templates = ROM longs 4EF9 000751AC; +6 type offset, +0xC animation header (type 0x8C) -> frame entries -> frame record -> sprite parts."""
import struct, sys
from PIL import Image, ImageDraw
rom = open(sys.argv[1], "rb").read()
u16 = lambda a: struct.unpack(">H", rom[a:a+2])[0]
u32 = lambda a: struct.unpack(">I", rom[a:a+4])[0]
s8 = lambda b: b - 256 if b > 127 else b

import os
BLOCKS = []   # (virtual start, decoded bytes): BHC3 blocks the game decompresses to RAM; type 8 tile sources are virtual ROM addresses inside them (ROM 0x1FE4/0x78248)
_d = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "bhc3")
if os.path.isdir(_d):
    for fn in sorted(os.listdir(_d)):
        BLOCKS.append((int(fn.split(".")[0], 16), open(os.path.join(_d, fn), "rb").read()))
def tile_bytes(src, ti):
    for st, data in BLOCKS:
        if st <= src < st + len(data):
            o = src - st + ti * 32; return data[o:o + 32]
    return rom[src + ti * 32: src + ti * 32 + 32]

def templates():
    out = []; i = 0
    pat = bytes.fromhex("4EF9000751AC")
    while True:
        i = rom.find(pat, i)
        if i < 0: break
        if i % 2 == 0: out.append((i, u16(i + 6), u32(i + 0xC)))
        i += 2
    return out

def palette(table, slot):
    p = u32(table + 4 * slot) & 0xFFFFFF
    mask = u16(p); q = p + 2; cols = [None] * 16
    for i in range(16):
        if mask & (0x8000 >> i):
            cols[i] = u16(q); q += 2
    def rgb(c): return ((c & 0xE) * 18, ((c >> 4) & 0xE) * 18, ((c >> 8) & 0xE) * 18)
    return [None if c is None else rgb(c) for c in cols]

def render_frame(rec, pal):
    n = u16(rec); src = u32(rec + 2) & 0xFFFFFF; parts = []
    for k in range(n):
        a = rec + 8 + 4 * k
        sz = rom[a]; tile = rom[a + 1]
        # ROM 0x761AE: x/y registers are NOT reset per part -> offsets are cumulative deltas
        cx_ = (parts[-1][2] if parts else 0) + s8(rom[a + 2]); cy_ = (parts[-1][3] if parts else 0) + s8(rom[a + 3])
        parts.append((sz, tile, cx_, cy_))
    if not parts: return None
    xs = []; ys = []
    for sz, t, x, y in parts:
        w = ((sz >> 2) & 3) + 1; h = (sz & 3) + 1
        xs += [x, x + 8 * w]; ys += [y, y + 8 * h]
    x0, y0 = min(xs), min(ys); W, H = max(xs) - x0, max(ys) - y0
    if W > 400 or H > 400 or W <= 0 or H <= 0: return None
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    for sz, t, x, y in reversed(parts):  # VDP: earlier sprite entries have priority
        w = ((sz >> 2) & 3) + 1; h = (sz & 3) + 1
        for cx in range(w):
            for cy in range(h):
                ti = t + cx * h + cy
                d = tile_bytes(src, ti)
                if len(d) < 32: continue
                for py in range(8):
                    for px in range(8):
                        b = d[py * 4 + px // 2]; v = (b >> 4) if px % 2 == 0 else b & 15
                        if v and pal[v]:
                            im.putpixel((x - x0 + cx * 8 + px, y - y0 + cy * 8 + py), pal[v] + (255,))
    return im

def first_frame(hdr, pal):
    cnt = u16(hdr)
    if cnt == 0 or cnt > 200: return None
    rec = u32(hdr + 0xC) & 0xFFFFFF
    if rec >= len(rom) - 16: return None
    return render_frame(rec, pal)

if __name__ == "__main__":
    ty = int(sys.argv[2], 0); out = sys.argv[3]
    first = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    count = int(sys.argv[5]) if len(sys.argv) > 5 else 40
    table = int(sys.argv[6], 0) if len(sys.argv) > 6 else 0x266FDA
    tl = [t for t in templates() if t[1] == ty][first:first + count]
    cols = 8; cell = 128
    sheet = Image.new("RGB", (cols * cell, ((len(tl) + cols - 1) // cols) * (cell + 12)), (40, 40, 60))
    dr = ImageDraw.Draw(sheet)
    for i, (a, t, d) in enumerate(tl):
        cx, cy = (i % cols) * cell, (i // cols) * (cell + 12)
        dr.text((cx + 2, cy), "%X" % a, fill=(255, 255, 0))
        try:
            hdr = d & 0xFFFFFF
            slot = rom[hdr + 0xA]
            im = None
            if hdr < len(rom) - 0x20:
                best = -1
                for tb in ([table] if len(sys.argv) > 6 else (0x266FDA, 0x26705E, 0x2670E2, 0x267166)):
                    cand = first_frame(hdr, palette(tb, slot))
                    n = 0 if cand is None else sum(1 for px in cand.getdata() if px[3])
                    if n > best: best, im = n, cand
        except Exception as e:
            im = None
        if im:
            sc = min(1, (cell - 4) / max(im.size))
            if sc < 1: im = im.resize((max(1, int(im.size[0] * sc)), max(1, int(im.size[1] * sc))))
            sheet.paste(im, (cx + 2, cy + 12), im)
    sheet.save(out)
    print(len(tl), "templates ->", out)
