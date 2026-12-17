import idautils, idc, ida_auto, ida_funcs, ida_bytes
ida_auto.auto_wait()
# seed: reset vector, IM1 interrupt vector 0x38, NMI 0x66, and the jump target
for a in (0x0, 0x38, 0x66, 0x88A):
    idc.create_insn(a); ida_funcs.add_func(a)
ida_auto.auto_wait()
out = open(r"ida/z80_disasm.txt", "w")
ea = 0
end = idc.get_inf_attr(idc.INF_MAX_EA)
while ea < end:
    if ida_bytes.is_code(ida_bytes.get_flags(ea)):
        out.write("%04X %s\n" % (ea, idc.generate_disasm_line(ea, 0)))
    else:
        out.write("%04X ; data %02X\n" % (ea, ida_bytes.get_byte(ea)))
    ea = idc.next_head(ea, end)
    if ea == idc.BADADDR: break
out.close()
idc.qexit(0)
