# Asset formats

Formats of the data in the ROM. All values are big-endian. No game data is reproduced here.

## 1. IFF containers: chunks and FORMs
**IFF** (Interchange File Format, "EA IFF 85") is a general container format published by Electronic Arts in 1985 and widely used
on the Amiga, for example for ILBM pictures and 8SVX sounds. AIFF is based on it, and RIFF (WAV, AVI) is a little-endian
relative. A file is a tree of **chunks**, each labelled with its type and length, so a reader can pick the chunks it knows and
skip the rest.

A chunk is:

| field | size | meaning |
|---|---|---|
| tag | 4 bytes | four ASCII characters naming the contents |
| size | u32, big-endian | length of the data, not counting these 8 bytes or the padding |
| data | size bytes | followed by one pad byte when size is odd |

A `FORM` chunk is a group: its data starts with a four-character form type, followed by nested chunks that belong together.

The game uses IFF for its graphics. A full screen is a `FORM` of the game's own type `SEGA` (`"FORM" u32 size "SEGA"`, loader
0x7A924, chunks found by tag at 0x7AA6E) containing:

| chunk | contents |
|---|---|
| `TLHD` | u16 width and u16 height in cells. Byte 8 is the first CRAM colour index for `CMAP` |
| `CMAP` | palette, Mega Drive colour words, one or more lines of 16 |
| `TILE` | nametable of width x height cells, row by row, standard VDP cell words with tile numbers counted from `BODY` |
| `BODY` | 4bpp tiles, 32 bytes each |
| `ANIM` | animation data, present in some forms only (layout unknown) |

The screen loader takes its destinations (palette, nametable position) from a key/value list. `tools/re/render_form.py` renders
a FORM to an image.

Outside FORMs there are bare chunks, among them `MAP `, `GRAB` and `BODY` triplets used for backgrounds (section 4).

## 2. BHC3 compression
Compressed assets are blocks starting with `BHC3`. Each decodes to a chunk or a FORM. `tools/extract_rom.py` finds 23 of them.
Decoder: ROM 0x747C6, `src/game/assets/bhc3.c`, `tools/re/bhc3.py`.

* Header: `'BHC3'`, u32 output length, u32 stream length, u8 (low 3 bits = literal index width w), u8 L0, a table T0 of L0 bytes
  (the frequent literals), then three code tables, each preceded by a u16 length: T1 (literal run lengths), T2 (match distances),
  T3 (match lengths). The bitstream follows.
* The bitstream is read **backwards** from its end in 32-bit longs, most significant bit first, and the output is written
  **backwards** from its end.
* Until the output is full, read one bit. `1` is a literal run of `code(T1)` bytes: if w is 7 each is 8 raw bits, otherwise a bit
  selects a w-bit index into T0 (`1`) or 8 raw bits (`0`). `0` is a match: distance `code(T2)`, length `code(T3)`.
* `code(T)` is a canonical prefix code. T is a list of 4-byte entries (bit count n, extra bit count e, u16 code). After a match of
  n bits, e more bits give the value `(1 << e) | bits`.

The engine also has an LZ decompressor (0x7B0CC), used when bit 31 of a chunk tag is set. No data in the ROM uses it and the
port does not include it.

## 3. Animations and sprites
An animation header, referenced by an animated object's template:

| offset | size | meaning |
|---|---|---|
| +0 | word | frame count |
| +2 | 4 words | bounding box (signed xmin, ymin, xmax, ymax), for culling against the camera |
| +0xA | byte | palette set slot |
| +0xC | 10 bytes x count | frame entries |

Frame entry: byte 0 holds the duration (bits 0-6, 0x7F = jump) and the horizontal flip (bit 7). The low 24 bits of the first long
point to the frame record. +4 and +6 are offsets into the hit and hurt box lists. +8 and +9 are a signed x/y offset.

Frame record:

| offset | size | meaning |
|---|---|---|
| +0 | word | number of sprite parts |
| +2 | long | ROM address of the tiles |
| +6 | word | tile data size in words |
| +8 | 4 bytes x count | sprite parts |

Sprite part: size/shape byte, tile index, signed x, signed y. **x and y are deltas** from the previous part. The first is relative
to the object position plus the frame entry's offset. Earlier parts have VDP priority over later ones. Tiles are uncompressed and
sent to VRAM by DMA straight from the ROM, except for the streamed characters (object type 8), whose tile addresses point into
decompressed BHC3 blocks.

**Palette sets** are a mask word (bit 15 = colour 0) followed by one colour word per set bit. The palette manager (0x74D12) places
a set in a CRAM line whose used colours match or are free.

## 4. Scrolling backgrounds
A 24-byte record precedes each `MAP `/`GRAB`/`BODY` triplet: pointers to the three payloads, four words, and a pointer to the end
of the triplet. The map is a two-level metatile map: `MAP ` is a grid of 16-bit entries, each an offset into the block table
`GRAB`. A block holds the nametable words of a group of 2 x 2 cells, and the map entry's flip bits are folded into them.

## 5. Level data
Each level state sets the level number, installs two ROM pointers (the slope tree, and the wall and ceiling boxes), loads a table
of 32 palette set pointers and starts its music. Objects are not placed by a table: a per-level routine (level 1: 0x5419C) spawns
them template by template.

Slope record: bounding box and mask at +0..+8, previous +0xC, next +0x10, link operations +0x14, start +0x18/+0x1A, extent
+0x1C/+0x1E, gradient (8.8) +0x20.
