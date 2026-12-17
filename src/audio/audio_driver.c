/* The Z80 sound driver, routine by routine. See audio_driver.h and docs/AUDIO.md. The driver's variables stay at their Z80 addresses in ram[];
 * the registers it keeps for the DAC feeder and the code it patches at run time are the fields of `dac`. */
#include <string.h>
#include "audio_driver.h"

enum {
    ROM_DRIVER = 0x72C2A, DRIVER_SIZE = 0x1861, RAM_SIZE = 0x2000,

    /* software timers and command ring */
    R_PSG_STATE = 0x0009, R_CMD_WRITE = 0x0036, R_CMD_READ = 0x0037, R_VBLANK_SP = 0x003E, R_VBLANK_FLAG = 0x003F, R_VBLANKS = 0x0040,
    R_TEMPO_STEP = 0x0885, R_TEMPO_ACC = 0x0887, R_TEMPO_TICKS = 0x0888, R_DUE = 0x0889, R_RING = 0x1B40, R_VARS = 0x1B22,
    /* DAC streamer */
    R_DAC_WRITE = 0x02FB, R_DAC_PTR = 0x02FC, R_DAC_LEFT = 0x02FF, R_DAC_STATE = 0x0301, R_DAC_ENTRY = 0x13FA, R_DAC_RING = 0x1F00,
    /* table pointers (four 24-bit ROM addresses) */
    R_VOICES = 0x0A6C, R_ENVELOPES = 0x0A6F, R_SONGS = 0x0A72, R_SAMPLES = 0x0A75,
    /* envelopes: four entries, one array per field */
    R_ENV = 0x0E84, R_ENV_PTR_LO = 0x0E89, R_ENV_PTR_HI = 0x0E8D, R_ENV_COUNT = 0x0E91, R_ENV_STEP_LO = 0x0E95, R_ENV_STEP_HI = 0x0E99,
    R_ENV_BUFFER = 0x0E9D, ENV_BUFFER_PAGE = 0x1E00,
    /* per track pitch offsets (16 entries each) */
    R_BEND_LO = 0x0F4F, R_BEND_HI = 0x0F5F, R_SWEEP_LO = 0x0F6F, R_SWEEP_HI = 0x0F7F, R_DIRTY = 0x0F8F, R_ANY_DIRTY = 0x0F4E,
    /* frequency and operator tables */
    T_FM_FREQ = 0x1141, T_PSG_FREQ = 0x115B, T_CARRIERS = 0x159F, T_VOICE_REGS = 0x15F5,
    R_MASTER_ATTEN = 0x15A8,
    /* channel lists: 7 byte entries, 0xFF ends */
    L_FM = 0x176C, L_DAC = 0x1788, L_FM3 = 0x178F, L_PSG = 0x1797, L_PSG2 = 0x17A5, L_NOISE = 0x17AD,
    R_PATCHES = 0x1861, PATCH_SIZE = 0x27, R_TRACKS = 0x1B80, TRACK_SIZE = 0x20, TRACKS = 16,

    /* track record */
    TK_PTR = 3, TK_FLAGS = 6, TK_COUNT = 7, TK_STEP = 9, TK_GATE = 0x0B, TK_VOICE = 0x0D, TK_SONG = 0x0E, TK_STREAM = 0x0F, TK_LOOPS = 0x10,
    TK_LOOPS_LAST = 0x19, TK_PRIORITY = 0x1C, TK_ENVELOPE = 0x1D, TK_ATTEN = 0x1E,
    TF_ACTIVE = 0x01, TF_MUTED = 0x02, TF_SFX = 0x08, TF_PLAYING = 0x10, TF_PROTECTED = 0x20, TF_ENVELOPE = 0x40, TF_NO_REUSE = 0x80,
    /* channel entry: flags, priority, note, track, gate, release count */
    CH_FLAGS = 0, CH_PRIORITY = 1, CH_NOTE = 2, CH_TRACK = 3, CH_GATE = 4, CH_RELEASE = 6, CH_SIZE = 7, CH_END = 0xFF,
    CF_CODE = 0x07, CF_SFX = 0x08, CF_TIMED = 0x10, CF_DAC = 0x20, CF_RELEASING = 0x40, CF_FREE = 0x80
};

static uint8_t        ram[RAM_SIZE];
static const uint8_t *rom;
static size_t         rom_len;
static AudioChips     chips;
static struct {
    int     feeding;        /* the feeder at 0x2B7 is not patched to `ret` */
    int     refilling;      /* 0x302 is not patched to `ret` */
    int     four_bit;       /* 0x2C4 jumps to the nibble code */
    uint8_t nibbles;        /* C': rotates 0xAA to pick the nibble */
    uint8_t play;           /* E': read position in the ring */
    uint8_t reg27;          /* B': value of YM register 0x27 */
} dac;

