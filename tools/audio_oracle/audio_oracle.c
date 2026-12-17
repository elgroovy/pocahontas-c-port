/* Test tool: runs the original Z80 sound driver from the ROM in a small Z80 interpreter next to the C port (src/audio/audio_driver.c), feeds both
 * the same commands and vblanks and compares every YM2612 and PSG write. The DAC feeder is left out on both sides: the interpreter ignores the
 * driver's patches of 0x2B7, so the sample ring is never played.
 * usage: audio_oracle gen/rom.bin [vblanks per song] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/audio/audio_driver.h"

static uint8_t *rom; static size_t rom_len;

/* ---- write logs ---- */
typedef struct Log { uint32_t *v; size_t n, cap; } Log;
static Log log_z80, log_c;
static void add(Log *l, uint32_t v) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4096; l->v = realloc(l->v, l->cap * sizeof *l->v); }
    l->v[l->n++] = v;
}
static void c_ym(void *ctx, int part, uint8_t reg, uint8_t value) { (void)ctx; add(&log_c, ((uint32_t)part << 16) | ((uint32_t)reg << 8) | value); }
static void c_psg(void *ctx, uint8_t value) { (void)ctx; add(&log_c, 0x20000u | value); }

/* ---- Z80 ---- */
static uint8_t  mem[0x2000];
static uint8_t  A, F, B, C, D, E, H, L, A2, F2, B2, C2, D2, E2, H2, L2;
static uint16_t IX, IY, SP, PC;
static uint32_t bank; static int bank_bit;
static uint8_t  ym_addr[2];
static int      failed;

static uint8_t rd(uint16_t a) {
    if (a < 0x4000) return mem[a & 0x1FFF];
    if (a < 0x6000) return 0x01;                                 /* YM status: not busy, timer A over */
    if (a >= 0x8000) { uint32_t p = bank * 0x8000u + (a & 0x7FFF); return p < rom_len ? rom[p] : 0; }
    return 0xFF;
}
static void wr(uint16_t a, uint8_t v) {
    if (a < 0x4000) { a &= 0x1FFF; if (a == 0x2B7 || a == 0x2B8) return; mem[a] = v; return; }
    if (a < 0x6000) {
        int part = (a >> 1) & 1;
        if (!(a & 1)) ym_addr[part] = v;
        else add(&log_z80, ((uint32_t)part << 16) | ((uint32_t)ym_addr[part] << 8) | v);
        return;
    }
    if (a < 0x6100) {
        bank = (bank >> 1) | ((uint32_t)(v & 1) << 8);
        if (++bank_bit == 9) bank_bit = 0;
        return;
    }
    if (a == 0x7F11) add(&log_z80, 0x20000u | v);
}
static uint16_t rd16(uint16_t a) { return (uint16_t)(rd(a) | (rd((uint16_t)(a + 1)) << 8)); }
static void wr16(uint16_t a, uint16_t v) { wr(a, (uint8_t)v); wr((uint16_t)(a + 1), (uint8_t)(v >> 8)); }
static uint8_t  fetch(void) { uint8_t v = rd(PC); PC++; return v; }
static uint16_t fetch16(void) { uint16_t v = rd16(PC); PC += 2; return v; }
static void push(uint16_t v) { SP -= 2; wr16(SP, v); }
static uint16_t pop(void) { uint16_t v = rd16(SP); SP += 2; return v; }

