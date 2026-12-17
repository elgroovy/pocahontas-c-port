"""Subsystem classifier for unnamed functions: votes from callee/variable/caller name prefixes -> writes ida/func_class.json {addr: prefix}.
usage: classify_funcs.py ida/func_summary.txt ida/func_class.json"""
import sys, json, re, collections
PFX = ["audio", "fade", "palette", "dma", "plane", "sprite", "vram", "heap", "form", "bhc3", "player", "camera", "surface", "terrain",
       "collision", "objtype", "object", "level1", "level2", "level3", "level4", "level5", "level6", "level", "state", "pad", "z80", "worker", "frame", "math", "lz", "mem", "anim", "int", "vdp", "gfx", "script", "dac", "random", "timer", "scroll", "debug", "boot"]
ALIAS = {"vint": "int", "hint": "int", "VDP": "vdp", "random": "math", "objscript": "object", "frame_task": "frame", "task_state": "frame"}
def pre(n):
    if not n: return None
    for k, v in ALIAS.items():
        if n.startswith(k): return v
    w = n.split("_")[0]
    return w if w in PFX else None
def addr_of(n):
    m = re.match(r"(?:sub_|loc_|nullsub_|unk_)?([0-9A-Fa-f]{3,6})$", n or "")
    return "%06X" % int(m.group(1), 16) if m else None
out = {}; nbr = {}
for l in open(sys.argv[1]):
    a, size, ni = l.split("|")[0].split()
    parts = l.split("|")
    callers = parts[1].split(":", 1)[1].strip().split(","); callees = parts[2].split(":", 1)[1].strip().split(","); vs = parts[3].split(":", 1)[1].strip().split(",")
    vote = collections.Counter()
    for n in callees + vs:
        p = pre(n)
        if p: vote[p] += 2
    for n in callers:
        p = pre(n)
        if p: vote[p] += 1
    nbr[a] = [x for x in (addr_of(n) for n in callers + callees) if x]
    if vote: out[a] = vote.most_common(1)[0][0]
for _ in range(12):                      # propagate through unnamed neighbours
    new = {}
    for a, ns in nbr.items():
        if a in out: continue
        v = collections.Counter(out[n] for n in ns if n in out)
        if v: new[a] = v.most_common(1)[0][0]
    if not new: break
    out.update(new)
json.dump(out, open(sys.argv[2], "w"))
print(len(out), "classified of", sum(1 for _ in open(sys.argv[1])))
print(collections.Counter(out.values()).most_common(30))
