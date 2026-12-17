# Run headless: idat.exe -A -S"tools\ida\export_asm.py" ida\pocahontas.i64
import ida_auto, ida_loader, ida_ida, idc, idautils, ida_funcs, ida_name
ida_auto.auto_wait()
out = idc.get_idb_path().replace(".i64", "")
mn, mx = ida_ida.inf_get_min_ea(), ida_ida.inf_get_max_ea()
idc.gen_file(idc.OFILE_LST, out + ".lst", mn, mx, 0)
with open(out + "_funcs.txt", "w") as f:
    for ea in idautils.Functions():
        f.write("%06X %06X %s\n" % (ea, ida_funcs.get_func(ea).end_ea, ida_name.get_name(ea)))
with open(out + "_names.txt", "w") as f:
    for ea, n in idautils.Names():
        f.write("%06X %s\n" % (ea, n))
idc.qexit(0)
