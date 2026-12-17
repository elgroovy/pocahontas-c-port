"""Groups sprite templates (type 7/8) by what their sprites show. Ranges come from visual inspection of
tools/re/anim_sheet.py contact sheets (renders are not committed). usage: object_catalog.py <gen/rom.bin> [out.json]
Writes {template_addr: name} where name = <group>_<HEX>."""
import sys, json, struct, bisect
rom = open(sys.argv[1], "rb").read()
# (first template address of the range, group name); sorted
R = [(0x0, "meeko"), (0xA11C, "sparkle"), (0xA488, "invisible_marker"), (0x13B42, "pocahontas"), (0x13BAA, "meeko"),
 (0x13C7E, "sparkle"), (0x308E2, "sparkle"), (0x3772A, "pocahontas"), (0x380A8, "hair_streak"), (0x381E4, "pocahontas"),
 (0x38580, "hair_streak"), (0x38928, "pocahontas"), (0x424C2, "autumn_leaves"), (0x42910, "pocahontas"),
 (0x4425A, "twig_debris"), (0x4472E, "floating_log"), (0x4500A, "boulder"), (0x457C8, "lily_pad"), (0x458BE, "splash"),
 (0x45CE2, "beehive"), (0x46132, "insect_swarm"), (0x469BE, "leaf_fx"), (0x46F04, "dart"), (0x47338, "twig_debris"),
 (0x47C4A, "hollow_log"), (0x47DFC, "insect_swarm"), (0x47F98, "bear"), (0x4860C, "beehive"), (0x487F4, "floating_log"),
 (0x48BFA, "twig_debris"), (0x48D56, "deer"), (0x49496, "bush"), (0x499A2, "clay_bowl"), (0x49CBE, "clay_pot"),
 (0x49E72, "boulder"), (0x4A41C, "wooden_crate"), (0x4A810, "rope_swing"), (0x4AC0E, "fish"), (0x4B03A, "floating_log"),
 (0x4BCCA, "splash"), (0x4BD96, "otter"), (0x4C4BA, "ship_prop"), (0x4D628, "water_swirl"), (0x4D938, "floating_log"),
 (0x4DC3A, "ember"), (0x4E228, "floating_log"), (0x4E69A, "ratcliffe_silhouette"), (0x4EA6C, "ratcliffe"),
 (0x4EE6C, "pocahontas"), (0x4F8FC, "ornament"), (0x4FB6E, "shadow"), (0x4FDA6, "powhatan"), (0x5051A, "otter"),
 (0x51248, "john_smith"), (0x52442, "pocahontas"), (0x55EA6, "sparkle"), (0x56684, "stone_slab"), (0x56E8E, "meeko"),
 (0x5AECE, "sparkle"), (0x5B8DC, "deer"), (0x5C1A8, "pocahontas"), (0x5CD12, "john_smith"), (0x5D53E, "rock"),
 (0x5D6CC, "water_swirl"), (0x5D7C8, "hawk"), (0x5D90E, "water_swirl"), (0x5DA0A, "hawk"), (0x5DB44, "deer"),
 (0x5E13C, "percy"), (0x5E878, "meeko"), (0x5EF4E, "sparkle"), (0x5F564, "settler_soldier"), (0x61852, "native_warrior"),
 (0x61CCC, "twig_debris"), (0x622A4, "floating_log"), (0x62978, "percy"), (0x63976, "water_fx"), (0x63A1A, "squirrel"),
 (0x63E9A, "pinecone"), (0x64DD4, "haystack"), (0x65FF0, "john_smith"), (0x6669C, "pocahontas"), (0x66EA8, "pocahontas"),
 (0x67020, "invisible_marker"), (0x675A6, "hawk"), (0x67A84, "supply_crates"), (0x68090, "squirrel"), (0x684FC, "bear"),
 (0x68670, "percy"), (0x68A06, "squirrel"), (0x68AEC, "fish"), (0x68D14, "wolf"), (0x68EAC, "deer"), (0x694DC, "boulder"),
 (0x69780, "fish"), (0x6B712, "otter"), (0x6D42E, "hawk"), (0x6E0C4, "treasure_chest"), (0x6E2BC, "kekata"),
 (0x6E466, "pocahontas"), (0x6E6CC, "kocoum"), (0x6E8F4, "blue_plant"), (0x6ED1E, "wolf"), (0x6F056, "willow_face"),
 (0x6F4A8, "meeko"), (0x6F8AC, "wolf"), (0x6FE4A, "stone_slab"), (0x700C8, "pocahontas"), (0x7056E, "seated_spirit"),
 (0x70754, "john_smith"), (0x709CA, "pocahontas"), (0x70C54, "ship_sails"), (0x70DC8, "pocahontas"), (0x717FE, "pinecone"),
 (0x71A12, "water_fx"), (0x71E84, "meeko"), (0x71FF4, "deer"), (0x72150, "pocahontas"), (0x726A0, "john_smith"),
 (0x727D6, "pocahontas"), (0x729AA, "john_smith"), (0x72A2C, "john_smith")]
