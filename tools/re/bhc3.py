"""Decoder for the 'BHC3' compressed blocks (port of ROM routine 0x747C6). Reads a backward bitstream.
usage: bhc3.py <rom> <offset>   -> prints size and writes <offset>.bin in the current dir"""
import struct, sys

class BitRd:
    def __init__(s, data, end):
        s.d = data; s.pos = end; s.v = 0; s.n = 0; s.pending = None
        s._refill()
    def _refill(s):
        s.pos -= 4
        long_ = struct.unpack('>I', s.d[s.pos:s.pos+4])[0]
        s.v = ((long_ << 1) | 1) & 0xFFFFFFFF
        s.carry = long_ >> 31
        s.pending = s.carry
    def bit(s):
        if s.pending is not None:
            b = s.pending; s.pending = None; return b
        # emulate: add.l d6,d6 ; bne -> carry out of shift; sentinel-terminated
        out = (s.v >> 31) & 1
        s.v = (s.v << 1) & 0xFFFFFFFF
        if s.v == 0:                    # sentinel consumed -> next long
            s.pos -= 4
            l = struct.unpack('>I', s.d[s.pos:s.pos+4])[0]
            out = l >> 31
            s.v = ((l << 1) | 1) & 0xFFFFFFFF
        return out
    def bits(s, n):
        v = 0
        for _ in range(n): v = (v << 1) | s.bit()
        return v

def codeval(rd, tab):
    d5 = 0; d3 = 0; d1 = 0; i = 0
    while True:
        n = tab[i]
        if n:
            d3 = d5
            d1 += n
            d3 = ((d3 << n) | rd.bits(n)) & 0xFFFF
            d5 = d3
            d1m = d1 & 15
            d3 = ((d3 >> d1m) | (d3 << (16 - d1m))) & 0xFFFF   # ror.w d1,d3
        if d3 == (tab[i+2] << 8 | tab[i+3]): break
        i += 4
    extra = tab[i+1]
    v = 1
    for _ in range(extra): v = (v << 1) | rd.bit()
    return v

def bhc3(data, off):
    assert data[off:off+4] == b'BHC3'
    out_len, comp_len = struct.unpack('>II', data[off+4:off+12])
    w = (data[off+12] & 7)
    l0 = data[off+13]
    p = off + 14
    t0 = data[p:p+l0]; p += l0
    tabs = []
    for _ in range(3):
        l = struct.unpack('>H', data[p:p+2])[0]; p += 2
        tabs.append(data[p:p+l]); p += l
    t1, t2, t3 = tabs
    rd = BitRd(data, p + comp_len)
    out = bytearray(out_len)
    a1 = out_len                     # write backwards
    while a1 > 0:
        if rd.bit():                 # literal run
            run = codeval(rd, t1)
            for _ in range(run):
                if w == 7:
                    a1 -= 1; out[a1] = rd.bits(8)
                elif rd.bit():
                    idx = rd.bits(w)
                    a1 -= 1; out[a1] = t0[idx]
                else:
                    a1 -= 1; out[a1] = rd.bits(8)
        else:                        # match
            dist = codeval(rd, t2)
            ln = codeval(rd, t3)
            for _ in range(ln):
                out[a1-1] = out[a1-1+dist]; a1 -= 1
    return bytes(out)

if __name__ == '__main__':
    rom = open(sys.argv[1], 'rb').read()
    off = int(sys.argv[2], 0)
    o = bhc3(rom, off)
    print(len(o), o[:48].hex(' '))
    open('%X.bin' % off, 'wb').write(o)
