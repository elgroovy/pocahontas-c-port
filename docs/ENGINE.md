# Engine overview

How the original game works, as read from the ROM. Addresses are ROM addresses unless marked as RAM. Names are inferred from
behaviour. See also [ASSETS.md](ASSETS.md) (data formats) and [AUDIO.md](AUDIO.md) (sound).

## Conventions of the original
* 4 MB ROM, product code GM T-239036-00.
* `a5` = 0xFF8000 is a global base register: game variables are addressed `disp(a5)`. `a6` is the VDP data port.
* Interrupts run through RAM: the V-int vector points at 0xFF0000 and the H-int vector at 0xFF0008, where the game writes
  `jmp.l` instructions with the current handler.

## Boot and main loop
The boot code (0x200..0xD32) does the usual Sega initialisation and a region check, installs the V-int handler (0xED0), sets the
game state function and starts the sound driver. The main loop (0xDD0) is:

```
loop: screen_setup       display off, clear, re-initialise the VDP, heap and task lists
      state function     sets up one screen and registers its frame tasks
      frame loop         runs the tasks every frame until the state is marked done
```

A cooperative worker task (0x1E9C / 0x1EC8) runs queued jobs between frames. The port replaces it with a job queue.

## Core services
* **Heap** in work RAM (0xFF4844, 0xB000 bytes) with 16-byte block headers.
* **Frame tasks:** a priority-ordered list of callbacks, run once per frame. The object world is itself one of these tasks.
* **VRAM allocator** for tile ranges, with a cache so that assets shared by several screens or objects are uploaded once.
* **Palette manager:** reference-counted colour sets sharing the four CRAM lines, and fade tasks.
* **DMA queue** for tiles, sprite table and palette.

## Object model
* **Templates are executable.** A template in ROM starts with `jmp` to a spawn routine, so calling it creates an object. Further
  fields give the object type and the next template of a chain. Much of the level content is small routines stored next to their data.
* **Objects** are 32-byte slots from a pool. Each runs its handler and passes on to the next object of its list. A handler that
  does not pass on ends the walk.
* **Type table** (0x270FD6): per type, five routines (update, init, destroy, suspend, resume).

| type | role |
|---|---|
| 0 | base methods shared by the others |
| 1 | spawn group: an actor, containing child objects |
| 2 | child of a spawn group (script, init and controller code) |
| 3, 10 | moving surfaces (platforms) |
| 4 | camera controller |
| 5, 12 | timer and random timer |
| 6 | controller input source |
| 7 | animated sprite |
| 8 | animated sprite whose tiles are streamed from compressed blocks (large characters) |
| 9 | view region gate: runs its children only while the camera is inside a rectangle |
| 11 | dynamic collision box |

### Actors
A spawn group allocates an actor state block that all its child objects share, joins a collision group, and each frame runs its
controller code, state script and child lists. It tests its hit boxes against the hurt boxes of its target groups, and goes idle
when it is off screen. Characters are state machines built from child templates: each state has a script, an init routine and
controller code that decides which state comes next.

The port registers each routine under the ROM address of the code it replaces (`object/script.c`). A routine that has no C port is
reported once on stderr and skipped. The simpler character states follow a fixed shape, so `tools/gen_player_states.py` decodes
them from the ROM into tables (`player/player_states_data.c`). The parts it does not recognise are ported by hand.

## Scrolling and level graphics
A plane shows a window into a larger map. As the camera moves, one 8 pixel column or row is produced per 8 pixels scrolled, by
filler routines belonging to the plane's current source. In level 1, plane A is streamed from tile sources selected by the camera
region, and plane B is the parallax background chosen by a camera decision tree.

## Collision
* **Slope records** form chains of ground lines (bounding box, previous and next links, gradient). A k-d tree per level finds them
  from a position.
* **Walls and ceilings** are box lists per level.
* **Terrain segments** are moving reference frames, used by platforms and by surfaces that actors stand on.

An actor standing on a slope walks along its chain. An airborne actor is clipped against walls and ceilings and then looks for a
surface to land on.

## Game states
| ROM | screen |
|---|---|
| 0x8BBA | Sega and Funcom logos |
| 0xA9BE | title |
| 0x980C | main menu and options |
| 0xA2CE | story |
| 0x7666 | level 1 |
| 0x12A28 | password shown after a level |
| 0x12E34 | password entry |
| 0x3069E | game over |
| 0x1112 | attract demo |
| 0x21E6E, 0x21F88, 0x21FE2 | introductions of levels 2 to 4 |
| 0x7FAC | reached from the CREDITS option |

## Tools for the disassembly
The scripts in `tools/ida/` rebuild the names in an IDA database of your own ROM: `discover.py` finds code from the seeds,
`annotations.py` and `func_names.py` apply names and comments. `tools/gen_rom_map.py` turns the annotations into the generated
headers. `tools/re/` holds stand-alone decoders and analysis scripts.
