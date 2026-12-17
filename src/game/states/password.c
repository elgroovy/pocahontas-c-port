/* The two password screens. Both spell progress as one of nine pictures and five characters.
 * Reveal (ROM 0x12A28..0x12EE4): Meeko shows the code when a level ends with 12 or more of his collectibles.
 * Entry (ROM 0x12E34..0x1417A, main menu PASSWORD): pick a picture, then five characters; a right code restores the progress and starts
 * the level, a few other codes are cheats. */
#include "states/states.h"
#include "core/frame_task.h"
#include "core/heap.h"
#include "object/world.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "assets/form.h"
#include "assets/bhc3.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/fade.h"
#include "gfx/vram.h"
#include "input/pad.h"
#include "text/text.h"
#include "audio_ctl.h"
#include "game.h"
#include <string.h>

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_TILES_BLOCK = 0x1BEA4, ROM_FRONT_BLOCK = 0x1F540, ROM_BACK_PICTURE = 0x19C70, ROM_PICTURE_TABLE = 0x130E0, ROM_TEXT_COLOURS = 0x267212,
    ROM_LETTER_TABLES = 0x13950, ROM_LAST_LETTERS = 0x139C0, LETTER_CHOICES = 28, PICTURE_CHOICES = 9, CODE_LETTERS = 4,
    PICTURE_ENTRY_BYTES = 14, PICTURE_COLUMN = 0x12, PICTURE_ROW = 8, PICTURE_ATTR = 0x6000, CODE_COLUMN = 0x16, CODE_ROW = 9,
    TEXT_COLOUR_FIRST = 49, TEXT_COLOUR_COUNT = 15, FADE_ALL = 0x40, TRACK_BONUS = 8, RESERVED_BYTES = 0x800,
    ANIMATION_FRAMES = 0x14, ANIMATION_WAIT = 6, ANIMATION_PRIORITY = 0xE000, PRIORITY = 0x1F4, FLAG_BIT_CODE_VARIANT = 1 << 2
};

typedef struct AnimationTask { FrameTask base; uint16_t frame; } AnimationTask;
typedef struct BonusTask { FrameTask base; uint16_t font; uint8_t step, picture; char code[6]; } BonusTask;
typedef enum { STEP_SETUP, STEP_FADE_IN, STEP_WAIT, STEP_LEAVE } BonusStep;

static uint8_t *front_form;          /* the decompressed front picture stays in RAM: its ANIM chunk is played from it */
static const uint8_t *front_animation;

/* ROM 0x136B4: packs the progress into one number with a checksum and spells it as a picture and five characters */
static uint8_t password_build(char code[6]) {
    uint32_t value, part, sum = 0;
    uint8_t earned = (uint8_t)(gs.password_level - 1), glides = gs.glide_charges, picture;
    int bit, i;
    value = earned > 2 ? 2u : earned;
    value += (glides > 3 ? 3u : glides) * 3u;
    part = gs.timer_minutes_elapsed / 5u;
    value += (part > 0x11F ? 0x11Fu : part) * 0xCu;
    /* The original reads the lives through a0 instead of a5 here (-$6D22(a0), RAM 0xFFA588) and clamps what it finds minus one to 4, so
     * every value except 1..4 gives 4. */
    value += 4u * 0xD80u;
    value += (uint32_t)(gs.collected_pieces & 0x1F) * 0x4380u;
    if (gs.player_flags & FLAG_BIT_CODE_VARIANT) value += 0x87000u;
    for (bit = 31; bit >= 0; bit--) if (value & (1u << bit)) sum = (uint8_t)(sum + (uint32_t)bit);
    value += sum * 0xE000u + ((uint32_t)(uint16_t)(sum * 0x10u) << 16);
    picture = (uint8_t)(value % PICTURE_CHOICES); value /= PICTURE_CHOICES;
    for (i = 0; i < CODE_LETTERS; i++) {
        code[i] = (char)rom8(ROM_LETTER_TABLES + (uint32_t)i * LETTER_CHOICES + value % LETTER_CHOICES);
        value /= LETTER_CHOICES;
    }
    code[CODE_LETTERS] = (char)rom8(ROM_LAST_LETTERS + (uint16_t)value);
    code[CODE_LETTERS + 1] = 0;
    return picture;
}

