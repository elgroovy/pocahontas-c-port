"""Render a FORM/SEGA asset (TLHD+CMAP+TILE+BODY) from the ROM to a PNG.  usage: render_form.py <rom> <form offset hex> <out.png>
Output goes wherever you point it - do not commit renders (they are the game's graphics)."""
import struct, sys
from PIL import Image

def parse_form(d, p):
    assert d[p:p+4] == b"FORM" and d[p+8:p+12] == b"SEGA"
    end = p + 8 + struct.unpack(">I", d[p+4:p+8])[0]; q = p + 12; ch = {}
    while q < end:
        t = d[q:q+4]; s = struct.unpack(">I", d[q+4:q+8])[0]; ch[t] = d[q+8:q+8+s]; q += 8 + s + (s & 1)
    return ch

def render(ch, scale=2):
    w, h = struct.unpack(">HH", ch[b"TLHD"][:4])
    cm = struct.unpack(">%dH" % (len(ch[b"CMAP"]) // 2), ch[b"CMAP"])
    pal = [((c & 0xF) * 17, ((c >> 4) & 0xF) * 17, ((c >> 8) & 0xF) * 17) for c in cm]   # Mega Drive 0x0BGR
    tm = struct.unpack(">%dH" % (w * h), ch[b"TILE"]); body = ch[b"BODY"]
    im = Image.new("RGB", (w * 8, h * 8))
    for cy in range(h):
        for cx in range(w):
            c = tm[cy * w + cx]; t = body[(c & 0x7FF) * 32:(c & 0x7FF) * 32 + 32]
            base = ((c >> 13) & 3) * 16                       # palette line (CMAP may hold several lines)
            for y in range(8):
                for x in range(8):
                    sx = 7 - x if c & 0x800 else x; sy = 7 - y if c & 0x1000 else y
                    n = (t[sy * 4 + sx // 2] >> (4 if sx % 2 == 0 else 0)) & 15
                    if len(t) == 32 and base + n < len(pal): im.putpixel((cx * 8 + x, cy * 8 + y), pal[base + n] if len(pal) > 16 else pal[n])
    return im.resize((w * 8 * scale, h * 8 * scale), Image.NEAREST)

if __name__ == "__main__":
    d = open(sys.argv[1], "rb").read(); render(parse_form(d, int(sys.argv[2], 16))).save(sys.argv[3])
