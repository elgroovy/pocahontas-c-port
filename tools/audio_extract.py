"""Turns sound programs cut out of the ROM into gen/songs_data.c. Still run by extract_rom.py, but the file is not built: the sound driver reads the ROM."""
def build(programs, gen):
    open(gen + "/songs_data.c", "w").write("/* generated */\n")