enum { FC = 1, FN = 2, FV = 4, FH = 0x10, FZ = 0x40, FS = 0x80 };
static int parity(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
static uint8_t sz(uint8_t v) { return (uint8_t)((v & 0x80) | (v ? 0 : FZ)); }
static uint8_t add8(uint8_t a, uint8_t b, int c) {
    unsigned r = a + b + c;
    F = (uint8_t)(sz((uint8_t)r) | (r > 0xFF ? FC : 0) | ((~(a ^ b) & (a ^ r) & 0x80) ? FV : 0));
    return (uint8_t)r;
}
static uint8_t sub8(uint8_t a, uint8_t b, int c) {
    unsigned r = (unsigned)a - b - c;
    F = (uint8_t)(sz((uint8_t)r) | FN | ((r & 0x100) ? FC : 0) | (((a ^ b) & (a ^ r) & 0x80) ? FV : 0));
    return (uint8_t)r;
}
static void alu(int op, uint8_t v) {
    switch (op) {
    case 0: A = add8(A, v, 0); break;
    case 1: A = add8(A, v, F & FC); break;
    case 2: A = sub8(A, v, 0); break;
    case 3: A = sub8(A, v, F & FC); break;
    case 4: A &= v; F = (uint8_t)(sz(A) | (parity(A) ? FV : 0) | FH); break;
    case 5: A ^= v; F = (uint8_t)(sz(A) | (parity(A) ? FV : 0)); break;
    case 6: A |= v; F = (uint8_t)(sz(A) | (parity(A) ? FV : 0)); break;
    case 7: (void)sub8(A, v, 0); break;
    }
}
static uint8_t inc8(uint8_t v) { v++; F = (uint8_t)((F & FC) | sz(v) | (v == 0x80 ? FV : 0)); return v; }
static uint8_t dec8(uint8_t v) { v--; F = (uint8_t)((F & FC) | sz(v) | FN | (v == 0x7F ? FV : 0)); return v; }
static uint16_t add16(uint16_t a, uint16_t b) { unsigned r = a + b; F = (uint8_t)((F & (FS | FZ | FV)) | (r > 0xFFFF ? FC : 0)); return (uint16_t)r; }
static uint8_t rot(int op, uint8_t v) {
    int c = F & FC, out;
    switch (op) {
    case 0: out = v >> 7; v = (uint8_t)((v << 1) | out); break;              /* rlc */
    case 1: out = v & 1; v = (uint8_t)((v >> 1) | (out << 7)); break;        /* rrc */
    case 2: out = v >> 7; v = (uint8_t)((v << 1) | c); break;                /* rl */
    case 3: out = v & 1; v = (uint8_t)((v >> 1) | (c << 7)); break;          /* rr */
    case 4: out = v >> 7; v = (uint8_t)(v << 1); break;                      /* sla */
    case 5: out = v & 1; v = (uint8_t)((v >> 1) | (v & 0x80)); break;        /* sra */
    case 7: out = v & 1; v = (uint8_t)(v >> 1); break;                       /* srl */
    default: out = v >> 7; v = (uint8_t)((v << 1) | 1); break;
    }
    F = (uint8_t)(sz(v) | (parity(v) ? FV : 0) | (out ? FC : 0));
    return v;
}
static int cond(int c) {
    static const uint8_t flag[4] = { FZ, FC, FV, FS };
    int set = (F & flag[c >> 1]) != 0;
    return (c & 1) ? set : !set;
}
#define BC ((uint16_t)((B << 8) | C))
#define DE ((uint16_t)((D << 8) | E))
#define HL ((uint16_t)((H << 8) | L))
static void set_bc(uint16_t v) { B = (uint8_t)(v >> 8); C = (uint8_t)v; }
static void set_de(uint16_t v) { D = (uint8_t)(v >> 8); E = (uint8_t)v; }
static void set_hl(uint16_t v) { H = (uint8_t)(v >> 8); L = (uint8_t)v; }

/* register field r; idx is IX/IY when prefixed, addr the address of (hl)/(ix+d) */
static uint8_t get_r(int r, uint16_t addr) {
    switch (r) { case 0: return B; case 1: return C; case 2: return D; case 3: return E; case 4: return H; case 5: return L; case 6: return rd(addr); default: return A; }
}
static void set_r(int r, uint16_t addr, uint8_t v) {
    switch (r) { case 0: B = v; break; case 1: C = v; break; case 2: D = v; break; case 3: E = v; break; case 4: H = v; break; case 5: L = v; break; case 6: wr(addr, v); break; default: A = v; }
}
static uint16_t get_rp(int p, uint16_t hl) { return p == 0 ? BC : p == 1 ? DE : p == 2 ? hl : SP; }
static void set_rp(int p, uint16_t v, uint16_t *ix) { if (p == 0) set_bc(v); else if (p == 1) set_de(v); else if (p == 2) { if (ix) *ix = v; else set_hl(v); } else SP = v; }

static void bad(const char *what, uint8_t op) { printf("unsupported %s opcode %02X at %04X\n", what, op, PC - 1); failed = 1; }

static void step(void) {
    uint16_t *ix = 0, hl, addr;
    uint8_t op = fetch(), v;
    int x, y, z, p, q;
    while (op == 0xDD || op == 0xFD) { ix = op == 0xDD ? &IX : &IY; op = fetch(); }
    hl = ix ? *ix : HL;
    x = op >> 6; y = (op >> 3) & 7; z = op & 7; p = y >> 1; q = y & 1;
    if (op == 0xCB) {
        uint8_t o; int r;
        if (ix) { addr = (uint16_t)(*ix + (int8_t)fetch()); o = fetch(); r = 6; }
        else { o = fetch(); r = o & 7; addr = HL; }
        v = get_r(r, addr);
        if ((o >> 6) == 0) set_r(r, addr, rot((o >> 3) & 7, v));
        else if ((o >> 6) == 1) F = (uint8_t)((F & FC) | FH | ((v & (1 << ((o >> 3) & 7))) ? (((o >> 3) & 7) == 7 ? FS : 0) : FZ | FV));
        else if ((o >> 6) == 2) set_r(r, addr, (uint8_t)(v & ~(1 << ((o >> 3) & 7))));
        else set_r(r, addr, (uint8_t)(v | (1 << ((o >> 3) & 7))));
        return;
    }
    if (op == 0xED) {
        uint8_t o = fetch();
        if ((o & 0xCF) == 0x43) wr16(fetch16(), get_rp((o >> 4) & 3, HL));
        else if ((o & 0xCF) == 0x4B) set_rp((o >> 4) & 3, rd16(fetch16()), 0);
        else if ((o & 0xCF) == 0x42) {                           /* sbc hl,rr */
            unsigned a = HL, b = get_rp((o >> 4) & 3, HL), r = a - b - (F & FC);
            F = (uint8_t)(FN | ((r & 0x8000) ? FS : 0) | ((r & 0xFFFF) ? 0 : FZ) | ((r & 0x10000) ? FC : 0) | (((a ^ b) & (a ^ r) & 0x8000) ? FV : 0));
            set_hl((uint16_t)r);
        } else if ((o & 0xCF) == 0x4A) {                         /* adc hl,rr */
            unsigned a = HL, b = get_rp((o >> 4) & 3, HL), r = a + b + (F & FC);
            F = (uint8_t)(((r & 0x8000) ? FS : 0) | ((r & 0xFFFF) ? 0 : FZ) | (r > 0xFFFF ? FC : 0) | ((~(a ^ b) & (a ^ r) & 0x8000) ? FV : 0));
            set_hl((uint16_t)r);
        } else if (o == 0x44) A = sub8(0, A, 0);
        else if (o == 0x56 || o == 0x5E || o == 0x46) {}
        else if (o == 0xB0 || o == 0xA0) {                       /* ldir / ldi */
            wr(DE, rd(HL)); set_hl((uint16_t)(HL + 1)); set_de((uint16_t)(DE + 1)); set_bc((uint16_t)(BC - 1));
            F = (uint8_t)((F & (FS | FZ | FC)) | (BC ? FV : 0));
            if (o == 0xB0 && BC) PC -= 2;
        } else if (o == 0x4D || o == 0x45) PC = pop();
        else bad("ED", o);
        return;
    }
    if (x == 1) {
        if (op == 0x76) { bad("halt", op); return; }
        addr = hl;
        if (ix && (y == 6 || z == 6)) addr = (uint16_t)(*ix + (int8_t)fetch());
        if (ix && y != 6 && z != 6) { bad("index half", op); return; }
        set_r(y, addr, get_r(z, addr));
        return;
    }
    if (x == 2) {
        addr = hl;
        if (ix) { if (z != 6) { bad("index half", op); return; } addr = (uint16_t)(*ix + (int8_t)fetch()); }
        alu(y, get_r(z, addr));
        return;
    }
    if (x == 0) {
        switch (z) {
        case 0:
            if (y == 0) return;
            if (y == 1) { uint8_t t = A; A = A2; A2 = t; t = F; F = F2; F2 = t; return; }
            { int8_t d = (int8_t)fetch();
              if (y == 2) { if (--B) PC = (uint16_t)(PC + d); }
              else if (y == 3 || cond(y - 4)) PC = (uint16_t)(PC + d); }
            return;
        case 1:
            if (!q) set_rp(p, fetch16(), ix);
            else { uint16_t r = add16(hl, get_rp(p, hl)); if (ix) *ix = r; else set_hl(r); }
            return;
        case 2:
            if (p == 0) { if (!q) wr(BC, A); else A = rd(BC); }
            else if (p == 1) { if (!q) wr(DE, A); else A = rd(DE); }
            else if (p == 2) { uint16_t a = fetch16(); if (!q) wr16(a, hl); else { uint16_t r = rd16(a); if (ix) *ix = r; else set_hl(r); } }
            else { uint16_t a = fetch16(); if (!q) wr(a, A); else A = rd(a); }
            return;
        case 3: set_rp(p, (uint16_t)(get_rp(p, hl) + (q ? -1 : 1)), ix); return;
        case 4: case 5: case 6:
            addr = hl;
            if (ix) { if (y != 6) { bad("index half", op); return; } addr = (uint16_t)(*ix + (int8_t)fetch()); }
            if (z == 4) set_r(y, addr, inc8(get_r(y, addr)));
            else if (z == 5) set_r(y, addr, dec8(get_r(y, addr)));
            else set_r(y, addr, fetch());
            return;
        default: {
            uint8_t keep = (uint8_t)(F & (FS | FZ | FV));
            if (y < 4) { A = rot(y, A); F = (uint8_t)(keep | (F & FC)); }
            else if (y == 5) { A = (uint8_t)~A; F |= FN | FH; }
            else if (y == 6) F = (uint8_t)(keep | FC);
            else if (y == 7) F = (uint8_t)(keep | ((F & FC) ? 0 : FC));
            else bad("daa", op);
            return; }
        }
    }
    switch (z) {                                                 /* x == 3 */
    case 0: if (cond(y)) PC = pop(); return;
    case 1:
        if (!q) { uint16_t v16 = pop(); if (p == 3) { A = (uint8_t)(v16 >> 8); F = (uint8_t)v16; } else set_rp(p, v16, ix); }
        else if (p == 0) PC = pop();
        else if (p == 1) { uint8_t t; t = B; B = B2; B2 = t; t = C; C = C2; C2 = t; t = D; D = D2; D2 = t; t = E; E = E2; E2 = t; t = H; H = H2; H2 = t; t = L; L = L2; L2 = t; }
        else if (p == 2) PC = hl;
        else SP = hl;
        return;
    case 2: { uint16_t a = fetch16(); if (cond(y)) PC = a; return; }
    case 3:
        if (y == 0) PC = fetch16();
        else if (y == 5) { uint16_t t = DE; set_de(HL); set_hl(t); }
        else if (y == 4) { uint16_t t = rd16(SP); wr16(SP, hl); if (ix) *ix = t; else set_hl(t); }
        else if (y == 6 || y == 7) {}
        else bad("io", op);
        return;
    case 4: { uint16_t a = fetch16(); if (cond(y)) { push(PC); PC = a; } return; }
    case 5:
        if (!q) push(p == 3 ? (uint16_t)((A << 8) | F) : get_rp(p, hl));
        else if (p == 0) { uint16_t a = fetch16(); push(PC); PC = a; }
        else bad("prefix", op);
        return;
    case 6: alu(y, fetch()); return;
    default: push(PC); PC = (uint16_t)(y * 8); return;
    }
}

enum { MAIN_LOOP = 0x8BE, STEP_LIMIT = 4000000 };
static int z80_idle(void) { return mem[0x36] == mem[0x37] && !mem[0x3F] && !mem[0x40] && !mem[0x888]; }
/* runs until the main loop is reached with nothing to do; 0 when it never gets there */
static int z80_run(void) {
    long n;
    for (n = 0; n < STEP_LIMIT && !failed; n++) {
        step();
        if (PC == MAIN_LOOP && z80_idle()) return 1;
        if (PC == 0x1D3 && mem[0x36] == mem[0x37]) return 1;     /* spinning on a half sent command */
    }
    return 0;
}
static void z80_init(void) {
    long n;
    memset(mem, 0, sizeof mem);
    memcpy(mem, rom + 0x72C2A, 0x1861);
    A = F = B = C = D = E = H = L = A2 = F2 = B2 = C2 = D2 = E2 = H2 = L2 = 0;
    IX = IY = SP = PC = 0; bank = 0; bank_bit = 0;
    for (n = 0; n < STEP_LIMIT && PC != MAIN_LOOP; n++) step();
}
static void send(uint8_t b) {
    mem[0x1B40 + mem[0x36]] = b; mem[0x36] = (uint8_t)((mem[0x36] + 1) & 0x3F);
    audio_driver_send(b);
}
static void vblank(void) { mem[0x3E] = 0x1E; mem[0x3F] = 0x1B; audio_driver_vblank(); }

/* 1 when both sides wrote the same */
static int same(const char *what, int id, int frame) {
    size_t i, n = log_z80.n < log_c.n ? log_z80.n : log_c.n;
    for (i = 0; i < n && log_z80.v[i] == log_c.v[i]; i++) {}
    if (i == log_z80.n && i == log_c.n) { log_z80.n = log_c.n = 0; return 1; }
    printf("%s %d vblank %d: write %u differs: z80 %06X (%u writes), c %06X (%u writes)\n", what, id, frame, (unsigned)i,
           i < log_z80.n ? (unsigned)log_z80.v[i] : 0xFFFFFFu, (unsigned)log_z80.n, i < log_c.n ? (unsigned)log_c.v[i] : 0xFFFFFFu, (unsigned)log_c.n);
    return 0;
}

static void start(void) {
    static const uint32_t tables[4] = { 0xB3AAB, 0xB3A68, 0xB4DD5, 0x7B528 };
    static const AudioChips chips = { c_ym, c_psg, 0 };
    int i;
    log_z80.n = log_c.n = 0;
    z80_init();
    audio_driver_init(rom, rom_len, &chips);
    send(0xFF); send(0x0B);
    for (i = 0; i < 4; i++) { send((uint8_t)tables[i]); send((uint8_t)(tables[i] >> 8)); send((uint8_t)(tables[i] >> 16)); }
}

static unsigned seed;
static unsigned pick(unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 16) % n; }
/* one command with arguments in a plausible range */
static void random_command(int songs) {
    static const uint8_t ops[] = { 0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x0C,0x0D,0x0E,0x10,0x10,0x10,0x10,0x12,0x14,0x16,0x17,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,0x20 };
    uint8_t op = ops[pick(sizeof ops)], t = (uint8_t)pick(16);
    send(0xFF); send(op);
    if (op == 0x0E && pick(2)) { send((uint8_t)pick(128)); return; }   /* as the 68000 sends it (ROM 0x72AFE): one byte short */
    switch (op) {
    case 0x00: case 0x01: send(t); send((uint8_t)(36 + pick(40))); break;
    case 0x02: send(t); send((uint8_t)pick(24)); break;
    case 0x03: send((uint8_t)pick(24)); break;
    case 0x04: send(t); send((uint8_t)pick(256)); send((uint8_t)pick(2) ? 0x00 : 0xFF); break;
    case 0x05: send((uint8_t)(40 + pick(160))); break;
    case 0x06: send(t); send((uint8_t)pick(24)); break;
    case 0x07: case 0x0E: send(t); send((uint8_t)pick(2)); break;
    case 0x10: case 0x12: send((uint8_t)pick((unsigned)songs)); break;
    case 0x14: send(t); send((uint8_t)pick(128)); break;
    case 0x17: send((uint8_t)pick((unsigned)songs)); send((uint8_t)pick(8)); send((uint8_t)pick(2)); break;
    case 0x1A: send(t); send((uint8_t)pick(8)); break;
    case 0x1B: send((uint8_t)pick(16)); send((uint8_t)pick(8)); break;
    case 0x1C: case 0x1D: send(t); break;
    case 0x1E: send((uint8_t)pick((unsigned)songs)); send((uint8_t)pick(8)); send((uint8_t)pick(256)); send(0); break;
    case 0x1F: send(t); send((uint8_t)pick(32)); break;
    case 0x20: send((uint8_t)pick(32)); break;
    }
}
/* several sounds on top of each other with random commands in between */
static int stress(int songs, int runs, int frames, unsigned long long *total) {
    int run, frame, stuck = 0;
    for (run = 0; run < runs; run++) {
        seed = (unsigned)run * 2654435761u + 1;
        start();
        if (!z80_run()) return 0;
        audio_driver_run_until_idle();
        if (!same("stress init", run, 0)) return 0;
        for (frame = 0; frame < frames; frame++) {
            if (frame == 0 || pick(12) == 0) random_command(songs);
            vblank();
            if (!z80_run()) { stuck++; break; }
            audio_driver_run_until_idle();
            *total += log_z80.n;
            if (!same("stress run", run, frame) || failed) return 0;
        }
    }
    printf("stress: %d runs alike, %d did not settle\n", runs - stuck, stuck);
    return 1;
}

