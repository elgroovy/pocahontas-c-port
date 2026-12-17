import idautils, idc, ida_funcs
out=open(r"ida/unnamed_dis.txt","w")
for ea in idautils.Functions():
    n=idc.get_func_name(ea)
    if not (n.startswith("sub_") or n.startswith("nullsub_")): continue
    f=ida_funcs.get_func(ea)
    refs=len(list(idautils.CodeRefsTo(ea,0)))
    out.write("\n### %06X size=%d refs=%d\n"%(ea,f.end_ea-f.start_ea,refs))
    a=ea
    while a<f.end_ea:
        d=idc.generate_disasm_line(a,0)
        d=d.split(';')[0].rstrip()
        out.write("%06X %s\n"%(a,d))
        a=idc.next_head(a,f.end_ea)
        if a==idc.BADADDR: break
out.close(); idc.qexit(0)
