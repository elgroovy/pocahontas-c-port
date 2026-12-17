# Removes swept functions that are almost certainly data: unreferenced from code (no call/jump/branch/pc-relative code ref)
# and with >= 25% suspicious instructions (ori/andi/dc/illegal/bit ops/etc.).
import idautils, idc, ida_funcs, ida_ua, ida_bytes, ida_xref
SUS=("ori","illegal","andi","dc","btst","bset","bclr","bchg","eori","subi","addi","negx","nbcd","cmpi","")
log=open("ida/sweep_prune.log","w")
dele=[]
for ea in list(idautils.Functions()):
    n=idc.get_func_name(ea)
    if not n.startswith("sub_"): continue
    f=ida_funcs.get_func(ea)
    insn=ida_ua.insn_t(); cur=ea; cnt=0; bad=0
    while cur<f.end_ea:
        l=ida_ua.decode_insn(insn,cur)
        if l==0: bad+=1; cur+=2; continue
        m=(insn.get_canon_mnem() or ""); cnt+=1
        if m in SUS: bad+=1
        cur+=l
    refs=[x for x in idautils.XrefsTo(ea,0) if x.type in (ida_xref.fl_CN,ida_xref.fl_CF,ida_xref.fl_JN,ida_xref.fl_JF)]
    if not refs and cnt and bad/cnt>=0.25:
        dele.append((ea,f.end_ea))
for s,e in dele:
    ida_funcs.del_func(s); idc.del_items(s,idc.DELIT_SIMPLE,e-s)
    log.write("%06X %d\n"%(s,e-s))
log.write("deleted %d\n"%len(dele)); log.close()
idc.save_database(idc.get_idb_path(),0); idc.qexit(0)