/* ROM 0x13482 (load half): the tiles of one of the nine pictures into VRAM */
static uint16_t picture_load(unsigned picture) {
    uint32_t entry = ROM_PICTURE_TABLE + picture * PICTURE_ENTRY_BYTES, art = rom32(entry);
    uint16_t bytes = (uint16_t)(rom16(entry + 8) * rom16(entry + 10) * 32); unsigned i;
    int32_t at = vram_block_alloc(bytes);
    if (at == VRAM_NONE) return 0;
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(at));
    for (i = 0; i < bytes / 2u; i++) hw_vdp_data(rom16(art + i * 2));
    return (uint16_t)at;
}
/* ROM 0x135AC: a loaded block of tiles written to the plane column by column */
static void picture_place(const Plane *plane, unsigned column, unsigned row, unsigned width, unsigned height, uint16_t at, uint16_t attr) {
    uint16_t tile = (uint16_t)((at >> 5) | attr); unsigned x, y;
    for (x = 0; x < width; x++) {
        hw_vdp_ctrl(0x8F80);
        hw_vdp_ctrl32(VDP_CMD_VRAM_W((uint16_t)(plane->nametable + row * 2u * plane->width_cells + (column + x) * 2u)));
        for (y = 0; y < height; y++) hw_vdp_data(tile++);
    }
    hw_vdp_ctrl(0x8F02);
}

/* ROM 0x12DAA: the next frame of the front picture's animation every few frames */
static void animation_task(FrameTask *task) {
    AnimationTask *t = (AnimationTask *)task;
    if (task->timer) return;
    task->timer = ANIMATION_WAIT;
    t->frame = (uint16_t)(t->frame + 1 < ANIMATION_FRAMES ? t->frame + 1 : 0);
    if (front_animation) form_anim_draw_frame(front_animation, t->frame, &planes[PLANE_A]);
}

/* ROM 0x12B6E..0x12D7A */
static void bonus_task(FrameTask *task) {
    BonusTask *t = (BonusTask *)task;
    switch ((BonusStep)t->step) {
    case STEP_SETUP: {                                                                       /* ROM 0x12B6E */
        uint32_t entry = ROM_PICTURE_TABLE + (uint32_t)t->picture * PICTURE_ENTRY_BYTES; unsigned i;
        t->font = form_body_load(g_rom + TEXT_FONT_BODY_ROM);
        vram_block_alloc(RESERVED_BYTES);                                                    /* the original never uses the block */
        picture_place(&planes[PLANE_A], PICTURE_COLUMN, PICTURE_ROW, rom16(entry + 8), rom16(entry + 10), picture_load(t->picture), PICTURE_ATTR);
        text_draw_string(&planes[PLANE_A], CODE_COLUMN, CODE_ROW, t->code, t->font, PICTURE_ATTR);
        for (i = 0; i < TEXT_COLOUR_COUNT; i++) palette_shadow[TEXT_COLOUR_FIRST + i] = rom16(ROM_TEXT_COLOURS + i * 2);
        fade_start(FADE_IN_FROM_BLACK, 0, 0, FADE_ALL, 1);
        t->step = STEP_FADE_IN;
        break;
    }
    case STEP_FADE_IN:                                                                       /* ROM 0x12D28 */
        if (fade_finished(FADE_IN_FROM_BLACK)) t->step = STEP_WAIT;
        break;
    case STEP_WAIT:                                                                          /* ROM 0x12D38 */
        if (!(pad[0].pressed & (PAD_A | PAD_START))) break;
        fade_to_black();
        t->step = STEP_LEAVE;
        break;
    case STEP_LEAVE:                                                                         /* ROM 0x12D52 */
        if (!fade_finished(FADE_TO_BLACK)) break;
        vram_block_free(t->font);
        front_animation = NULL; heap_free(front_form); front_form = NULL;                    /* C only: the ROM resets its heap */
        if (gs.continuation_fn) state_request(gs.continuation_fn);
        break;
    }
}

