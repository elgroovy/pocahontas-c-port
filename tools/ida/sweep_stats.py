import idautils, idc, ida_funcs, ida_ua, ida_bytes, collections
before=set(int(l.split()[0],16) for l in open("ida/unnamed.txt"))  # old unnamed (subset); not used for membership
out=open("ida/sweep_stats.txt","w")
rows=[]
for ea in idautils.Functions():
    f=ida_funcs.get_func(ea)
    n=idc.get_func_name(ea)
    if not n.startswith("sub_"): continue
    insn=ida_ua.insn_t(); cur=ea; cnt=0; bad=0; mn=collections.Counter()
    while cur<f.end_ea:
        l=ida_ua.decode_insn(insn,cur)
        if l==0: bad+=1; cur+=2; continue
        m=(insn.get_canon_mnem() or "")
        mn[m]+=1; cnt+=1
        if m in ("ori","illegal","andi","dc","btst","bset","bclr","bchg","eori","subi","addi","negx","nbcd","cmpi") : bad+=1
        cur+=l
    rows.append((ea,f.end_ea-ea,cnt,bad,mn.most_common(3)))
for r in rows: out.write("%06X %d %d %d %s\n"%r)
out.close(); idc.qexit(0)
