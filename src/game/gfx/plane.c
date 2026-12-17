#include "gfx/plane.h"
#include "gfx/sprite.h"
#include "gfx/dma.h"
#include "game.h"

enum { VRAM_WORDS = 0x8000, VSRAM_WORDS = 40, HSCROLL_ADDR = 0xF000, REG_AUTOINC_2 = 0x8F02 };

Plane planes[PLANE_COUNT];

static const uint16_t default_regs[] = {                /* ROM 0x79684 */
    0x8004, 0x8174, 0x8700, 0x8A64, 0x8B00, 0x8C81, 0x8F02, 0x9001, 0x9100, 0x9200, 0x8600, 0x8800, 0x8900, 0x8E00, 0
};

void plane_defaults(void);
/* ROM 0x79788: layout = 5 words {sprite table, hscroll table, plane A, plane B, window} VRAM addresses; programs VDP registers 5, 0xD, 2, 4, 3. */
void plane_layout_set(const uint16_t l[5]) {
    sprite_table_set_vram_addr(l[0]);
    hw_vdp_ctrl((uint16_t)(0x8500 | ((l[0] >> 9) & 0xFF)));
    hw_vdp_ctrl((uint16_t)(0x8D00 | ((l[1] >> 10) & 0xFF)));
    planes[PLANE_A].nametable = l[2];      hw_vdp_ctrl((uint16_t)(0x8200 | ((l[2] >> 10) & 0xFF)));
    planes[PLANE_B].nametable = l[3];      hw_vdp_ctrl((uint16_t)(0x8400 | ((l[3] >> 13) & 0xFF)));
    planes[PLANE_WINDOW].nametable = l[4]; hw_vdp_ctrl((uint16_t)(0x8300 | ((l[4] >> 10) & 0xFF)));
    gs.sprite_limit = SPRITE_MAX;   /* RAM -0x524A */
    gs.snapshot_freeze = 0; gs.snapshot_pending = 1;
    dma_queue_reset(); plane_defaults(); sprite_buffer_reset();
}

/* ROM 0x79788: sets the plane layout from 5 words in ROM */
void plane_layout_set_rom(uint32_t rom_addr) {
    uint16_t l[5]; unsigned i;
    for (i = 0; i < 5; i++) l[i] = rom16(rom_addr + i * 2);
    plane_layout_set(l);
}

/* ROM 0x79642 + 0xFAE: default VDP registers and plane sizes after a layout change. */
void plane_defaults(void) {
    const uint16_t *r;
    for (r = default_regs; *r; r++) hw_vdp_ctrl(*r);
    planes[PLANE_A].width_cells = 0x40; planes[PLANE_A].height_cells = 0x20;
    planes[PLANE_B].width_cells = 0x40; planes[PLANE_B].height_cells = 0x20;
    planes[PLANE_WINDOW].width_cells = 0; planes[PLANE_WINDOW].height_cells = 0;
}

/* clears the planes' scroll state */
void plane_reset_scroll(void) {
    unsigned i;
    for (i = PLANE_A; i <= PLANE_B; i++) { planes[i].tag = 0xFFFF; planes[i].hscroll = 0; planes[i].vscroll = 0; planes[i].x = 0; planes[i].y = 0; }
}

/* ROM 0xFBE vram_clear / 0x796A2: zero all 64 KB */
void vdp_vram_clear(void) {
    unsigned i;
    hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(VDP_CMD_VRAM_W(0));
    for (i = 0; i < VRAM_WORDS; i++) hw_vdp_data(0);
}
/* ROM 0x796BE */
void vdp_vsram_clear(void) {
    unsigned i;
    hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(VDP_CMD_VSRAM_W(0));
    for (i = 0; i < VSRAM_WORDS; i++) hw_vdp_data(0);
}

/* ROM 0x104C */
void scroll_registers_update(void) {
    Plane *a = &planes[PLANE_A], *b = &planes[PLANE_B];
    unsigned i;
    if (gs.scroll_override) {                                    /* ROM 0x10E2: clear the table, VSRAM from a caller supplied block */
        hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(0x7C000002u);
        hw_vdp_data(0); hw_vdp_data(0);
        hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(VDP_CMD_VSRAM_W(0));
        for (i = 0; i < 40 && gs.scroll_override_data; i++) hw_vdp_data((uint16_t)((gs.scroll_override_data[i * 2] << 8) | gs.scroll_override_data[i * 2 + 1]));
        return;
    }
    if (gs.plane_swap != gs.plane_swap_shown) {                  /* planes exchange their nametables */
        gs.plane_swap_shown = gs.plane_swap;
        if (!gs.plane_swap) { hw_vdp_ctrl(0x8230); hw_vdp_ctrl(0x8407); }
        else                { hw_vdp_ctrl(0x8238); hw_vdp_ctrl(0x8406); }
    }
    {
        const Plane *first = gs.plane_swap ? b : a, *second = gs.plane_swap ? a : b;
        hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(0x70000003u);                          /* hscroll table (VRAM 0xF000) */
        hw_vdp_data((uint16_t)first->hscroll); hw_vdp_data((uint16_t)second->hscroll);
        hw_vdp_ctrl(REG_AUTOINC_2); hw_vdp_ctrl32(VDP_CMD_VSRAM_W(0));
        hw_vdp_data((uint16_t)first->vscroll); hw_vdp_data((uint16_t)second->vscroll);
    }
}