R.sort()
starts = [a for a, _ in R]
def group(a): return R[max(0, bisect.bisect_right(starts, a) - 1)][1]
# type-8 (streamed) templates get their own override table
R8 = {0x383BA: "hair_streak", 0x429DA: "pocahontas", 0x48046: "bear", 0x4FE7A: "powhatan", 0x51ACC: "john_smith",
 0x5C280: "pocahontas", 0x5F79A: "settler_soldier", 0x616B0: "pocahontas", 0x61A06: "powhatan", 0x70472: "pocahontas"}
LOGIC = {0x14: 'spawn_group', 0x3C: 'moving_surface', 0x50: 'camera_controller', 0x64: 'timer_trigger', 0xB4: 'view_region_gate', 0xC8: 'moving_surface_b', 0xDC: 'dynamic_box_object', 0xF0: 'random_timer_trigger'}
out = {}; i = 0; pat = bytes.fromhex("4EF9000751AC")
while True:
    i = rom.find(pat, i)
    if i < 0: break
    if i % 2 == 0:
        t = struct.unpack(">H", rom[i + 6:i + 8])[0]
        if t in LOGIC:
            out["%s_%X" % (LOGIC[t], i)] = i
        if t in (0x8C, 0xA0):
            g = R8.get(i) if t == 0xA0 and i in R8 else ("streamed_" + group(i) if t == 0xA0 else group(i))
            out["%s_%X" % (g, i)] = i
    i += 2
# animation headers and frame records reached from the sprite templates (first template wins for shared ones)
u16 = lambda a: struct.unpack(">H", rom[a:a + 2])[0]; u32 = lambda a: struct.unpack(">I", rom[a:a + 4])[0]
data_names = {}
for k, a in out.items():
    if u16(a + 6) not in (0x8C, 0xA0): continue
    h = u32(a + 0xC) & 0xFFFFFF; n = u16(h)
    if not (0 < n < 300 and h < len(rom) - 12): continue
    if h in data_names: continue
    data_names[h] = "anim_" + k
    for f in range(n):
        e = h + 0xC + 10 * f
        r = u32(e) & 0xFFFFFF
        if 0 < r < len(rom) - 8 and r not in data_names: data_names[r] = "frame_%s_%d" % (k, f)
# per-template handler code: functions referenced from a template's data, or placed right after it
import bisect
_ts = sorted(out.values()); _tn = {a: k for k, a in out.items()}; _ref = {}
for t in _ts:
    for o in range(t + 6, t + 0x40, 2):
        v = u32(o)
        if 0x200 <= v < 0x7C000 and not v & 1 and v not in _ref: _ref[v] = _tn[t]
def script_name(f):
    """Name for an unnamed function that belongs to a template (None if unrelated). Player-group handlers are player states."""
    k = _ref.get(f)
    if k is None:
        i = bisect.bisect_right(_ts, f) - 1
        if i >= 0 and 0 <= f - _ts[i] < 0x60: k = _tn[_ts[i]]
    if k is None: return None
    g = k.rsplit("_", 1)[0]
    if g in ("pocahontas", "streamed_pocahontas"): return "player_state_%06X" % f
    return "objscript_%s_%06X" % (g, f)
if len(sys.argv) > 2: json.dump(out, open(sys.argv[2], "w"), indent=0)
from collections import Counter
c = Counter(k.rsplit("_", 1)[0] for k in out)
for k, v in sorted(c.items()): print("%-28s %d" % (k, v))
print(len(out), "named")
