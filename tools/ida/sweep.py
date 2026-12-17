# Code sweep: find code reachable only through data pointers. Candidates = even addresses in [0x200,0x7C000) that are stored as
# a 32-bit pointer anywhere in the ROM, where the neighbouring long (before or after) is also a plausible code/data pointer
# (i.e. part of a pointer table), or that are referenced as a long operand. Each must decode plausibly. Iterates to a fixpoint.
import ida_auto, idc, ida_funcs, ida_ua, idautils, ida_bytes, struct
ROM_END = 0x400000; LIM = 0x7C000
log = open("ida/sweep.log", "w")
def P(*a): log.write(" ".join(str(x) for x in a) + "\n"); log.flush()
rom = open("gen/rom.bin", "rb").read()
def plausible(ea, minn=4, maxn=60):
    if ea & 1 or ea < 0x200 or ea >= LIM: return False
    insn = ida_ua.insn_t(); n = 0; cur = ea
    while n < maxn:
        l = ida_ua.decode_insn(insn, cur)
        if l == 0: return False
        mn = (insn.get_canon_mnem() or "").lower()
        if mn in ("illegal", "", "chk", "trapv", "reset", "stop", "bkpt", "trap", "ori", "andi", "dc") and not (mn=="trap"): return False
        if idc.get_wide_word(cur) == 0: return False
        if mn in ("rts", "rte", "rtr", "jmp", "bra"): return n >= minn or mn in ("rts","rte")
        cur += l; n += 1
    return n >= maxn
def ptrs():
    out = {}
    for o in range(0, len(rom) - 3, 2):
        v = struct.unpack(">I", rom[o:o+4])[0]
        if 0x200 <= v < LIM and not v & 1: out.setdefault(v, []).append(o)
    return out
P("scanning pointers")
P_ = ptrs(); P("pointer values", len(P_))
total_new = 0
for passno in range(1, 30):
    new = 0
    for v, offs in sorted(P_.items()):
        if ida_funcs.get_func(v) or ida_bytes.is_code(ida_bytes.get_flags(v)): continue
        # pointer-table evidence: a neighbouring long (4 bytes before/after any occurrence) is also in range
        ok = False
        for o in offs:
            for n in (o - 4, o + 4):
                if 0 <= n < len(rom) - 3:
                    w = struct.unpack(">I", rom[n:n+4])[0]
                    if 0x200 <= w < ROM_END: ok = True
        if not ok: continue
        if plausible(v):
            idc.create_insn(v); ida_funcs.add_func(v); new += 1
    ida_auto.auto_wait(); total_new += new
    P("pass", passno, "new", new, "total funcs", sum(1 for _ in idautils.Functions()))
    if new == 0: break
P("total new", total_new)
idc.save_database(idc.get_idb_path(), 0)
idc.qexit(0)
