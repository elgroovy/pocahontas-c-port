# Pocahontas - portable C99 port

A reverse-engineering project: a C99 port of the Sega Mega Drive game *Pocahontas*, reconstructed from the original ROM. The game logic
and the sound driver are the original's, reproduced routine by routine. All hardware access goes through a small interface
(`src/game/hw.h`), so the core can be moved to another tile engine.

**The port covers level 1.**

**This is not a static decompilation.** It is not decompiler output, and the 68000 and Z80 machine code is not translated or
recompiled. It reproduces the original program's logic, including its quirks, as readable C written from the disassembly rather than
generated automatically. The function, variable and constant names are not from the original, which has no symbols: they are inferred
from what each piece of code does and where it is used, so some are best guesses. The address of each original routine is kept in the
comment above the matching C function. Only the data (graphics, text, tables, levels, music) comes from the ROM you supply.

**This repository contains no game data.** You need your own legally obtained ROM dump of *Pocahontas (USA)* (4 MB, SHA-256
`abc41905b5c46e9e9a2440b2b23ffcbdf3fcf8da98c1afe159bf28f9e0721587`). `tools/extract_rom.py` builds what the port needs from your ROM
into the git-ignored `gen/` folder. No graphics, sound or level data from the ROM is committed, apart from the screenshots below.

| Title screen | Level 1 |
|:---:|:---:|
| <img src="docs/images/title.png" alt="Title screen" width="440"> | <img src="docs/images/level.png" alt="Level 1" width="440"> |

*Screenshots of the port running.*

## Build and run
Windows, MSVC Build Tools 2022, Python 3, PowerShell.

1. Put your ROM in `rom\` (any file name), or set `POCAHONTAS_ROM`, or run `python tools\extract_rom.py <path to rom>`.
2. `powershell -File tools\get_sdl.ps1` downloads SDL2 into `third_party\`.
3. `tools\build_sdl.bat` (extracts the ROM data on first use), then `build\pocahontas.exe`.

Run it from the project folder: the game loads `gen\rom.bin` at run time (the ROM is too big to embed). A ROM path given as the first
argument is used instead.

Keys: arrows = d-pad, Z = A, X = B, C = C, Enter = Start, Tab = fast forward, F11 = fullscreen, Esc = quit. F12 writes the current
screen and video memory to `dumpN.ppm` and `dumpN.bin`, for bug reports. These hold game graphics, so do not commit them.

The game code itself is portable C99. Only the build scripts and the SDL front end are Windows-specific.

`tools\build_tests.bat` builds and runs the unit tests. `tools\build_render_wav.bat` builds
`render_wav.exe <sound id> <seconds> out.wav`, which renders one of the game's sounds to a WAV file.

## Source layout
| path | contents |
|---|---|
| `src/game/` | the game. All game state is in one `GameState gs` (`state.h`). `rom_map.h` names the ROM addresses the code reads |
| `src/game/core/` | main loop, frame tasks, heap and pool allocators, lists, random numbers |
| `src/game/assets/` | BHC3 decompressor and FORM loader |
| `src/game/gfx/` | palette, fades, VRAM, DMA, sprites, plane scrolling and visual effects |
| `src/game/object/` | the object system: templates, actors, animation. `types/` has one file per object type, `scripts/` the objects of the levels |
| `src/game/player/`, `meeko/` | Pocahontas and Meeko |
| `src/game/camera/`, `collision/` | camera follow, and slopes, walls and moving surfaces |
| `src/game/level/`, `states/` | level content and setup, and the screens of the game |
| `src/game/input/`, `text/` | controller input, and text and message boxes |
| `src/vdp/` | software VDP: planes, sprites, scrolling, priorities, shadow/highlight |
| `src/audio/` | port of the game's Z80 sound driver, with models of the YM2612, the SN76489 and the sample channel |
| `src/platform/` | SDL2 front end (`sdl_main.c`) |
| `tools/` | ROM extraction, code generators, `get_sdl.ps1`, build scripts, `render_wav.c`, the sound driver check (`audio_oracle/`), IDA scripts (`ida/`), analysis scripts (`re/`) |
| `tests/` | C tests of the decoder, core, graphics, objects and boot sequence |

| document | contents |
|---|---|
| [docs/ENGINE.md](docs/ENGINE.md) | how the original engine works |
| [docs/ASSETS.md](docs/ASSETS.md) | the ROM's asset formats |
| [docs/AUDIO.md](docs/AUDIO.md) | the sound driver and its port |

## Porting to another engine
`hw.h` is the only interface the game needs: VDP control and data writes (`hw_vdp_ctrl`, `hw_vdp_data`), the controller
(`hw_read_pad`), a once-per-frame hook (`hw_frame_done`), the horizontal interrupt (`hw_set_hint_handler`), the sound driver
(`hw_audio_start`, `hw_audio_send`, `hw_audio_var`) and `hw_fatal`. The sound driver and chip models in `src/audio/` render
samples through `audio_render()` (`src/audio/audio.h`).

## Scope
The port covers the start-up screens, title and menus, the story screens, level 1 with Meeko, the pause, death and game over
screens, and both password screens. It does not include levels 2 and later, the attract demo or the screen behind the CREDITS
option. Reaching one of these, including by password, only prints a message.

The sound driver produces the same YM2612 and PSG register writes as the original for all 85 sounds (see `docs/AUDIO.md`). The
sound chips themselves are approximated by simple models, not emulated exactly.

## License
The code in this repository is released under the MIT License (see `LICENSE`). The license covers the code only, not the game.

## Legal
Unofficial fan reverse-engineering project, not affiliated with or endorsed by the game's rights holders. The game's code,
graphics, music and data are their property. Apart from the two screenshots above, shown only to illustrate the project, they are
not included here and must come from a ROM you own.
