# Names for the Z80 sound driver database (ida/z80_driver.bin.i64, created from ROM 0x72C2A-0x7448B, origin 0).
#   idat.exe -A -S"tools\ida\z80_annotations.py" ida\z80_driver.bin.i64
# Read from the code; see docs/AUDIO.md.
import idc, ida_name, ida_funcs, ida_auto
F = [
 (0x0000,"z80_reset","DI, IM 1, SP = 0x1B20, jump to z80_main_init (0x88A)."),
 (0x0038,"z80_irq","IM 1 vector: saves SP in word 0x3E and returns (the driver is polled, not interrupt driven)."),
 (0x0041,"timer_tick","Counts one tick of the driver's software timer (0x3F/0x40)."),
 (0x0066,"psg_envelope_update","Steps the 4 PSG channel envelopes (attack/decay/sustain/release state per channel at 0x9..) and writes the attenuation to the PSG port 0x7F11."),
 (0x01D1,"cmd_ring_read","Reads the next byte of the command ring (0x1B40, 64 bytes; write index 0x36 set by the 68000, read index 0x37). Spins until a byte is available."),
 (0x01F9,"rom_read","A:HL = 24-bit ROM address, DE = Z80 RAM destination, C = byte count: sets the 0x6000 bank register (9 serial writes) and copies from the 0x8000 window with LDIR, in chunks of 7."),
 (0x0310,"dac_refill","Refills the DAC sample ring (0x1F00, 0x80 bytes at a time) from ROM through rom_read; handles looping and end of sample (state at 0x2FB..0x301)."),
 (0x03EF,"track_read_byte","IX = track: returns the next sequence byte, using a 16-byte read-ahead buffer at 0x1D80+track*16 refilled with rom_read."),
 (0x0458,"tracks_update","Loops over the 16 track records (0x1B80 + n*0x20) and ticks every active one (track_tick)."),
 (0x04B4,"track_tick","Increments the track's 16-bit delay counter (+7/+8); when it wraps, fetches and executes sequence events until a delay is set."),
 (0x04E6,"track_read_duration","Decodes a variable-length duration (6 bits per byte, prefix 0x80/0xC0) from the sequence."),
 (0x050E,"track_exec_event","Event dispatcher: bytes < 0x60 are notes, 0x60.. are control commands (jump chain at 0x537)."),
 (0x07CD,"sfx_slot_tick","Ticks the three sound-effect slot lists (YM at 0x176C, PSG at 0x1797 and 0x17AD, 7-byte entries) and releases finished ones."),
 (0x086C,"cmd_get_track","Reads a track number from the command ring and returns IX = its record."),
 (0x088A,"z80_main_init","Initialises registers, silences the PSG, marks the 16 voice slots (0x1861, 0x27 bytes each) free, patches the sync stubs, then falls into z80_main_loop."),
 (0x08BE,"z80_main_loop","Forever: timers, track updates (tracks_update), DAC refill, flush chip registers (chip_flush), then handles one command from the ring (dispatch at 0x91F)."),
 (0x091F,"cmd_dispatch","Command dispatcher: 0xFF marker then opcode 0-7,0xB-0xE,0x10,0x12,0x14,0x16,0x17,0x1A-0x20."),
 (0x0BB6,"song_start","A = song id: looks the song up in the song table (pointer at 0xA72) and starts its tracks in free track records."),
 (0x0C77,"song_stop","A = song id (0xFF = all): stops matching tracks and recomputes channel use (channels_refresh)."),
 (0x0CAA,"song_pause","A = song id: clears the 'playing' bit of matching tracks."),
 (0x0CD2,"channels_refresh","Recomputes which FM/PSG channels are owned by sound effects and which tracks are muted, restoring music channels."),
 (0x0DF4,"set_tempo","A = tempo: stores the tick period (word 0x885) = 218 * value >> 7."),
 (0x0E06,"envelope_start","Starts a PSG volume envelope for channel E from the envelope table (0xA6F) with parameters from the track."),
 (0x0EA1,"psg_envelope_tick","Steps the PSG envelope scripts (list at 0xE84)."),
 (0x0F2F,"psg_set_volume","A = channel: reads two bytes from the ring and sets the PSG channel volume (0xF4F table) and dirty flag."),
 (0x0F9F,"chip_flush","If the dirty flag (0xF4E) is set writes the pending YM2612 frequency/volume registers (via 0x4000/0x4001, spinning on the busy flag) and PSG tone/volume (port 0x7F11)."),
 (0x1081,"note_to_frequency","B = chip kind, C = note offset, IX = channel: converts a note number (+ transpose/detune) to a YM fnum/block (table 0x1141) or PSG divider (table 0x115B)."),
 (0x1132,"mul_a_de","HL = A * DE (shift and add)."),
 (0x11DF,"note_on","BC = note, uses the voice at 0x456: key-on for YM channels (including channel 6 / DAC mode switch) or PSG note; handles SFX priority."),
 (0x1632,"channel_setup","Marks a voice slot as used (flags, volume, note, track link)."),
 (0x1677,"sfx_stop_by_id","BC = sound id: stops a sound effect in whichever slot list holds it."),
 (0x1701,"voice_load_cmd","Command handler: reads a track and voice number and loads the FM voice (patch) via voice_load."),
 (0x1710,"voice_load","IX = track, +0xD = voice id: copies the 0x27-byte YM patch from ROM (table at 0xA6C) into the voice slot RAM (0x1861 + n*0x27)."),
 (0x1741,"voices_reload","A = voice id: reloads that patch in every track using it."),
 (0x17B9,"find_free_ym_slot","Picks a YM effect slot (priority compare)."),
 (0x181C,"find_psg_slot","Picks a PSG effect slot."),
 (0x1833,"find_slot_by_id","IX = slot list, BC = sound id: returns the slot playing it."),
]
for ea,n,c in F:
    if not ida_funcs.get_func(ea):
        idc.create_insn(ea); ida_funcs.add_func(ea)
    ida_name.set_name(ea,n,ida_name.SN_FORCE|ida_name.SN_NOCHECK)
    idc.set_cmt(ea,c,1)
V = [
 (0x1B40,"cmd_ring","64-byte command ring written by the 68000 (index byte 0x36 write, 0x37 read)"),
 (0x1B80,"track_records","16 track records of 0x20 bytes"),
 (0x1861,"voice_slots","16 FM voice slots of 0x27 bytes"),
 (0x176C,"sfx_slots_ym","7-byte sound effect entries (YM)"),
 (0x1797,"sfx_slots_psg_a","7-byte sound effect entries (PSG)"),
 (0x17AD,"sfx_slots_psg_b","7-byte sound effect entries (PSG)"),
 (0x1D80,"track_read_buffers","16 x 16-byte read-ahead buffers"),
 (0x1F00,"dac_ring","DAC sample ring buffer (256 bytes)"),
 (0x0A6C,"rom_ptr_voices","3-byte ROM pointer (set by the 68000): FM voice table"),
 (0x0A6F,"rom_ptr_envelopes","3-byte ROM pointer: PSG envelope table"),
 (0x0A72,"rom_ptr_songs","3-byte ROM pointer: song table"),
 (0x0A75,"rom_ptr_samples","3-byte ROM pointer: DAC sample table"),
]
for ea,n,c in V:
    ida_name.set_name(ea,n,ida_name.SN_FORCE|ida_name.SN_NOCHECK); idc.set_cmt(ea,c,1)
ida_auto.auto_wait(); idc.save_database(idc.get_idb_path(),0); idc.qexit(0)