/* a BHC3 block of the ROM, decompressed to the heap */
static uint8_t *block_unpack(uint32_t rom_offset) {
    size_t length = rom32(rom_offset + 4); uint8_t *buffer = heap_alloc(length);
    if (buffer && !bhc3_decompress(g_rom, g_rom_len, rom_offset, buffer, length)) { heap_free(buffer); return NULL; }
    return buffer;
}

/* ROM 0x12A28 */
void state_meeko_bonus(void) {
    BonusTask *t; FormTargets targets; uint8_t *tiles; char code[6]; uint8_t picture;
    audio_stop_all();
    gs.music_track = TRACK_BONUS;
    audio_track_play(TRACK_BONUS);
    memset(palette_shadow, 0, 64 * sizeof palette_shadow[0]);
    picture = password_build(code);
    tiles = block_unpack(ROM_TILES_BLOCK);                                                   /* the tiles of the front picture */
    if (tiles) { planes[PLANE_A].tag = form_body_load(tiles); heap_free(tiles); }
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    front_form = block_unpack(ROM_FRONT_BLOCK);
    if (front_form) {
        form_load(front_form, &targets, &planes[PLANE_A], NULL);
        front_animation = form_find_chunk(front_form, "ANIM", NULL);
    }
    form_load(g_rom + ROM_BACK_PICTURE, &targets, &planes[PLANE_B], NULL);
    frame_task_register(sizeof(AnimationTask), ANIMATION_PRIORITY, animation_task);
    world_init(0);
    t = (BonusTask *)frame_task_register(sizeof *t, PRIORITY, bonus_task);
    if (!t) return;
    t->picture = picture;
    memcpy(t->code, code, sizeof code);
}

/* ======== entering a password ======== */
enum {
    ROM_ENTRY_PALETTE_TABLE = 0x267166, ROM_ENTRY_COLOURS = 0x267250, ROM_ENTRY_PICTURE = 0x14212,
    ROM_HELP_ROW_1 = 0x1BE46, ROM_HELP_ROW_2 = 0x1BE62, ROM_TEXT_WRONG = 0x1BE7E,
    ROM_LETTERS = 0x13E86, ROM_PICTURE_NAV = 0x13FDC, ROM_PICTURE_CELLS = 0x14000, ROM_LETTER_NAV = 0x1408A, ROM_LETTER_CELLS = 0x14102,
    ROM_CHEATS = 0x1417A, CHEAT_BYTES = 10, CODE_BYTES = 6, CHEAT_SOUND_OPCODE = 7,
    TPL_CHARACTER_A_GROUP = 0x13AA6, TPL_CHARACTER_B_GROUP = 0x13ABE, TPL_CURSOR_GROUP = 0x13AD6,
    TPL_CHARACTER_A_SPRITE = 0x13B42, TPL_CHARACTER_B_SPRITE = 0x13BAA,
    TPL_PICK_PICTURE = 0x13C30, TPL_PICK_LETTER = 0x13CA4, TPL_DONE = 0x13D46, TPL_QUIT = 0x13D96,
    TPL_SPARKLE_PICTURE = 0x13C7E, TPL_SPARKLE_LETTER = 0x13D22, TPL_SPARKLE_DONE = 0x13D80, TPL_SPARKLE_QUIT = 0x13DD0,
    PICTURE_NAV_BYTES = 9, LETTER_NAV_BYTES = 30, CELL_END = 28, CELL_DELETE = 29, CELL_QUIT = 30,
    PICTURE_WIDTH = 4, TYPED_PICTURE_COLUMN = 0xD, TYPED_PICTURE_ROW = 0xF, TYPED_LETTER_COLUMN = 0xE, TYPED_LETTER_ROW = 0x10,
    TYPED_TEXT_COLUMN = 0x12, TYPED_LETTERS_MAX = 9, BUTTONS_ABC = PAD_A | PAD_B | PAD_C, BUTTONS_ANY = 0xF0,
    HELP_COLUMN = 7, HELP_ROW_1 = 9, HELP_ROW_2 = 0xC, WRONG_COLUMN = 0xB, WRONG_ROW = 0xB
};

