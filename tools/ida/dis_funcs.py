# usage: put function addresses (hex, one per line) in ida/funcs_in.txt -> ida/funcs_out.txt with disassembly of each whole function
import ida_auto, idc, ida_funcs, ida_name, ida_lines
ida_auto.auto_wait()
o = open("ida/funcs_out.txt", "w")
for l in open("ida/funcs_in.txt"):
    if not l.strip(): continue
    ea = int(l.split()[0], 16); f = ida_funcs.get_func(ea)
    if not f: continue
    o.write("=== %06X %s (%d bytes)\n" % (ea, ida_name.get_name(ea), f.end_ea - ea))
    cur = ea
    while cur < f.end_ea:
        t = ida_lines.tag_remove(idc.generate_disasm_line(cur, 0)).split(";")[0].rstrip()
        o.write("%06X  %s\n" % (cur, t)); cur = idc.next_head(cur, f.end_ea)
        if cur == idc.BADADDR: break
o.close(); idc.qexit(0)
