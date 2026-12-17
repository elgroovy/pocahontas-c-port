# Iterative code discovery for the 68000 ROM. Run from the project root:
#   idat.exe -A -S"tools\ida\discover.py" ida\pocahontas.i64
# Seeds: tools/ida/seeds.txt. Then: every 32-bit immediate / pc-relative lea in ROM range that decodes as plausible code
# (linear decode up to a terminator without illegal/invalid insns) is added as a function; repeat until nothing new.
import ida_auto, idc, ida_funcs, ida_ua, ida_idp, idautils, ida_ida, ida_segment, ida_bytes
ROM_END = 0x400000
log = open("ida/discover.log", "w")
def P(*a):
    log.write(" ".join(str(x) for x in a) + "\n"); log.flush()

TERM = ("rts", "rte", "rtr", "jmp", "bra", "bra.s", "bra.w")
def plausible(ea, maxn=48):
    if ea & 1 or ea < 0x200 or ea >= ROM_END: return False
    insn = ida_ua.insn_t(); n = 0; cur = ea
    while n < maxn:
        l = ida_ua.decode_insn(insn, cur)
        if l == 0: return False
        mn = insn.get_canon_mnem().lower()
        if mn in ("illegal", "", "chk", "trapv", "reset", "stop", "bkpt") : return False
        if idc.get_wide_word(cur) == 0: return False   # 0x0000 = ori.b #0,d0 : padding/data
        if mn in ("rts", "rte", "rtr", "jmp", "bra"): return n >= 1 or mn in ("rts", "rte")
        cur += l; n += 1
    return True

import os
for l in [x for fn in ("tools/ida/seeds.txt","tools/ida/seeds_auto.txt") if os.path.exists(fn) for x in open(fn)]:
    l = l.split("#")[0].strip()
    if l:
        s = int(l, 16)
        if not ida_funcs.get_func(s):
            idc.create_insn(s); ida_funcs.add_func(s)
ida_auto.auto_wait()

passno = 0
while True:
    passno += 1
    cands = set()
    for f in idautils.Functions():
        fn = ida_funcs.get_func(f)
        for h in idautils.Heads(fn.start_ea, fn.end_ea):
            if not ida_bytes.is_code(ida_bytes.get_flags(h)): continue
            insn = ida_ua.insn_t()
            if ida_ua.decode_insn(insn, h) == 0: continue
            for op in insn.ops:
                if op.type == ida_ua.o_void: break
                if op.type == ida_ua.o_imm and op.dtype == ida_ua.dt_dword and 0x200 <= op.value < ROM_END: cands.add(op.value)
                if op.type in (ida_ua.o_mem, ida_ua.o_near) and 0x200 <= op.addr < ROM_END: cands.add(op.addr)
    new = 0
    for c in sorted(cands):
        if ida_funcs.get_func(c) or ida_bytes.is_code(ida_bytes.get_flags(c)): continue
        if plausible(c):
            idc.create_insn(c); ida_funcs.add_func(c); new += 1
    ida_auto.auto_wait()
    P("pass", passno, "candidates", len(cands), "new functions", new, "total", sum(1 for _ in idautils.Functions()))
    if new == 0 or passno >= 40: break
idc.save_database(idc.get_idb_path(), 0)
idc.qexit(0)
