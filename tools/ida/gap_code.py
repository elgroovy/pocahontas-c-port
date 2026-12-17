# Walks the uncovered gaps (ida/gaps2.txt from gaps.py) and turns plausible straight-line code at gap starts into functions.
import ida_auto, idc, ida_funcs, ida_ua, idautils, ida_bytes
LIM = 0x7C000
exec(open("tools/ida/sweep.py").read().split("def ptrs")[0].replace('log = open("ida/sweep.log", "w")','log = open("ida/gap_code.log", "w")'))
added = 0
rows = []
for l in open("ida/gaps2.txt"):
    p = l.split()
    try: rows.append((int(p[0], 16), int(p[1], 16)))
    except: pass
for s, e in rows:
    pos = s
    while pos < e and pos < LIM:
        if pos & 1: pos += 1; continue
        if not plausible(pos, minn=3):
            break
        idc.create_insn(pos); ida_funcs.add_func(pos); ida_auto.auto_wait()
        f = ida_funcs.get_func(pos)
        if not f: break
        P("func", hex(pos), hex(f.end_ea)); added += 1
        pos = f.end_ea
P("added", added)
idc.save_database(idc.get_idb_path(), 0)
idc.qexit(0)
