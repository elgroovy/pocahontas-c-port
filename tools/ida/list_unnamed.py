import idautils, idc, ida_funcs, ida_name
out=open(r"ida/unnamed.txt","w")
for ea in idautils.Functions():
    n=idc.get_func_name(ea)
    if n.startswith("sub_") or n.startswith("nullsub_") or n.startswith("unk_"):
        f=ida_funcs.get_func(ea)
        refs=len(list(idautils.CodeRefsTo(ea,0)))
        out.write("%06X %d %d\n"%(ea,f.end_ea-f.start_ea,refs))
out.close()
idc.qexit(0)
