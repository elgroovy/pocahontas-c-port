# Lists functions that look like data decoded as code (ASCII text, long runs of ori/andi/oddities) -> ida/junk.txt
import ida_auto, idc, idautils, ida_funcs, ida_name
ida_auto.auto_wait()
rom = open("gen/rom.bin", "rb").read()
SUS = {"ori", "andi", "eori", "illegal", "dc", "chk", "trapv", "reset", "stop", "bkpt", "negx", "abcd", "sbcd", "roxl", "roxr", "subx", "addx", "movep", "line_a", "line_f", "cmpm"}
o = open("ida/junk.txt", "w")
for ea in idautils.Functions():
    f = ida_funcs.get_func(ea); n = ida_name.get_name(ea)
    if f.end_ea - ea < 6: continue
    b = rom[ea:f.end_ea]
    asc = sum(1 for x in b if 0x20 <= x < 0x7F) / len(b)
    cur = ea; ni = 0; sus = 0
    while cur < f.end_ea:
        m = (idc.print_insn_mnem(cur) or "").lower(); ni += 1
        if m in SUS or m == "": sus += 1
        cur = idc.next_head(cur, f.end_ea)
        if cur == idc.BADADDR: break
    if asc > 0.55 or (ni >= 4 and sus / ni > 0.3):
        o.write("%06X %06X %s asc=%.2f sus=%d/%d\n" % (ea, f.end_ea, n, asc, sus, ni))
o.close(); idc.qexit(0)