/* ---- memory ---- */
static uint8_t  rom_byte(uint32_t a) { return a < rom_len ? rom[a] : 0; }
static uint16_t rom_word_le(uint32_t a) { return (uint16_t)(rom_byte(a) | (rom_byte(a + 1) << 8)); }
static uint16_t ram16(unsigned a) { return (uint16_t)(ram[a] | (ram[a + 1] << 8)); }
static void     set16(unsigned a, uint16_t v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
static uint32_t ram24(unsigned a) { return (uint32_t)ram16(a) | ((uint32_t)ram[a + 2] << 16); }
static void     set24(unsigned a, uint32_t v) { set16(a, (uint16_t)v); ram[a + 2] = (uint8_t)(v >> 16); }
/* ROM 0x1F9 (bank switched block copy) */
static void rom_copy(unsigned to, uint32_t from, unsigned n) { while (n--) ram[to++ & (RAM_SIZE - 1)] = rom_byte(from++); }

static void ym(int part, uint8_t reg, uint8_t value) { if (chips.ym) chips.ym(chips.ctx, part, reg, value); }
static void psg(uint8_t value) { if (chips.psg) chips.psg(chips.ctx, value); }
static void key_off(uint8_t code) { ym(0, 0x28, code); }

/* 0x1132: a * de, 16 bits */
static uint16_t multiply(uint8_t a, uint16_t de) { return (uint16_t)(a * de); }
static unsigned track_at(unsigned t) { return R_TRACKS + t * TRACK_SIZE; }
/* 0x112A */
static unsigned patch_of(unsigned t) { return R_PATCHES + t * PATCH_SIZE; }

/* ---- software timer (0x41) ---- */
static void timer_poll(void) {
    if (!ram[R_VBLANK_FLAG]) return;
    ram[R_VBLANK_FLAG] = 0;
    ram[R_VBLANKS]++;
    set16(R_TEMPO_ACC, (uint16_t)(ram16(R_TEMPO_ACC) + ram16(R_TEMPO_STEP)));
}

/* ---- command ring (0x1D1) ---- */
static int     waiting;                                     /* stalled on a half sent command */
static int     ring_empty(void) { return ram[R_CMD_WRITE] == ram[R_CMD_READ]; }
static uint8_t ring_read(void) {
    uint8_t v;
    if (ring_empty()) return 0;                                  /* never reached: a command is only started once all of it is there */
    v = ram[R_RING + ram[R_CMD_READ]];
    ram[R_CMD_READ] = (uint8_t)((ram[R_CMD_READ] + 1) & 0x3F);
    return v;
}
void audio_driver_send(uint8_t byte) {
    ram[R_RING + ram[R_CMD_WRITE]] = byte;
    ram[R_CMD_WRITE] = (uint8_t)((ram[R_CMD_WRITE] + 1) & 0x3F);
}

/* ---- DAC streamer ---- */
/* 0x3CC */
static void dac_halt(void) {
    dac.feeding = dac.refilling = 0;
    ym(0, 0x2B, 0);
    ram[L_DAC] = 0xC6;
    ram[L_DAC + CH_GATE] = ram[L_DAC + CH_GATE + 1] = 0;
}
/* 0x310: fills the half of the ring the feeder has left */
static void dac_refill(void) {
    unsigned to; uint16_t left; uint32_t ptr; unsigned n, rest;
    timer_poll();
    if (ram[R_DAC_STATE] >= 7) { dac_halt(); return; }
    left = ram16(R_DAC_LEFT);
    to = R_DAC_RING + ram[R_DAC_WRITE];
    ram[R_DAC_WRITE] = (uint8_t)(ram[R_DAC_WRITE] + 0x80);
    ptr = ram24(R_DAC_PTR);
    if (left > 0x80) {
        set16(R_DAC_LEFT, (uint16_t)(left - 0x80));
        rom_copy(to, ptr, 0x80);
        set24(R_DAC_PTR, ptr + 0x80);
        return;
    }
    n = (uint8_t)left;
    rom_copy(to, ptr, n);
    if (ram[R_DAC_STATE] != 5) { dac_halt(); return; }           /* also drops the chunk just copied */
    ptr = ptr + n - ram16(R_DAC_ENTRY + 8);                      /* back to the loop start */
    set24(R_DAC_PTR, ptr);
    set16(R_DAC_LEFT, ram16(R_DAC_ENTRY + 8));
    rest = (uint8_t)(0x80 - n);
    if (!rest) return;
    set16(R_DAC_LEFT, (uint16_t)(ram16(R_DAC_LEFT) - rest));
    rom_copy(to + n, ptr, rest);
    set24(R_DAC_PTR, ptr + rest);
}
/* 0x302 */
static void dac_refill_check(void) { if (dac.refilling && ((ram[R_DAC_WRITE] ^ dac.play) & 0x80)) dac_refill(); }
/* 0x16EB */
static void dac_stop_loop(void) {
    if (ram[R_DAC_ENTRY] & 0x20) ram[R_DAC_STATE] = 7;
    else if (ram[R_DAC_ENTRY] & 0x10) ram[R_DAC_STATE] = 6;
}
unsigned audio_driver_dac_rate(void) {
    unsigned n = ram[R_DAC_ENTRY] & 0x0F;                        /* timer A counts n steps of the chip's sample clock */
    return dac.feeding && n ? 53267u / n : 0;
}
/* 0x2B7 (patched feeder). For rates of 10 steps and more the original skips every other call, which does not change the output. */
void audio_driver_dac_step(void) {
    uint8_t v;
    if (!dac.feeding) return;
    v = ram[R_DAC_RING + dac.play];
    if (dac.four_bit) {
        int high = dac.nibbles & 1;
        dac.nibbles = (uint8_t)((dac.nibbles >> 1) | (dac.nibbles << 7));
        if (high) { dac.play++; v &= 0xF0; }
        else v = (uint8_t)(v << 4);
    } else dac.play++;
    ym(0, 0x2A, v);
    dac_refill_check();
}

/* ---- PSG envelopes (0x66) ---- */
enum { PS_REQUEST = 0, PS_LEVEL = 4, PS_ATTACK = 8, PS_DECAY = 0x0C, PS_SUSTAIN = 0x10, PS_RELEASE = 0x14, PS_STATE = 0x18, PS_TONE_LO = 0x1C,
       PS_TONE_HI = 0x20, PS_TARGET = 0x24, PS_DIRTY = 0x28, PREQ_START = 1, PREQ_RELEASE = 2, PREQ_SILENCE = 4 };

static void psg_envelope_update(void) {
    unsigned ch;
    for (ch = 0; ch < 4; ch++) {
        uint8_t *s = &ram[R_PSG_STATE + ch];
        uint8_t req = s[PS_REQUEST];
        int a, b;
        s[PS_REQUEST] = 0;
        if (req & PREQ_SILENCE) {
            s[PS_LEVEL] = 0xFF; s[PS_DIRTY] = 1; s[PS_STATE] = 0;
            if (ch == 3) ram[L_PSG2] &= (uint8_t)~CF_DAC;
        }
        if ((req & PREQ_RELEASE) && s[PS_STATE]) { s[PS_DIRTY] = 1; s[PS_STATE] = 4; }
        if (req & PREQ_START) {
            s[PS_LEVEL] = 0xFF;
            psg((uint8_t)(s[PS_TONE_LO] | (0x80 + ch * 0x20)));
            if (ch != 3) psg(s[PS_TONE_HI]);
            s[PS_DIRTY] = 1; s[PS_STATE] = 1;
        }
        switch (s[PS_STATE]) {
        case 1:                                                  /* attack: towards the target */
            s[PS_DIRTY] = 1;
            a = s[PS_LEVEL] - s[PS_ATTACK]; b = s[PS_TARGET];
            if (a <= 0 || a <= b) { s[PS_LEVEL] = (uint8_t)b; s[PS_STATE] = 2; }
            else s[PS_LEVEL] = (uint8_t)a;
            break;
        case 2:                                                  /* decay towards the sustain level */
            s[PS_DIRTY] = 1;
            a = s[PS_LEVEL]; b = s[PS_SUSTAIN];
            if (a < b) {
                a += s[PS_DECAY];
                if (a > 0xFF || a >= b) { s[PS_LEVEL] = (uint8_t)b; s[PS_STATE] = 3; }
                else s[PS_LEVEL] = (uint8_t)a;
            } else if (a == b) { s[PS_LEVEL] = (uint8_t)b; s[PS_STATE] = 3; }
            else {
                a -= s[PS_DECAY];
                if (a < 0 || a < b) { s[PS_LEVEL] = (uint8_t)b; s[PS_STATE] = 3; }
                else s[PS_LEVEL] = (uint8_t)a;
            }
            break;
        case 4:                                                  /* release */
            s[PS_DIRTY] = 1;
            a = s[PS_LEVEL] + s[PS_RELEASE];
            if (a > 0xFF) { s[PS_LEVEL] = 0xFF; s[PS_STATE] = 0; if (ch == 3) ram[L_PSG2] &= (uint8_t)~CF_DAC; }
            else s[PS_LEVEL] = (uint8_t)a;
            break;
        }
    }
    for (ch = 0; ch < 4; ch++) {
        uint8_t *s = &ram[R_PSG_STATE + ch];
        if (!(s[PS_DIRTY] & 1)) continue;
        s[PS_DIRTY] = 0;
        psg((uint8_t)((s[PS_LEVEL] >> 4) | (0x90 + ch * 0x20)));
    }
}

/* ---- pitch envelopes ---- */
static void mark_dirty(unsigned t) { ram[R_DIRTY + t] |= 1; ram[R_ANY_DIRTY] = 1; }

/* 0xE06: starts pitch envelope `id` for track t */
static void envelope_start(unsigned t, uint8_t id) {
    unsigned k, flags = t;
    uint32_t table = ram24(R_ENVELOPES);
    unsigned buffer;
    for (k = 0; !(ram[R_ENV + k] & 0x80) && ram[R_ENV + k] != t; k++) {}
    if (ram[R_ENV + k] & 0x80) {
        for (k = 0; !(ram[R_ENV + k] & 0x80) && !(ram[R_ENV + k] & 0x40); k++) {}
        if (ram[R_ENV + k] & 0x80) return;
    }
    if (ram[track_at(t) + TK_FLAGS] & TF_SFX) flags |= 0x20;
    ram[R_ENV + k] = (uint8_t)flags;
    ram[R_ENV_COUNT + k] = 0;
    buffer = ENV_BUFFER_PAGE + ram[R_ENV_BUFFER + k];
    rom_copy(buffer, table + rom_word_le(table + (uint8_t)(id << 1)), 0x20);
    ram[R_SWEEP_LO + t] = ram[buffer];
    ram[R_SWEEP_HI + t] = ram[buffer + 1];
    ram[R_ENV_PTR_LO + k] = (uint8_t)(buffer + 2);
    ram[R_ENV_PTR_HI + k] = (uint8_t)((buffer + 2) >> 8);
}

/* 0xEA1 */
static void envelope_tick(void) {
    unsigned k;
    for (k = 0; !(ram[R_ENV + k] & 0x80); k++) {
        uint8_t c = ram[R_ENV + k], count;
        unsigned t, sum;
        if (c & 0x40) continue;
        if (!(ram[R_DUE] & ((c & 0x20) ? 1 : 2))) continue;
        t = c & (uint8_t)~0x20;
        count = ram[R_ENV_COUNT + k];
        if (count == 0) {                                        /* next segment: length, step */
            unsigned p = (unsigned)(ram[R_ENV_PTR_LO + k] | (ram[R_ENV_PTR_HI + k] << 8));
            uint8_t len = ram[p & (RAM_SIZE - 1)];
            if (len == 0) {
                ram[R_SWEEP_LO + t] = ram[R_SWEEP_HI + t] = 0;
                ram[R_ENV + k] = 0x40;
                mark_dirty(t);
                continue;
            }
            count = (uint8_t)(len - 1);
            ram[R_ENV_STEP_LO + k] = ram[(p + 1) & (RAM_SIZE - 1)];
            ram[R_ENV_STEP_HI + k] = ram[(p + 2) & (RAM_SIZE - 1)];
            p += 3;
            ram[R_ENV_PTR_LO + k] = (uint8_t)p; ram[R_ENV_PTR_HI + k] = (uint8_t)(p >> 8);
        } else count--;
        ram[R_ENV_COUNT + k] = count;
        sum = (unsigned)ram[R_SWEEP_LO + t] + ram[R_ENV_STEP_LO + k];
        ram[R_SWEEP_LO + t] = (uint8_t)sum;
        ram[R_SWEEP_HI + t] = (uint8_t)(ram[R_SWEEP_HI + t] + ram[R_ENV_STEP_HI + k] + (sum >> 8));
        mark_dirty(t);
    }
}

/* 0x1081: the frequency word of a note with track t's offsets (FM: block in the high byte; PSG: period) */
static uint16_t note_frequency(int is_psg, uint8_t note, unsigned t) {
    unsigned lo = (unsigned)ram[R_BEND_LO + t] + ram[R_SWEEP_LO + t];
    uint8_t frac = (uint8_t)lo;
    uint8_t semis = (uint8_t)(ram[R_BEND_HI + t] + ram[R_SWEEP_HI + t] + (lo >> 8));
    uint8_t n = (uint8_t)(note + semis), octave = 0, hi;
    unsigned entry;
    uint16_t base, next, result;
    if (n >= 0x60) {
        if (semis & 0x80) { n = 0; frac = 0; }
        else { n = 0x5F; frac = 0xFF; }
    }
    if (!is_psg) {
        if (n >= 0x30) { n = (uint8_t)(n - 0x30); octave |= 4; }
        if (n >= 0x18) { n = (uint8_t)(n - 0x18); octave |= 2; }
        if (n >= 0x0C) { n = (uint8_t)(n - 0x0C); octave |= 1; }
        entry = T_FM_FREQ + 2u * n;
    } else {
        if (n < 0x21) { n = 0; frac = 0; }
        else n = (uint8_t)(n - 0x21);
        entry = T_PSG_FREQ + 2u * n;
    }
    base = ram16(entry); next = ram16(entry + 2);
    hi = (uint8_t)(multiply(frac, (uint16_t)(next - base)) >> 8);
    result = (uint16_t)(base + hi + ((hi & 0x80) ? 0xFF00 : 0));
    if (!is_psg) result = (uint16_t)(result | ((uint16_t)(octave << 3) << 8));
    return result;
}

/* 0xF9F: writes the frequencies of the channels whose track offsets changed */
static void chip_flush(void) {
    unsigned e;
    if (!ram[R_ANY_DIRTY]) return;
    ram[R_ANY_DIRTY] = 0;
    timer_poll();
    for (e = L_FM; ram[e] != CH_END; e += CH_SIZE) {
        unsigned code = ram[e] & CF_CODE, t = ram[e + CH_TRACK];
        uint16_t f;
        int part = 0;
        if (!(ram[R_DIRTY + t] & 1)) continue;
        f = note_frequency(0, ram[e + CH_NOTE], t);
        if (code >= 3) { code -= 4; part = 1; }
        ym(part, (uint8_t)(0xA4 + code), (uint8_t)(f >> 8));
        ym(part, (uint8_t)(0xA0 + code), (uint8_t)f);
    }
    for (e = L_PSG; ram[e] != CH_END; e += CH_SIZE) {
        unsigned code = ram[e] & CF_CODE, t = ram[e + CH_TRACK];
        uint16_t f;
        if (!(ram[R_DIRTY + t] & 1)) continue;
        f = note_frequency(1, ram[e + CH_NOTE], t);
        psg((uint8_t)((f & 0x0F) | 0x80 | (code << 5)));
        psg((uint8_t)(f >> 4));
    }
    memset(&ram[R_DIRTY], 0, TRACKS);
}

/* ---- channel allocation ---- */
/* 0x17B9: the channel of a list for track t: a free one (its own old one first, else the one released longest), or a busy one of no higher
 * priority. 0 = none. */
static unsigned channel_find(unsigned list, unsigned t) {
    unsigned e, best_free = 0, best_busy = 0;
    uint8_t free_value = 0xFF, busy_value = 0xFF, flags = ram[track_at(t) + TK_FLAGS];
    for (e = list; ram[e] != CH_END; e += CH_SIZE) {
        if (ram[e] & CF_DAC) continue;
        if (ram[e] & CF_FREE) {
            if (ram[e + CH_TRACK] == t && !(flags & TF_NO_REUSE)) return e;
            if (ram[e + CH_RELEASE] < free_value) { free_value = ram[e + CH_RELEASE]; best_free = e; }
        } else if (ram[e + CH_PRIORITY] < busy_value) { busy_value = ram[e + CH_PRIORITY]; best_busy = e; }
    }
    if (free_value != 0xFF) return best_free;
    return busy_value <= ram[track_at(t) + TK_PRIORITY] ? best_busy : 0;
}
/* 0x181C: the one channel of a list */
static unsigned channel_single(unsigned e, unsigned t) {
    if (ram[e] & CF_FREE) return e;
    return ram[e + CH_PRIORITY] <= ram[track_at(t) + TK_PRIORITY] ? e : 0;
}
/* 0x1632: claims channel entry e for a note */
static void channel_claim(unsigned e, unsigned t, uint8_t note) {
    unsigned tk = track_at(t);
    uint16_t gate = ram16(tk + TK_GATE);
    ram[e] &= CF_CODE;
    if (gate) ram[e] |= CF_TIMED;
    if (ram[tk + TK_FLAGS] & TF_SFX) ram[e] |= CF_SFX;
    ram[e + CH_PRIORITY] = ram[tk + TK_PRIORITY];
    ram[e + CH_NOTE] = note;
    ram[e + CH_TRACK] = (uint8_t)t;
    set16(e + CH_GATE, gate);
    ram[e + CH_RELEASE] = 0xFE;
    if (ram[tk + TK_FLAGS] & TF_ENVELOPE) envelope_start(t, ram[tk + TK_ENVELOPE]);
}

/* 0x1223: PSG tone and noise voices */
static void note_on_psg(unsigned t, uint8_t note, unsigned e) {
    unsigned patch = patch_of(t), code;
    uint16_t f;
    uint8_t *s;
    channel_claim(e, t, note);
    code = ram[e] & CF_CODE;
    f = note_frequency(1, note, t);
    s = &ram[R_PSG_STATE + code];
    s[PS_TONE_LO] = (uint8_t)(f & 0x0F);
    s[PS_TONE_HI] = (uint8_t)(f >> 4);
    if (code == 3) {
        ram[L_PSG2] &= (uint8_t)~CF_DAC;
        if ((ram[patch] & 3) == 3) {                             /* noise clocked by the third tone channel: take that channel */
            psg((uint8_t)(s[PS_TONE_LO] | 0xC0));
            psg(s[PS_TONE_HI]);
            ram[L_PSG2] = 0xA2;
            ram[L_PSG2 + CH_NOTE] = note;
            ram[L_PSG2 + CH_TRACK] = (uint8_t)t;
            ram[R_PSG_STATE + 2] = PREQ_SILENCE;
        }
        s[PS_TONE_LO] = ram[patch + 1];                          /* the noise control value */
    }
    s[PS_ATTACK] = ram[patch + 2];
    s[PS_SUSTAIN] = (uint8_t)(ram[patch + 3] << 4);
    s[PS_TARGET] = (uint8_t)(ram[patch + 4] << 4);
    s[PS_DECAY] = ram[patch + 5];
    s[PS_RELEASE] = ram[patch + 6];
    s[PS_REQUEST] |= PREQ_START;
}

/* 0x12D0: sampled voices */
static void note_on_dac(unsigned t, uint8_t note) {
    unsigned patch = patch_of(t), e = channel_single(L_DAC, t), n;
    uint32_t samples, start;
    uint8_t neg;
    if (!e) return;
    if (!(ram[e] & CF_FREE)) {
        dac.feeding = 0;
        if (!(ram[e] & CF_DAC)) key_off(ram[e] & CF_CODE);
    }
    channel_claim(e, t, note);
    ram[L_DAC] |= CF_DAC;
    n = (uint8_t)(note - 0x30);
    if (note < 0x30) n = (uint8_t)(n + 0x60);
    samples = ram24(R_SAMPLES);
    rom_copy(R_DAC_ENTRY, samples + n * 12u, 12);
    if (!ram16(R_DAC_ENTRY + 6)) { ram[L_DAC] = 0xC6; return; }
    if (ram[patch + 1] != 4) ram[R_DAC_ENTRY] = (uint8_t)((ram[R_DAC_ENTRY] & 0xF0) | ram[patch + 1]);
    dac.play = 0;
    neg = (uint8_t)(0u - (ram[R_DAC_ENTRY] & 0x0F));
    ym(0, 0x24, (uint8_t)(((neg >> 2) | ((neg & 0x80) ? 0xC0 : 0))));
    ym(0, 0x25, (uint8_t)(neg & 3));
    ym(0, 0x2B, 0x80);
    ym(0, 0x27, dac.reg27);
    ym(1, 0xB6, 0xC0);
    start = samples + ram24(R_DAC_ENTRY + 1) + ram16(R_DAC_ENTRY + 4);
    set24(R_DAC_PTR, start);
    set16(R_DAC_LEFT, ram16(R_DAC_ENTRY + 6));
    dac.refilling = 1;
    ram[R_DAC_WRITE] = 0;
    ram[R_DAC_STATE] = (ram[R_DAC_ENTRY] & 0x10) ? 5 : 4;
    dac_refill();
    dac.feeding = 1;
    dac.four_bit = (ram[R_DAC_ENTRY] & 0x80) != 0;
    if (dac.four_bit) dac.nibbles = 0xAA;
}

/* 0x15A9: the operator registers of an FM voice; carriers are attenuated by the volume */
static void write_voice_registers(int part, unsigned channel, unsigned voice, uint8_t carriers, uint8_t atten) {
    unsigned p;
    for (p = T_VOICE_REGS; ram[p]; p += 2) {
        uint8_t reg = (uint8_t)(ram[p] + channel), disp = ram[p + 1], value = 0;
        if (disp) {
            value = ram[voice + (disp & 0x7F)];
            if (disp & 0x80) {
                if (carriers & 1) {
                    uint8_t x = (uint8_t)(0x7F - value);
                    uint8_t scaled = (uint8_t)(multiply(atten, (uint8_t)(x << 1)) >> 8);
                    value = (uint8_t)(0x7F - (uint8_t)(x - scaled));
                }
                carriers >>= 1;
            }
        }
        ym(part, reg, value);
    }
}

/* 0x1408: FM voices */
static void note_on_fm(unsigned t, uint8_t note, uint8_t atten) {
    unsigned patch = patch_of(t), voice = patch + 1, e, code, channel;
    uint8_t mode = ram[patch + 2], carriers;
    uint16_t f = 0;
    int part = 0;
    e = (mode & 0x40) ? channel_single(L_FM3, t) : channel_find(L_FM, t);
    if (!e) return;
    if (!(ram[e] & CF_FREE)) key_off(ram[e] & CF_CODE);
    channel_claim(e, t, note);
    if (!(mode & 0x40)) f = note_frequency(0, note, t);
    code = ram[e] & CF_CODE;
    if (code == 2) {
        dac.reg27 = (uint8_t)(ram[voice + 1] | 0x15);
        ym(0, 0x27, (uint8_t)(ram[voice + 1] | 5));
    }
    channel = code;
    if (channel >= 3) { channel -= 4; part = 1; }
    if (ram[voice] & 0x08) ym(0, 0x22, ram[voice]);
    carriers = ram[T_CARRIERS + (ram[voice + 2] & 7)];
    write_voice_registers(part, channel, voice, carriers, atten);
    if (!(ram[voice + 1] & 0x40)) {
        ym(part, (uint8_t)(0xA4 + channel), (uint8_t)(f >> 8));
        ym(part, (uint8_t)(0xA0 + channel), (uint8_t)f);
    } else {                                                     /* channel 3 with a frequency per operator */
        static const uint8_t regs[8] = { 0xA6, 0xA2, 0xAC, 0xA8, 0xAD, 0xA9, 0xAE, 0xAA };
        unsigned i;
        for (i = 0; i < 8; i++) ym(0, regs[i], ram[voice + 0x1C + i]);
    }
    ym(0, 0x28, (uint8_t)((ram[voice + 0x24] << 4) | code));
}

/* 0x11DF */
static void note_on(unsigned t, uint8_t note) {
    uint8_t atten = (uint8_t)(ram[R_MASTER_ATTEN] + ram[track_at(t) + TK_ATTEN]);
    unsigned e;
    if (atten & 0x80) atten = 0x7F;
    dac_refill_check();
    timer_poll();
    switch (ram[patch_of(t)]) {
    case 0: note_on_fm(t, note, atten); break;
    case 1: note_on_dac(t, note); break;
    case 2: e = channel_find(L_PSG, t); if (e) note_on_psg(t, note, e); break;
    case 3: e = channel_single(L_NOISE, t); if (e) note_on_psg(t, note, e); break;
    }
}

/* 0x1833: releases the channel playing (track, note); returns its old flags, CH_END when there is none */
static uint8_t channel_release_note(unsigned list, unsigned t, uint8_t note) {
    unsigned e;
    for (e = list; ram[e] != CH_END; e += CH_SIZE) {
        uint8_t old = ram[e];
        if ((old & CF_FREE) || ram[e + CH_NOTE] != note || ram[e + CH_TRACK] != t) continue;
        if ((old & 0x27) != 0x26) ram[e] = (uint8_t)((old & 0x27) | CF_FREE | CF_RELEASING);
        return old;
    }
    return CH_END;
}
/* 0x1677: note off */
static void note_off(unsigned t, uint8_t note) {
    uint8_t f = channel_release_note(L_FM, t, note);
    if (f != CH_END) {
        if ((f & 0x27) == 0x26) dac_stop_loop();
        else key_off(f & CF_CODE);
        return;
    }
    f = channel_release_note(L_PSG, t, note);
    if (f == CH_END) f = channel_release_note(L_NOISE, t, note);
    if (f != CH_END) ram[R_PSG_STATE + (f & 3)] |= PREQ_RELEASE;
}

/* 0x7CD: gate and release times of the channels */
static void channel_tick_list(unsigned list, int is_psg) {
    unsigned e;
    for (e = list; ram[e] != CH_END; e += CH_SIZE) {
        uint8_t f = ram[e], code;
        if (!(ram[R_DUE] & ((f & CF_SFX) ? 1 : 2))) continue;
        if (f & CF_RELEASING) {
            if (--ram[e + CH_RELEASE] == 0) ram[e] = (uint8_t)(f & ~CF_RELEASING);
            continue;
        }
        if (!(f & CF_TIMED)) continue;
        code = f & CF_CODE;
        set16(e + CH_GATE, (uint16_t)(ram16(e + CH_GATE) + 1));
        if (ram16(e + CH_GATE)) continue;
        ram[e] &= (uint8_t)~(CF_TIMED | CF_SFX);
        if ((ram[e] & 0x2F) == 0x26) { dac_stop_loop(); continue; }
        ram[e] |= CF_RELEASING | CF_FREE;
        if (is_psg) ram[R_PSG_STATE + code] |= PREQ_RELEASE;
        else key_off(code);
    }
}
static void channel_tick(void) { channel_tick_list(L_FM, 0); channel_tick_list(L_PSG, 1); channel_tick_list(L_NOISE, 1); }

/* 0xD1B */
static void silence_stopped_list(unsigned list, int is_psg) {
    unsigned e;
    for (e = list; ram[e] != CH_END; e += CH_SIZE) {
        uint8_t f = ram[e], code;
        unsigned channel;
        int part = 0, op;
        if (ram[track_at(ram[e + CH_TRACK]) + TK_FLAGS] & TF_PLAYING) continue;
        code = f & CF_CODE;
        ram[e] = (uint8_t)(code | CF_FREE);
        ram[e + CH_GATE] = ram[e + CH_GATE + 1] = ram[e + CH_RELEASE] = 0;
        if (is_psg) { ram[R_PSG_STATE + code] = PREQ_SILENCE; continue; }
        if (f & CF_DAC) { dac.feeding = dac.refilling = 0; ym(0, 0x2B, 0); continue; }
        channel = code;
        if (channel >= 3) { channel -= 4; part = 1; }
        for (op = 0; op < 4; op++) ym(part, (uint8_t)(0x40 + 4 * op + channel), 0x7F);
        key_off(code);
    }
}
/* 0xCD2: silences the channels and envelopes of tracks that are no longer playing */
static void silence_stopped(void) {
    unsigned k;
    silence_stopped_list(L_FM, 0);
    silence_stopped_list(L_PSG, 1);
    silence_stopped_list(L_NOISE, 1);
    for (k = 0; !(ram[R_ENV + k] & 0x80); k++) {
        if (ram[R_ENV + k] & 0x40) continue;
        if (!(ram[track_at(ram[R_ENV + k] & 0x0F) + TK_FLAGS] & TF_PLAYING)) ram[R_ENV + k] |= 0x40;
    }
}

/* ---- voices, tempo, songs ---- */
/* 0x1710: copies the track's voice into its patch buffer */
static void patch_load(unsigned t) {
    uint32_t table = ram24(R_VOICES);
    uint8_t voice = ram[track_at(t) + TK_VOICE];
    rom_copy(patch_of(t), table + rom_word_le(table + 2u * voice), PATCH_SIZE);
}
/* 0xDF4 */
static void tempo_set(uint8_t v) { set16(R_TEMPO_STEP, (uint16_t)(((uint32_t)multiply(v, 0xDA) << 1) >> 8)); }

/* 0xBB6: gives free tracks to the streams of a song */
static void song_start(uint8_t id) {
    uint32_t table = ram24(R_SONGS), header;
    unsigned t, stream = 0, count;
    header = table + rom_word_le(table + 2u * id);
    count = rom_byte(header);
    if (!count) return;
    for (t = 0; t < TRACKS; t++) {
        unsigned tk = track_at(t);
        uint32_t offset;
        if (ram[tk + TK_FLAGS] & (TF_ACTIVE | TF_PROTECTED)) continue;
        ram[tk + TK_FLAGS] = TF_ACTIVE | TF_PLAYING;
        offset = rom_word_le(header + 1 + 3 * stream) | ((uint32_t)rom_byte(header + 3 + 3 * stream) << 16);
        set24(tk + TK_PTR, (table + offset) & 0xFFFFFF);
        set24(tk, 0xFFFFFF);
        set16(tk + TK_COUNT, 0xFFFF);
        ram[tk + TK_SONG] = id;
        ram[tk + TK_STREAM] = (uint8_t)stream;
        ram[tk + 0x10] = ram[tk + 0x13] = ram[tk + 0x16] = ram[tk + 0x19] = 0;
        ram[tk + TK_ENVELOPE] = ram[tk + TK_PRIORITY] = ram[tk + TK_ATTEN] = 0;
        ram[R_SWEEP_LO + t] = ram[R_SWEEP_HI + t] = ram[R_BEND_LO + t] = ram[R_BEND_HI + t] = 0;
        if (++stream == count) return;
    }
}
/* clears a track's flags and gate */
static void track_clear(unsigned tk) { ram[tk + TK_FLAGS] = 0; ram[tk + TK_GATE] = ram[tk + TK_GATE + 1] = 0; }
static int  track_unprotected(unsigned tk) { return (ram[tk + TK_FLAGS] & TF_ACTIVE) && !(ram[tk + TK_FLAGS] & TF_PROTECTED); }
/* 0xC77: stops song `id` (0xFF = every song) */
static void song_stop(uint8_t id) {
    unsigned t;
    for (t = 0; t < TRACKS; t++) {
        unsigned tk = track_at(t);
        if (track_unprotected(tk) && (id == 0xFF || id == ram[tk + TK_SONG])) track_clear(tk);
    }
    silence_stopped();
}
/* 0xCAA */
static void song_pause(uint8_t id) {
    unsigned t;
    for (t = 0; t < TRACKS; t++) {
        unsigned tk = track_at(t);
        if (track_unprotected(tk) && id == ram[tk + TK_SONG]) ram[tk + TK_FLAGS] &= (uint8_t)~TF_PLAYING;
    }
    silence_stopped();
}
/* 0xB50 */
static void songs_resume(void) {
    unsigned t;
    for (t = 0; t < TRACKS; t++) if (track_unprotected(track_at(t))) ram[track_at(t) + TK_FLAGS] |= TF_PLAYING;
}
/* 0xF2F (the part after the track number) */
static void bend_set(unsigned t, uint8_t lo, uint8_t hi) { ram[R_BEND_LO + t] = lo; ram[R_BEND_HI + t] = hi; mark_dirty(t); }

/* ---- song streams ---- */
/* 0x3EF (the 16 byte read cache only mirrors the ROM) */
static uint8_t stream_byte(unsigned tk) {
    uint32_t p = ram24(tk + TK_PTR);
    uint8_t v = rom_byte(p);
    set24(tk + TK_PTR, p + 1);
    return v;
}
/* 0x4E6: a time value: 6 bits per byte, continued while the top two bits repeat; negated. Returns the byte that ended it. */
static uint8_t stream_time(unsigned tk, uint8_t first, uint16_t *value) {
    uint16_t v = first & 0x3F;
    uint8_t b;
    for (;;) {
        b = stream_byte(tk);
        if ((b & 0xC0) != (first & 0xC0)) break;
        v = (uint16_t)((v << 6) | (b & 0x3F));
    }
    *value = (uint16_t)(0u - v);
    return b;
}

/* 0x4B4: runs a track's events until it has to wait */
static void track_update(unsigned t) {
    unsigned tk = track_at(t), i;
    uint8_t b, a;
    if (++ram[tk + TK_COUNT]) return;
    if (++ram[tk + TK_COUNT + 1]) return;
    for (;;) {
        a = stream_byte(tk);
        while (a & 0x80) {                                       /* 0x4C4: step time (0xC0) or gate time (0x80) */
            uint16_t v;
            unsigned at = (a & 0x40) ? tk + TK_STEP : tk + TK_GATE;
            a = stream_time(tk, a, &v);
            set16(at, v);
        }
        if (a < 0x60) {
            if (!(ram[tk + TK_FLAGS] & TF_MUTED)) note_on(t, a);
        } else switch (a - 0x60) {
        case 0x00: track_clear(tk); return;
        case 0x01: ram[tk + TK_VOICE] = stream_byte(tk); patch_load(t); break;
        case 0x02:
            ram[tk + TK_ENVELOPE] = stream_byte(tk);
            if (!(ram[tk + TK_FLAGS] & TF_ENVELOPE)) envelope_start(t, ram[tk + TK_ENVELOPE]);
            break;
        case 0x03: break;                                        /* rest */
        case 0x04:                                               /* loop start */
            for (i = tk + TK_LOOPS; ram[i]; i += 3) {}
            ram[i] = stream_byte(tk);
            ram[i + 1] = ram[tk + TK_PTR]; ram[i + 2] = ram[tk + TK_PTR + 1];
            continue;
        case 0x05: {                                             /* loop end */
            uint16_t current, saved;
            for (i = tk + TK_LOOPS_LAST; !ram[i]; i -= 3) {}
            if (ram[i] != 0x7F && --ram[i] == 0) continue;
            current = ram16(tk + TK_PTR); saved = ram16(i + 1);
            set16(tk + TK_PTR, saved);
            if (saved >= current) ram[tk + TK_PTR + 2]--;
            continue;
        }
        case 0x06: if (stream_byte(tk)) ram[tk + TK_FLAGS] |= TF_ENVELOPE; else ram[tk + TK_FLAGS] &= (uint8_t)~TF_ENVELOPE; break;
        case 0x07: if (stream_byte(tk)) ram[tk + TK_FLAGS] |= TF_NO_REUSE; else ram[tk + TK_FLAGS] &= (uint8_t)~TF_NO_REUSE; break;
        case 0x08: tempo_set((uint8_t)(stream_byte(tk) + 0x28)); break;
        case 0x09:                                               /* mute or unmute a sibling stream */
            b = stream_byte(tk);
            for (i = 0; i < TRACKS; i++) {
                unsigned other = track_at(i);
                if (!(ram[other + TK_FLAGS] & TF_ACTIVE) || ram[other + TK_SONG] != ram[tk + TK_SONG] || ram[other + TK_STREAM] != (b & 0x0F)) continue;
                if (b & 0x10) ram[other + TK_FLAGS] &= (uint8_t)~TF_MUTED;
                else ram[other + TK_FLAGS] |= TF_MUTED;
                break;
            }
            break;
        case 0x0A: ram[tk + TK_PRIORITY] = stream_byte(tk); break;
        case 0x0B: song_start(stream_byte(tk)); break;
        case 0x0C: {
            uint8_t lo = stream_byte(tk), hi = stream_byte(tk);
            bend_set(t, lo, hi);
            break;
        }
        case 0x0D: ram[tk + TK_FLAGS] |= TF_SFX; break;
        case 0x0E: b = stream_byte(tk); if (ram[patch_of(t)] == 1) ram[patch_of(t) + 1] = b; break;
        case 0x0F: {                                             /* jump */
            uint8_t lo = stream_byte(tk), hi = stream_byte(tk);
            set24(tk + TK_PTR, ram24(tk + TK_PTR) + lo + ((uint32_t)hi << 8) + ((hi & 0x80) ? 0xFF0000u : 0));
            continue;
        }
        case 0x10: b = stream_byte(tk); ram[R_VARS + b] = stream_byte(tk); break;
        case 0x11: {                                             /* skip forward when the test on a variable holds */
            uint8_t index = stream_byte(tk), op = stream_byte(tk), value = stream_byte(tk), var = ram[R_VARS + index];
            int skip;
            switch (op) {
            case 1:  skip = value == var; break;
            case 2:  skip = value >= var; break;
            case 3:  skip = value >  var; break;
            case 4:  skip = value <= var; break;
            case 5:  skip = value <  var; break;
            default: skip = value != var; break;
            }
            b = stream_byte(tk);
            if (skip) set24(tk + TK_PTR, ram24(tk + TK_PTR) + b);
            continue;
        }
        case 0x12: {
            uint8_t what = stream_byte(tk), arg = stream_byte(tk);
            switch (what) {
            case 0: song_stop(arg); break;
            case 1: song_pause(arg); break;
            case 2: songs_resume(); break;
            case 3: song_pause(ram[R_VARS]); break;
            case 4: ram[R_MASTER_ATTEN] = arg; break;
            case 5: ram[tk + TK_ATTEN] = arg; break;
            }
            break;
        }
        default: continue;
        }
        /* 0x522: wait the step time; a step of 0 goes straight on */
        if (ram16(tk + TK_STEP)) { set16(tk + TK_COUNT, ram16(tk + TK_STEP)); return; }
    }
}
/* 0x458 */
static void tracks_update(void) {
    unsigned t;
    for (t = 0; t < TRACKS; t++) {
        uint8_t f = ram[track_at(t) + TK_FLAGS];
        if (!(f & TF_PLAYING) || !(ram[R_DUE] & ((f & TF_SFX) ? 1 : 2))) continue;
        dac_refill_check();
        track_update(t);
    }
}

/* ---- commands (0x91F) ---- */
static void command(uint8_t op) {
    unsigned t, i, tk;
    uint8_t a, b, c;
    switch (op) {
    case 0x00: t = ring_read() & 0x0F; note_on(t, ring_read()); break;
    case 0x01: t = ring_read(); note_off(t, ring_read()); break;
    case 0x02: t = ring_read() & 0x0F; ram[track_at(t) + TK_VOICE] = ring_read(); patch_load(t); break;
    case 0x03:
        a = ring_read();
        for (i = 0; i < TRACKS; i++) if (ram[track_at(i) + TK_VOICE] == a) patch_load(i);
        break;
    case 0x04: t = ring_read() & 0x0F; a = ring_read(); b = ring_read(); bend_set(t, a, b); break;
    case 0x05: tempo_set(ring_read()); break;
    case 0x06:
        t = ring_read() & 0x0F; tk = track_at(t);
        ram[tk + TK_ENVELOPE] = a = ring_read();
        if (!(ram[tk + TK_FLAGS] & TF_ENVELOPE)) envelope_start(t, a);
        break;
    case 0x07:
        tk = track_at(ring_read() & 0x0F);
        if (ring_read()) ram[tk + TK_FLAGS] |= TF_ENVELOPE; else ram[tk + TK_FLAGS] &= (uint8_t)~TF_ENVELOPE;
        break;
    case 0x0B: for (i = 0; i < 12; i++) ram[R_VOICES + i] = ring_read(); break;
    case 0x0C:
        for (i = 0; i < TRACKS; i++) ram[track_at(i) + TK_FLAGS] &= (uint8_t)~TF_PLAYING;
        silence_stopped();
        break;
    case 0x0D: songs_resume(); break;
    case 0x0E:
        tk = track_at(ring_read() & 0x0F);
        if (ring_read()) ram[tk + TK_FLAGS] |= TF_NO_REUSE; else ram[tk + TK_FLAGS] &= (uint8_t)~TF_NO_REUSE;
        break;
    case 0x10: song_start(ring_read()); break;
    case 0x12: song_stop(ring_read()); break;
    case 0x14: tk = track_at(ring_read() & 0x0F); ram[tk + TK_PRIORITY] = ring_read(); break;
    case 0x16:
        for (i = 0; i < TRACKS; i++) track_clear(track_at(i));
        silence_stopped();
        break;
    case 0x17:
        a = ring_read(); b = ring_read(); c = ring_read();
        for (i = 0; i < TRACKS; i++) {
            tk = track_at(i);
            if (!(ram[tk + TK_FLAGS] & TF_ACTIVE) || ram[tk + TK_SONG] != a || ram[tk + TK_STREAM] != b) continue;
            if (c & 1) ram[tk + TK_FLAGS] |= TF_MUTED; else ram[tk + TK_FLAGS] &= (uint8_t)~TF_MUTED;
        }
        break;
    case 0x1A: t = ring_read() & 0x0F; a = ring_read(); if (ram[patch_of(t)] == 1) ram[patch_of(t) + 1] = a; break;
    case 0x1B: a = ring_read(); ram[R_VARS + a] = ring_read(); break;
    case 0x1C: ram[track_at(ring_read() & 0x0F) + TK_FLAGS] |= TF_PROTECTED; break;
    case 0x1D: ram[track_at(ring_read() & 0x0F) + TK_FLAGS] &= (uint8_t)~TF_PROTECTED; break;
    case 0x1E:
        a = ring_read(); b = ring_read();
        for (i = 0; i < TRACKS; i++) {
            tk = track_at(i);
            if ((ram[tk + TK_FLAGS] & TF_ACTIVE) && ram[tk + TK_SONG] == a && ram[tk + TK_STREAM] == b) break;
        }
        a = ring_read(); b = ring_read();
        if (i < TRACKS) bend_set(i, a, b);
        break;
    case 0x1F: tk = track_at(ring_read() & 0x0F); ram[tk + TK_ATTEN] = ring_read(); break;
    case 0x20: ram[R_MASTER_ATTEN] = ring_read(); break;
    }
}

/* 0x88A */
void audio_driver_init(const uint8_t *rom_image, size_t len, const AudioChips *out) {
    unsigned i;
    rom = rom_image; rom_len = len; chips = *out;
    memset(ram, 0, sizeof ram);
    rom_copy(0, ROM_DRIVER, DRIVER_SIZE);
    memset(&dac, 0, sizeof dac);
    dac.reg27 = 0x15;
    waiting = 0;
    psg(0x9F); psg(0xBF); psg(0xDF); psg(0xFF);
    for (i = 0; i < TRACKS; i++) ram[patch_of(i)] = 0xFF;
}

/* C only: the 68000 reads this straight from Z80 RAM */
uint8_t audio_driver_var(uint8_t index) { return ram[R_VARS + index]; }

/* 0x38: `ld (0x3E),sp` leaves a non-zero byte in the flag */
void audio_driver_vblank(void) { set16(R_VBLANK_SP, 0x1B1E); }

/* C only: how many argument bytes each command reads */
static unsigned argument_count(uint8_t op) {
    static const uint8_t count[0x21] = { [0x00] = 2, [0x01] = 2, [0x02] = 2, [0x03] = 1, [0x04] = 3, [0x05] = 1, [0x06] = 2, [0x07] = 2, [0x0B] = 12,
        [0x0E] = 2, [0x10] = 1, [0x12] = 1, [0x14] = 2, [0x17] = 3, [0x1A] = 2, [0x1B] = 2, [0x1C] = 1, [0x1D] = 1, [0x1E] = 4, [0x1F] = 2, [0x20] = 1 };
    return op < 0x21 ? count[op] : 0;
}
/* C only: the command at the front of the ring has not arrived in full. The driver then spins in its ring read (0x1D3) doing nothing but
 * feeding the DAC. This happens in the game: ROM 0x72AFE sends command 0x0E with one of its two bytes. */
static int command_incomplete(void) {
    unsigned have = (unsigned)(ram[R_CMD_WRITE] - ram[R_CMD_READ]) & 0x3F;
    if (!have || ram[R_RING + ram[R_CMD_READ]] != 0xFF) return 0;
    return have < 2 || have < 2 + argument_count(ram[R_RING + ((ram[R_CMD_READ] + 1) & 0x3F)]);
}
static void command_poll(void) {
    if (ring_empty() || (waiting = command_incomplete()) != 0) return;
    if (ring_read() == 0xFF) command(ring_read());
}

/* 0x8BE */
void audio_driver_run(void) {
    uint8_t due = 0;
    if (waiting) { dac_refill_check(); command_poll(); return; }
    timer_poll();
    dac_refill_check();
    timer_poll();
    if (ram[R_VBLANKS]) { ram[R_VBLANKS]--; psg_envelope_update(); timer_poll(); due = 1; }
    if (ram[R_TEMPO_TICKS]) { ram[R_TEMPO_TICKS]--; due |= 2; }
    if (due) {
        ram[R_DUE] = due;
        envelope_tick(); timer_poll();
        channel_tick(); timer_poll();
        tracks_update(); timer_poll();
    }
    chip_flush();
    command_poll();
}

void audio_driver_run_until_idle(void) {
    do audio_driver_run();
    while (!waiting && (!ring_empty() || ram[R_VBLANKS] || ram[R_TEMPO_TICKS] || ram[R_VBLANK_FLAG]));
}
