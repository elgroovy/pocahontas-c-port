import ida_auto, idc, idautils, ida_funcs, ida_name
ida_auto.auto_wait()
o = open("ida/fn_refs.txt", "w")
for ea in idautils.Functions():
    n = ida_name.get_name(ea)
    if "_fn_" not in n: continue
    f = ida_funcs.get_func(ea)
    refs = sum(1 for _ in idautils.XrefsTo(ea))
    o.write("%06X %d %d %s\n" % (ea, f.end_ea - ea, refs, n))
o.close(); idc.qexit(0)
