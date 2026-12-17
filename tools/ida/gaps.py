import idautils, idc, ida_funcs, ida_bytes, ida_segment
cov=[]
for ea in idautils.Functions():
    f=ida_funcs.get_func(ea)
    for (s,e) in idautils.Chunks(ea):
        cov.append((s,e))
cov.sort()
out=open(r"ida/gaps2.txt","w")
LIM=0x7C000
pos=0x200; tot=0
for s,e in cov:
    if s>pos and pos<LIM:
        out.write("%06X %06X %d\n"%(pos,min(s,LIM),min(s,LIM)-pos)); tot+=min(s,LIM)-pos
    pos=max(pos,e)
if pos<LIM: out.write("%06X %06X %d\n"%(pos,LIM,LIM-pos)); tot+=LIM-pos
out.write("TOTAL %d\n"%tot)
out.close(); idc.qexit(0)