typedef struct EntryTask { FrameTask base; uint16_t font, pictures[PICTURE_CHOICES]; uint8_t step, destination; } EntryTask;
typedef enum { ENTRY_SETUP, ENTRY_FADE_IN, ENTRY_TYPING, ENTRY_CHECK, ENTRY_ACCEPTED, ENTRY_SHOW_WRONG, ENTRY_WAIT_WRONG, ENTRY_QUIT, ENTRY_QUITTING } EntryStep;

static EntryTask *entry_task_current;   /* RAM -0x6D80 */
static int entry_request;               /* first word of the task data: 1 = END chosen, -1 = leave */
static unsigned cursor_cell;            /* -0x6D7C / 4 */
static unsigned typed_columns;          /* -0x6D7A: 4 for the picture, 1 for every character */
static unsigned typed_count;            /* -0x6D78: the write position in gs.password_code */

/* ROM 0x1391C: position of a character in its table; the original searches on without a limit */
static uint32_t letter_index(uint32_t table, uint8_t c) {
    uint32_t i = 0;
    while (i < 0xFFFF && rom8(table + i) != c) i++;
    return i;
}

/* ROM 0x1381C: the code back into a number; when the checksum fits, restores the progress and returns non-zero */
static int password_apply(const uint8_t code[CODE_BYTES]) {
    uint32_t value, checksum, sum = 0; int i, bit;
    value = letter_index(ROM_LAST_LETTERS, code[5]);
    for (i = CODE_LETTERS - 1; i >= 0; i--)
        value = value * LETTER_CHOICES + letter_index(ROM_LETTER_TABLES + (uint32_t)i * LETTER_CHOICES, code[1 + i]);
    value = value * PICTURE_CHOICES + code[0];
    checksum = value / 0x10E000u; value %= 0x10E000u;
    for (bit = 31; bit >= 0; bit--) if (value & (1u << bit)) sum = (uint8_t)(sum + (uint32_t)bit);
    if ((uint16_t)sum != (uint16_t)checksum) return 0;
    gs.player_flags &= ~(uint32_t)FLAG_BIT_CODE_VARIANT;
    if (value >= 0x87000u) { value -= 0x87000u; gs.player_flags |= FLAG_BIT_CODE_VARIANT; }
    gs.collected_pieces = (uint16_t)(value / 0x4380u); value %= 0x4380u;
    gs.lives = (uint16_t)(value / 0xD80u + 1); value %= 0xD80u;
    gs.timer_minutes_elapsed = (uint16_t)(value / 0xCu * 5u); value %= 0xCu;
    gs.glide_charges = (uint8_t)(value / 3u);
    gs.password_level = (uint8_t)(value % 3u + 1);
    return 1;
}

/* ROM 0x13276..0x133CC: codes that are not passwords but switch something on */
static void cheat_run(const uint8_t code[CODE_BYTES]) {
    uint32_t entry; unsigned i;
    for (entry = ROM_CHEATS; rom8(entry) != 0xFF; entry += CHEAT_BYTES) {
        uint32_t routine;
        for (i = 0; i < CODE_BYTES; i++) if (rom8(entry + i) != code[i]) break;
        if (i != CODE_BYTES) continue;
        routine = rom32(entry + CODE_BYTES);
        if (routine == 0x13270) gs.death_zones_off = 0xFF;
        else if (routine == 0x133AE) {                       /* every picture piece */
            gs.collected_pieces = 0x1F;
            state_request(state_all_pieces_cheat);
        } else if (gs.sfx_enabled) audio_effect_play(rom8(routine + CHEAT_SOUND_OPCODE));   /* the others each play one sound */
        return;
    }
}

static void plane_cells_clear(const Plane *plane, unsigned column, unsigned row, unsigned width, unsigned height) {   /* ROM 0x135F8 */
    unsigned x, y;
    hw_vdp_ctrl(0x8F02);
    for (y = 0; y < height; y++) {
        hw_vdp_ctrl32(VDP_CMD_VRAM_W((uint16_t)(plane->nametable + (row + y) * 2u * plane->width_cells + column * 2u)));
        for (x = 0; x < width; x++) hw_vdp_data(0);
    }
}

