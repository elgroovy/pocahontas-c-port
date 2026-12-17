# Headless: idat.exe -A -S"tools\ida\dump_addr.py" ida\pocahontas.i64   -> ida\pocahontas_addr.txt, _funcs.txt, _names.txt, _gaps.txt
import ida_auto, ida_ida, idc, idautils, ida_funcs, ida_name, ida_bytes, ida_lines
ida_auto.auto_wait()
out = idc.get_idb_path().replace(".i64", "")
mn, mx = ida_ida.inf_get_min_ea(), ida_ida.inf_get_max_ea()
with open(out + "_addr.txt", "w") as f:       # every item: "ADDR  text" (with names, comments)
    ea = mn
    while ea < mx:
        nm = ida_name.get_name(ea)
        if nm and not nm.startswith(("unk_", "byte_", "word_", "dword_")): f.write("%06X %s:\n" % (ea, nm))
        t = ida_lines.tag_remove(idc.generate_disasm_line(ea, 0))
        f.write("%06X     %s\n" % (ea, t))
        ea = idc.next_head(ea, mx)
        if ea == idc.BADADDR: break
with open(out + "_funcs.txt", "w") as f:
    for ea in idautils.Functions():
        f.write("%06X %06X %s\n" % (ea, ida_funcs.get_func(ea).end_ea, ida_name.get_name(ea)))
with open(out + "_names.txt", "w") as f:
    for ea, n in idautils.Names(): f.write("%06X %s\n" % (ea, n))
with open(out + "_gaps.txt", "w") as f:        # ranges IDA left as raw/unknown bytes (not code, not defined data): check against ROM
    ea = mn
    while ea < mx:
        if ida_bytes.is_unknown(ida_bytes.get_flags(ea)):
            s = ea
            while ea < mx and ida_bytes.is_unknown(ida_bytes.get_flags(ea)): ea += 1
            f.write("%06X %06X %d\n" % (s, ea, ea - s))
        else: ea = idc.next_head(ea, mx)
idc.qexit(0)
