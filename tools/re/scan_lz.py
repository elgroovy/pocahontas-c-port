import sys; sys.path.insert(0,"tools/re")
from funcom_lz import decompress,Bad
d=open("rom/Pocahontas (USA).md","rb").read()
hits=[]
for p in range(0x200,len(d)-8):
    n=int.from_bytes(d[p:p+4],"little"); m=d[p+4]
    if m not in(1,2) or n<256 or n>0x40000: continue
    try: o,e=decompress(d,p)
    except Exception: continue
    if len(o)==n: hits.append((p,m,n,e-p))
print(len(hits))
for h in hits: print("0x%X method %d unpacked %d packed %d end 0x%X"%(h[0],h[1],h[2],h[3],h[0]+5+h[3]-5))