/* ---- the cursor (group 0x13AD6) and the two figures (groups 0x13AA6, 0x13ABE) ---- */
static void nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }  /* ROM 0x13B16, 0x13B7E, 0x13BE6, 0x13D5E, 0x13D94, 0x13DAE, 0x13DE4 */
static void change_template(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

static void figure_a_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x13B18 */
    (void)link; o->character_id = 1; o->state_id = 0; o->cull_flags = OWNER_CULL_NEVER;
    container_spawn_in_list_a(self, TPL_CHARACTER_A_SPRITE, o);
}
static void figure_b_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x13B80 */
    (void)link; o->character_id = 2; o->state_id = 0; o->cull_flags = OWNER_CULL_NEVER;
    container_spawn_in_list_a(self, TPL_CHARACTER_B_SPRITE, o);
}
static void cursor_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x13BE8 */
    (void)self; (void)link;
    o->character_id = 5; o->cull_flags = OWNER_CULL_NEVER; o->work_0 = o->work_1 = 0;
    o->x &= 0xFFFF; o->y &= 0xFFFF;
}
static void cursor_state(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x13C06: eases to the cell */
    (void)self; (void)link;
    o->x -= (int32_t)((uint32_t)o->x - ((uint32_t)o->work_0 << 16)) >> 3;
    o->y -= (int32_t)((uint32_t)o->y - ((uint32_t)o->work_1 << 16)) >> 3;
}

/* ROM 0x13F84 / 0x14024: the direction pad moves the cursor over a grid; the tables give the next cell per direction */
static void cursor_move(OwnerState *o, uint32_t left, uint32_t right, uint32_t up, uint32_t down, uint32_t cells) {
    unsigned held = pad[0].repeat >> 8;
    if (held & 2) cursor_cell = rom8(down + cursor_cell);
    else if (held & 1) cursor_cell = rom8(up + cursor_cell);
    else if (held & 4) cursor_cell = rom8(left + cursor_cell);
    else if (held & 8) cursor_cell = rom8(right + cursor_cell);
    o->work_0 = rom16(cells + cursor_cell * 4); o->work_1 = rom16(cells + cursor_cell * 4 + 2);
}

/* the pressed buttons become the event bits the controllers test (ROM 0x13DE6) */
static void buttons_to_events(OwnerState *o) { o->events = (uint32_t)(pad[0].pressed & 0xFF); }

/* ---- choosing the picture ---- */
static void pick_picture_ctrl(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x13C48 */
    (void)link; if (o->events & BUTTONS_ABC) change_template(self, o, TPL_PICK_LETTER);
}
static void pick_picture_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x13C62 */
    (void)link; cursor_cell = 0; container_spawn_in_list_a(self, TPL_SPARKLE_PICTURE, o);
}
static void pick_picture_state(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x13C92, 0x13ECC */
    (void)self; (void)link;
    buttons_to_events(o);
    cursor_move(o, ROM_PICTURE_NAV, ROM_PICTURE_NAV + PICTURE_NAV_BYTES, ROM_PICTURE_NAV + 2 * PICTURE_NAV_BYTES,
                ROM_PICTURE_NAV + 3 * PICTURE_NAV_BYTES, ROM_PICTURE_CELLS);
    if (!(pad[0].pressed & BUTTONS_ABC) || !entry_task_current) return;
    gs.password_code[typed_count++] = (uint8_t)cursor_cell; gs.password_code[typed_count] = 0;
    picture_place(&planes[PLANE_A], typed_columns + TYPED_PICTURE_COLUMN, TYPED_PICTURE_ROW, PICTURE_WIDTH, PICTURE_WIDTH,
                  entry_task_current->pictures[cursor_cell], gs.hud_palette);
    typed_columns += PICTURE_WIDTH;
}

