"""Builds everything the project needs from the original game: run this once with your own ROM dump.

    python tools/extract_rom.py [path/to/rom.md]

The ROM is looked for in: the command line, $POCAHONTAS_ROM, ./rom/*, ../*.md (a sibling file whose name contains "Pocahontas").
Output (all in gen/, git-ignored, never commit it - it contains the game's data):
    gen/rom.bin           raw copy of the ROM, loaded by the front end
    gen/songs_data.c      song data for src/audio, cut out of the Z80 sound programs in the ROM (tools/audio_extract.py)
The expected ROM is "Pocahontas (USA)" (128 KB, SHA-256 below); other dumps are refused unless --force.
"""
import glob, hashlib, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import audio_extract

SHA256 = "abc41905b5c46e9e9a2440b2b23ffcbdf3fcf8da98c1afe159bf28f9e0721587"   # SHA-256 of the expected ROM dump
ROM_SIZE = 0x400000   # 4 MB
# Z80 programs the 68000 uploads to the sound CPU: the addresses and lengths are the ROM_Z80_* entries of src/game/rom_map.h
Z80_FILES = {}   # TODO: ROM_Z80_<KEY> / ROM_Z80_<KEY>_LEN entries of rom_map.h -> output name

def z80_programs():
    import re
    h = open(os.path.join(ROOT, "src", "game", "rom_map.h"), encoding="utf-8").read()
    out = []
    for key, name in Z80_FILES.items():
        addr = int(re.search(r"#define\s+ROM_Z80_%s\s+(0x[0-9A-Fa-f]+)" % key, h).group(1), 16)
        n = int(re.search(r"#define\s+ROM_Z80_%s_LEN\s+(\d+)" % key, h).group(1))
        out.append((name, addr, n))
    return out

def find_rom(argv):
    args = [a for a in argv if not a.startswith("--")]
    if args: return args[0]
    if os.environ.get("POCAHONTAS_ROM"): return os.environ["POCAHONTAS_ROM"]
    for pat in (os.path.join(ROOT, "rom", "*"), os.path.join(ROOT, "..", "*Pocahontas*")):
        hits = sorted(glob.glob(pat))
        if hits: return hits[0]
    sys.exit("ROM not found: pass its path, set POCAHONTAS_ROM, or put it in %s" % os.path.join(ROOT, "rom"))

def main(argv):
    path = find_rom(argv)
    rom = open(path, "rb").read()
    print("ROM:", path, len(rom), "bytes")
    if len(rom) != ROM_SIZE or hashlib.sha256(rom).hexdigest() != SHA256:
        msg = "this is not the expected ROM (size %d, sha256 %s)" % (len(rom), hashlib.sha256(rom).hexdigest())
        if "--force" not in argv: sys.exit("error: " + msg + "\n(use --force to try anyway)")
        print("warning:", msg)
    gen = os.path.join(ROOT, "gen")
    os.makedirs(gen, exist_ok=True)

    # 1. 4 MB is too large to embed as a C array: keep a raw copy in gen/ (git-ignored) that the front end loads at run time
    open(os.path.join(gen, "rom.bin"), "wb").write(rom)
    print("wrote gen/rom.bin")

    # 2. song data from the Z80 sound programs (the logo program is silent and not needed)
    programs = {name: rom[addr:addr + n] for name, addr, n in z80_programs() }
    audio_extract.build(programs, gen)
    print("wrote gen/songs_data.c")
    extract_bhc3(rom, gen)

def extract_bhc3(rom, gen):
    """3. decode every BHC3 block (compressed chunks/FORMs, see docs/ASSETS.md section 2) into gen/bhc3/<offset>.bin"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "re"))
    from bhc3 import bhc3
    out = os.path.join(gen, "bhc3"); os.makedirs(out, exist_ok=True)
    n = 0; i = 0
    while True:
        i = rom.find(b"BHC3", i)
        if i < 0: break
        try:
            data = bhc3(rom, i)
            if data[:4] in (b"FORM", b"BODY", b"MAP ", b"GRAB", b"TILE", b"CMAP", b"TLHD", b"ANIM"):
                open(os.path.join(out, "%06X.bin" % i), "wb").write(data); n += 1
        except Exception:
            pass                       # the decoder's own immediates (0x747C8, 0x749D0) are not blocks
        i += 1
    print("wrote %d decoded BHC3 blocks to gen/bhc3/" % n)

if __name__ == "__main__":
    main(sys.argv[1:])
