"""Port of the game's decompressor sub_7B0CC (ROM 0x7B0CC).
Stream: u32 little-endian output length, u8 method (1 or 2), then the method's data.  Returns (output, bytes_consumed)."""
class Bad(Exception): pass

def decompress(rom, p):
    n = int.from_bytes(rom[p:p+4], "little"); m = rom[p+4]; p += 5
    out = bytearray(); rem = n
    def u8():
        nonlocal p
        if p >= len(rom): raise Bad("eof")
        v = rom[p]; p += 1; return v
    def le16():
        lo = u8(); hi = u8(); return lo | (hi << 8)
    def copy(dist, cnt):
        if cnt < 0 or cnt > n + 16: raise Bad("count")
        if dist == 0:
            if p + cnt > len(rom): raise Bad("eof")
            for _ in range(cnt): out.append(u8())
        else:
            if dist > len(out): raise Bad("dist")
            for _ in range(cnt): out.append(out[-dist])
    if m == 1:
        def val():
            b = u8()
            if b < 0xFE: return b
            if b == 0xFE: return le16()
            hi = le16(); lo = le16(); return (hi << 16) | lo
        while True:
            dist = val(); cnt = val()          # copies cnt bytes (the original loops dbf with cnt-1)
            copy(dist, cnt); rem -= cnt
            if rem <= 0: break
    elif m == 2:
        while rem != 0:
            b = u8()
            if b & 0x80: dist = b & 0xF; ln = (b >> 4) & 7
            else:
                ln = b & 0x1F; t = (b << 1) & 0xFF
                if not (t & 0x80): ln = (ln << 8) | u8()
                if t & 0x40: dist = u8()
                else: dist = u8() << 8; dist |= u8()
            rem -= ln
            if rem < 0: ln += rem; rem = 0
            if ln < 0: break
            copy(dist, ln)
    else: raise Bad("method")
    return bytes(out), p
