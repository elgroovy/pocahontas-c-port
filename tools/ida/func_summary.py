# Writes ida/func_summary.txt: one line per unnamed function: addr size insns | callers | callees | named vars | notable
import ida_auto, idc, idautils, ida_funcs, ida_name, ida_ua, ida_xref
ida_auto.auto_wait()
def un(n): return n.startswith(("sub_","nullsub_","loc_","unk_"))
out = open("ida/func_summary.txt","w")
A5 = 0xFF8000
for ea in idautils.Functions():
    n = ida_name.get_name(ea)
    if not un(n): continue
    f = ida_funcs.get_func(ea)
    callers=set(); callees=set(); vars_=set(); ni=0; mn={}
    for r in idautils.XrefsTo(ea):
        cf = ida_funcs.get_func(r.frm)
        callers.add(ida_name.get_name(cf.start_ea) if cf else "%X"%r.frm)
    cur = ea
    while cur < f.end_ea:
        ni += 1
        for r in idautils.XrefsFrom(cur, 0):
            if r.type in (ida_xref.fl_CN, ida_xref.fl_CF) :
                t = ida_name.get_name(r.to)
                if r.to != ea: callees.add(t)
        m = idc.print_insn_mnem(cur); mn[m]=mn.get(m,0)+1
        for op in (0,1):
            if idc.get_operand_type(cur,op) in (idc.o_displ,idc.o_mem):
                v = idc.get_operand_value(cur,op)
                if idc.get_operand_type(cur,op)==idc.o_mem:
                    nm_ = ida_name.get_name(v)
                else:
                    sv = (v & 0xFFFF) - 0x10000 if (v & 0xFFFF) & 0x8000 else (v & 0xFFFF)
                    nm_ = ida_name.get_name((A5+sv) & 0xFFFFFF) if "(a5)" in idc.print_operand(cur,op) else ""
                if nm_ and not un(nm_) and not nm_.startswith(("byte_","word_","dword_","unk_")): vars_.add(nm_)
        cur = idc.next_head(cur, f.end_ea)
        if cur == idc.BADADDR: break
    top = ",".join("%s%d"%(k,v) for k,v in sorted(mn.items(), key=lambda x:-x[1])[:3])
    out.write("%06X %d %d | in:%s | out:%s | v:%s | %s\n"%(ea,f.end_ea-ea,ni,
      ",".join(sorted(callers))[:90], ",".join(sorted(x for x in callees))[:150], ",".join(sorted(vars_))[:110], top))
out.close(); idc.qexit(0)