/* ---- typing the characters ---- */
static void pick_letter_ctrl(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x13CBC */
    (void)link;
    if (o->events & EV(0, 0)) change_template(self, o, TPL_PICK_PICTURE);
    else if (o->events & EV(0, 1)) change_template(self, o, TPL_DONE);
    else if (o->events & EV(0, 2)) change_template(self, o, TPL_QUIT);
}
static void pick_letter_init(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x13D06 */
    (void)link; cursor_cell = 0; container_spawn_in_list_a(self, TPL_SPARKLE_LETTER, o);
}
/* ROM 0x13DF6: a button on the letter grid */
static void letter_press(OwnerState *o) {
    char spaced[TYPED_LETTERS_MAX * 2 + 1]; unsigned i;
    if (!(pad[0].pressed & BUTTONS_ABC)) return;
    if (cursor_cell == CELL_END) { o->events |= EV(0, 1); return; }
    if (cursor_cell == CELL_QUIT) { o->events |= EV(0, 2); return; }
    if (cursor_cell == CELL_DELETE) {
        if (typed_columns == PICTURE_WIDTH) {                /* only the picture left (ROM 0x13F18): back to the pictures */
            typed_columns = 0; gs.password_code[--typed_count] = 0;
            plane_cells_clear(&planes[PLANE_A], TYPED_PICTURE_COLUMN, TYPED_PICTURE_ROW, PICTURE_WIDTH, PICTURE_WIDTH);
            o->events |= EV(0, 0);
        } else {                                             /* ROM 0x13F4C */
            typed_columns--; gs.password_code[--typed_count] = 0;
            plane_cells_clear(&planes[PLANE_A], (typed_columns - 2) * 2 + TYPED_LETTER_COLUMN, TYPED_LETTER_ROW, 1, 2);
        }
        return;
    }
    if (typed_columns == TYPED_LETTERS_MAX || !entry_task_current) return;
    gs.password_code[typed_count++] = rom8(ROM_LETTERS + cursor_cell); gs.password_code[typed_count] = 0;
    for (i = 0; i < TYPED_LETTERS_MAX && gs.password_code[1 + i]; i++) { spaced[i * 2] = (char)gs.password_code[1 + i]; spaced[i * 2 + 1] = ' '; }
    spaced[i * 2] = 0;
    text_draw_string(&planes[PLANE_A], TYPED_TEXT_COLUMN, TYPED_LETTER_ROW, spaced, entry_task_current->font, gs.hud_palette);
    typed_columns++;
}
static void pick_letter_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x13D36 */
    (void)self; (void)link;
    buttons_to_events(o);
    cursor_move(o, ROM_LETTER_NAV, ROM_LETTER_NAV + LETTER_NAV_BYTES, ROM_LETTER_NAV + 2 * LETTER_NAV_BYTES,
                ROM_LETTER_NAV + 3 * LETTER_NAV_BYTES, ROM_LETTER_CELLS);
    letter_press(o);
}

static void done_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x13D60 */
    (void)link; entry_request = 1; container_spawn_in_list_a(self, TPL_SPARKLE_DONE, o);
}
static void quit_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x13DB0 */
    (void)link; entry_request = -1; container_spawn_in_list_a(self, TPL_SPARKLE_QUIT, o);
}

void objscripts_register_password(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x13B16, nothing }, { 0x13B18, figure_a_init }, { 0x13B7E, nothing }, { 0x13B80, figure_b_init },
        { 0x13BE6, nothing }, { 0x13BE8, cursor_init }, { 0x13C06, cursor_state },
        { 0x13C48, pick_picture_ctrl }, { 0x13C62, pick_picture_init }, { 0x13C92, pick_picture_state },
        { 0x13CBC, pick_letter_ctrl }, { 0x13D06, pick_letter_init }, { 0x13D36, pick_letter_state },
        { 0x13D5E, nothing }, { 0x13D60, done_init }, { 0x13D94, nothing },
        { 0x13DAE, nothing }, { 0x13DB0, quit_init }, { 0x13DE4, nothing },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}

/* ROM 0x12D7C: the state of the level a right code stands for */
static void password_start_level(void) {
    static const GameStateFn level_states[] = { state_startup, state_level2_intro, state_level3_intro, state_level4_intro };
    gs.checkpoint_id = 0xFF; gs.checkpoint_level = 0xFF;
    state_request(level_states[gs.password_level & 3]);
}