int main(int argc, char **argv) {
    FILE *f;
    int id, songs, frame, frames, ok = 0, mismatched = 0, stuck = 0;
    unsigned long long total = 0;
    if (argc < 2) { puts("usage: audio_oracle rom [vblanks]"); return 2; }
    f = fopen(argv[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); rom_len = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    rom = malloc(rom_len); if (fread(rom, 1, rom_len, f) != rom_len) return 2;
    fclose(f);
    frames = argc > 2 ? atoi(argv[2]) : 600;
    songs = (rom[0xB4DD5] | (rom[0xB4DD6] << 8)) / 2;           /* the song table's first offset is where its first song starts */
    for (id = 0; id < songs; id++) {
        int good = 1, settled = 1;
        start();
        if (!z80_run()) { stuck++; printf("song %d: the driver does not settle\n", id); continue; }
        audio_driver_run_until_idle();
        if (!same("init", id, 0)) return 1;
        send(0xFF); send(0x10); send((uint8_t)id);
        for (frame = 0; frame < frames && good; frame++) {
            vblank();
            if (!z80_run()) { stuck++; printf("song %d: the driver does not settle at vblank %d\n", id, frame); settled = 0; break; }
            audio_driver_run_until_idle();
            total += log_z80.n;
            good = same("song", id, frame);
        }
        if (!good) mismatched++; else if (settled) ok++;
        if (failed) return 1;
    }
    if (!stress(songs, 200, frames, &total)) return 1;
    printf("songs: %d alike, %d differ, %d did not settle; %llu writes compared\n", ok, mismatched, stuck, total);
    return mismatched != 0;
}
