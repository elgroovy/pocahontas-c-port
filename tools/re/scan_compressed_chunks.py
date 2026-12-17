"""Find chunks (u32 tag with bit31 set, u32 size, payload) whose payload is a clean decompress_lz stream of exactly its declared length."""
import sys, struct; sys.path.insert(0, "tools/re")
from funcom_lz import decompress
d = open("rom/Pocahontas (USA).md", "rb").read()
hits = []
for p in range(0x200, len(d) - 16, 2):
    if not d[p] & 0x80 or d[p+12] not in (1, 2): continue
    size = struct.unpack(">I", d[p+4:p+8])[0]
    if not 16 < size < 0x40000: continue
    n = int.from_bytes(d[p+8:p+12], "little")
    if not 64 <= n <= 0x40000: continue
    try: o, e = decompress(d, p + 8)
    except Exception: continue
    if len(o) == n and e - (p + 8) <= size: hits.append((p, d[p:p+4], size, n, e - (p + 8)))
print(len(hits))
for h in hits[:40]: print("0x%X tag %s size %d unpacked %d packed %d" % (h[0], h[1].hex(), h[2], h[3], h[4]))