/* ROM 0x12EF0..0x13400 */
static void entry_task(FrameTask *task) {
    EntryTask *t = (EntryTask *)task; unsigned i;
    if (t->step == ENTRY_TYPING && (pad[0].pressed & PAD_START)) t->step = ENTRY_QUIT;            /* ROM 0x13162 */
    switch ((EntryStep)t->step) {
    case ENTRY_SETUP:                                                                        /* ROM 0x12EF0 */
        world_spawn(TPL_CHARACTER_A_GROUP); world_spawn(TPL_CHARACTER_B_GROUP); world_spawn(TPL_CURSOR_GROUP);
        for (i = 0; i < PICTURE_CHOICES; i++) {
            uint32_t entry = ROM_PICTURE_TABLE + i * PICTURE_ENTRY_BYTES;
            t->pictures[i] = picture_load(i);
            picture_place(&planes[PLANE_A], rom16(entry + 4), rom16(entry + 6), rom16(entry + 8), rom16(entry + 10), t->pictures[i],
                          (uint16_t)(rom16(entry + 12) | gs.hud_palette));
        }
        t->font = form_body_load(g_rom + TEXT_FONT_BODY_ROM);
        text_draw_string(&planes[PLANE_A], HELP_COLUMN, HELP_ROW_1, (const char *)(g_rom + ROM_HELP_ROW_1), t->font, gs.hud_palette);
        text_draw_string(&planes[PLANE_A], HELP_COLUMN, HELP_ROW_2, (const char *)(g_rom + ROM_HELP_ROW_2), t->font, gs.hud_palette);
        fade_start(FADE_IN_FROM_BLACK, 0, 0, FADE_ALL, 1);
        t->step = ENTRY_FADE_IN;
        break;
    case ENTRY_FADE_IN:                                                                      /* ROM 0x130A0 */
        if (fade_finished(FADE_IN_FROM_BLACK)) t->step = ENTRY_TYPING;
        break;
    case ENTRY_TYPING:
        if (entry_request < 0) t->step = ENTRY_QUIT;
        else if (entry_request > 0) t->step = ENTRY_CHECK;
        break;
    case ENTRY_CHECK:                                                                        /* ROM 0x13200 */
        if (password_apply(gs.password_code)) { fade_to_black(); t->step = ENTRY_ACCEPTED; break; }
        cheat_run(gs.password_code);                                                         /* ROM 0x133CE */
        t->step = ENTRY_SHOW_WRONG;
        break;
    case ENTRY_ACCEPTED:                                                                     /* ROM 0x1321E */
        if (!fade_finished(FADE_TO_BLACK)) break;
        entry_task_current = NULL;
        password_start_level();
        frame_task_unregister(task);
        break;
    case ENTRY_SHOW_WRONG:                                                                   /* ROM 0x131BC */
        plane_cells_clear(&planes[PLANE_A], 0, 0, planes[PLANE_A].width_cells, planes[PLANE_A].height_cells);
        text_draw_string(&planes[PLANE_A], WRONG_COLUMN, WRONG_ROW, (const char *)(g_rom + ROM_TEXT_WRONG), t->font, gs.hud_palette);
        t->step = ENTRY_WAIT_WRONG;
        break;
    case ENTRY_WAIT_WRONG:                                                                   /* ROM 0x131F0 */
        if (pad[0].pressed & BUTTONS_ANY) t->step = ENTRY_QUIT;
        break;
    case ENTRY_QUIT:                                                                         /* ROM 0x13188 */
        fade_to_black();
        t->step = ENTRY_QUITTING;
        break;
    case ENTRY_QUITTING:
        if (!fade_finished(FADE_TO_BLACK)) break;
        for (i = 0; i < PICTURE_CHOICES; i++) vram_block_free(t->pictures[i]);
        vram_block_free(t->font);
        entry_task_current = NULL;
        state_request(state_main_menu_options);
        break;
    }
}

/* ROM 0x12E34 */
void state_password(void) {
    FormTargets targets; unsigned line, i;
    world_init(0);
    palette_mgr_init(ROM_ENTRY_PALETTE_TABLE, 0);
    for (line = 0; line < 4; line++) for (i = 0; i < 16; i++) palette_shadow[line * 16 + i] = rom16(ROM_ENTRY_COLOURS + i * 2);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    form_load(g_rom + ROM_ENTRY_PICTURE, &targets, &planes[PLANE_B], NULL);
    entry_request = 0; cursor_cell = 0; typed_columns = 0; typed_count = 0;
    memset(gs.password_code, 0, 4);
    entry_task_current = (EntryTask *)frame_task_register(sizeof(EntryTask), PRIORITY, entry_task);
}
