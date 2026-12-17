# Audio

The game's sound is run by a Z80 program: a **YM2612 + SN76489 (PSG) music and sound effect sequencer with a sample player**. The
68000 only sends it commands. Driver image: ROM 0x72C2A-0x7448B (6241 bytes), loaded to Z80 address 0. Names are in
`tools/ida/z80_annotations.py`.

## Startup and 68000 interface
* `z80_reset` (0): `DI`, `IM 1`, `SP = 0x1B20`, `JP 0x88A`. The driver polls. The IM 1 handler at 0x38 only stores SP.
* After boot the 68000 sends command **0x0B** with four 24-bit little-endian ROM pointers (`audio_init`): **voice table 0xB3AAB -> Z80 0xA6C, envelope table 0xB3A68 -> 0xA6F, song table 0xB4DD5 -> 0xA72, DAC sample table 0x7B528 -> 0xA75.**
* Ring: 64 bytes at 0x1B40. The 68000 writes the index at 0x36 (0xA00036), the Z80 keeps its read index at 0x37. Every command is `0xFF` marker, opcode, arguments (read with `cmd_ring_read`, which spins while empty).
* Main loop (`z80_main_loop`, 0x8BE): software timers. At each tick it runs `psg_envelope_update` (0x66) / `sfx_slot_tick` / `tracks_update`. It then runs `dac_refill` and `chip_flush` (which writes the dirty YM/PSG registers), and takes one command from the ring.

## Commands (`cmd_dispatch`, 0x91F)
| op | handler action |
|---|---|
| 0x00 | `song_start`-style: track number + voice id, loads a voice into a slot (voice_load) |
| 0x01 | b, c: stop a sound-effect slot by id (`sfx_stop_by_id`) |
| 0x02 | `voice_load_cmd` (track, voice number) |
| 0x03 | voices_reload(a) |
| 0x04 | psg_set_volume(a) |
| 0x05 | set tempo-like param (byte 0x15A8 master volume offset) |
| 0x06 | track volume: track, value (calls envelope_start) |
| 0x07 | track flag 6 (mute) on/off |
| 0x0B | load the four ROM pointers (see above) |
| 0x0C | clear 'playing' bit of all tracks and refresh channels |
| 0x0D | pause all non-protected tracks (flag 4) |
| 0x0E | track flag 7 on/off (0x0E with one byte also used by the 68000 as 'play sfx id') |
| 0x10 | `audio_play` id: start song/effect (song_start) |
| 0x12 | song_stop(a) |
| 0x14 | per-track flag (bit1 solo?) |
| 0x16 | stop everything (all tracks cleared, channels refreshed) |
| 0x17 | song pause/resume by id |
| 0x1A/0x1B | write a byte into the driver variable area at 0x1B22+n |
| 0x1C/0x1D | set/clear flag 5 (protected) on a track |
| 0x1E | channel volume offset (+0x1E in the track) |
| 0x1F | per-track +0x1E value |
| 0x20 | master volume byte (0x15A8) |
The 68000-side senders are named `audio_cmd_opNN` (0x74640-0x747BC). The high-level ones are `audio_play` (op 0x10), `audio_play_track`, `audio_send_op16` (stop all, called at every screen change).

## Song data
* Song table (ROM 0xB4DD5): 85 u16 little-endian offsets (first = 0xAA = 85 entries * 2). Each points to a **song record**: byte `n` = number of tracks, then `n` 24-bit offsets (relative to the table base) of the track streams. `song_start` allocates one of 16 track records per stream (record 0x20 bytes at 0x1B80 + 0x20*n: +3..+5 stream pointer (24-bit ROM), +6 flags, +7/+8 delay counter, +9/+A and +B/+C duration/gate values, +0xD voice/song id, +0xE song id, +0xF stream index, +0x10.. loop stack (3 bytes per level), +0x1C volume, +0x1D instrument, +0x1E volume offset).
* Voice table (0xB3AAB): u16 offset per voice. Each voice is **0x27 bytes** (YM2612 patch: algorithm/feedback, then 4 operators x (DT/MUL, TL, RS/AR, AM/D1R, D2R, SL/RR, SSG-EG), copied into voice slots at 0x1861). 
* Envelope table (0xB3A68): u16 offset per envelope. Entries are PSG volume envelope scripts (0x20 bytes copied to 0x1E00+).
* DAC sample table (0x7B528): 12-byte entries (flags/rate byte, 24-bit ROM start, length...) streamed by `dac_refill` through a 256-byte ring at 0x1F00 (the 68000 has a separate speech streamer that feeds the same ring).

## Sequence bytecode (track_exec_event, 0x50E)
* Bytes with bit 7 set are **duration prefixes**: 0xC0-prefixed -> set the step length (+9/+A), 0x80-prefixed -> set the gate length (+B/+C). Each is a 6-bit-per-byte number read by `track_read_duration`, repeated until a byte < 0x80.
* 0x00-0x5F: note (0x5F max). Plays it on the track's channel (`note_on`), then the step length becomes the delay.
* 0x60-0x72 control commands (jump chain at 0x537): 0x60 stop track. 0x61 select voice. 0x62 voice volume. 0x63 no-op/continue. 0x64 begin loop (push level counter + address). 0x65 end of loop iteration (count 0x7F = forever). 0x66 tempo. 0x67 write a variable (0x1B22+n). 0x68 modulation/detune set (conditional skip family: 0x69..0x6C test variables with compare operators: ==, <, <=, >, >=, !=). 0x6D set bit 3 (SFX). 0x6E, 0x6F, 0x70 relative jumps. 0x71 variable compare + jump. 0x72 multi-command (voice/volume/tempo/ master subcommands 0..5). For exact operand layouts see `src/audio/audio_driver.c`.
* Chip output: YM2612 via ports 0x4000/0x4001 (part 1) and 0x4002/0x4003 (part 2) with busy-wait on bit 7. PSG via 0x7F11. ROM bank register at 0x6000.

## The port
| part | file |
|---|---|
| Z80 driver, routine by routine (keeps the driver's 8 KB RAM) | `src/audio/audio_driver.c` |
| YM2612, SN76489 and sample channel models (register level) | `src/audio/audio_synth.c` |
| 60 Hz interrupt, sample clock, resampling | `src/audio/audio.c` |
| 68000 sound routines (ROM 0x72AD2..0x747BC) | `src/game/audio_ctl.c` |

**Verification.** `tools/audio_oracle/audio_oracle.c` runs the original driver from the ROM in a small Z80 interpreter next to the
C port and compares every YM2612 and PSG write: all 85 sounds and 200 runs of random overlapping commands match. The sample feeder
is not covered, and the chip models have not been compared with a reference. `tools/render_wav.c` writes any sound to a WAV file.

**Quirk kept.** ROM 0x72AFE sends command 0x0E with one of its two bytes. The driver waits until the next command arrives.

**Not modelled:** chip timers, DAC ladder distortion and the console's output filter. LFO pitch depth is computed from cents.

**Left out:** the speech streamer (0xF5A8..0xFD92) and ambient sound by camera region (0x32648). Nothing in the ROM starts either.
