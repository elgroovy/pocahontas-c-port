# usage: ida/range_in.txt holds "START END" (hex) lines -> ida/range_out.txt linear disassembly (forces instructions; run on a scratch copy)
import ida_auto, idc, ida_ua, ida_bytes, ida_lines
ida_auto.auto_wait()
o = open("ida/range_out.txt", "w")
for l in open("ida/range_in.txt"):
    p = l.split()
    if len(p) < 2: continue
    ea, end = int(p[0], 16), int(p[1], 16)
    while ea < end:
        if not ida_bytes.is_code(ida_bytes.get_flags(ea)):
            ida_bytes.del_items(ea, 0, 2); ida_ua.create_insn(ea)
        t = ida_lines.tag_remove(idc.generate_disasm_line(ea, 0)).split(";")[0].rstrip()
        o.write("%06X  %s\n" % (ea, t))
        sz = idc.get_item_size(ea); ea += sz if sz else 2
o.close(); idc.qexit(0)
