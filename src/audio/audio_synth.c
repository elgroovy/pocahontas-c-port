/* C only: YM2612 (FM + DAC) and SN76489 (PSG) models at register level. Not modelled: the chip timers (the driver port clocks the DAC itself),
 * the DAC ladder distortion, operator pipeline delays and the console's output filter. LFO pitch depth is computed from its value in cents. */
#include "audio_synth.h"
#include <math.h>
#include <string.h>

enum { EG_ATTACK, EG_DECAY, EG_SUSTAIN, EG_RELEASE };
typedef struct Operator {
    uint8_t dt, mul, tl, ks, ar, am, d1r, d2r, d1l, rr, ssg;
    uint32_t phase;                     /* 20 bits, the top 10 address the sine */
    int att;                            /* envelope attenuation, 0..0x3FF */
    int stage, key, inverted;
} Operator;
typedef struct Channel {
    Operator op[4];                     /* in the chip's own numbering: operator 1 first */
    uint16_t fnum; uint8_t block, latch;
    uint8_t algorithm, feedback, left, right, ams, pms;
    int fb[2];
} Channel;

static Channel  ch[6];
static uint16_t ch3_fnum[3]; static uint8_t ch3_block[3], ch3_latch, ch3_mode;
static uint8_t  dac_value, dac_on;
static uint8_t  lfo_on, lfo_rate; static unsigned lfo_count, lfo_step;
static unsigned eg_divider, eg_counter;

static uint16_t log_sine[256], power[256];

/* ---- PSG ---- */
static struct {
    uint16_t period[3]; uint8_t volume[4], noise, latch;
    int counter[4], out[4];
    uint16_t lfsr;
    double clock;                       /* PSG ticks owed to the next samples */
} sn;
static int psg_level[16];

static const uint8_t detune[3][32] = {
    { 0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,8,8 },
    { 1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,16,16,16 },
    { 2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,17,19,20,22,22,22,22 },
};

static void tables(void) {
    int i;
    for (i = 0; i < 256; i++) {
        log_sine[i] = (uint16_t)floor(-log2(sin((i + 0.5) * 3.14159265358979323846 / 512.0)) * 256.0 + 0.5);
        power[i] = (uint16_t)floor((pow(2.0, i / 256.0) - 1.0) * 1024.0 + 0.5);
    }
    for (i = 0; i < 15; i++) psg_level[i] = (int)(2600.0 * pow(10.0, -i / 10.0) + 0.5);   /* 2 dB steps */
    psg_level[15] = 0;
}

void audio_synth_reset(void) {
    int i, j;
    tables();
    memset(ch, 0, sizeof ch);
    for (i = 0; i < 6; i++) {
        ch[i].left = ch[i].right = 1;
        for (j = 0; j < 4; j++) { ch[i].op[j].att = 0x3FF; ch[i].op[j].stage = EG_RELEASE; }
    }
    memset(ch3_fnum, 0, sizeof ch3_fnum); memset(ch3_block, 0, sizeof ch3_block);
    ch3_latch = ch3_mode = dac_on = lfo_on = lfo_rate = 0; dac_value = 0x80;
    lfo_count = lfo_step = eg_divider = eg_counter = 0;
    memset(&sn, 0, sizeof sn);
    for (i = 0; i < 4; i++) sn.volume[i] = 15;
    sn.lfsr = 0x8000;
}

static int keycode(unsigned fnum, unsigned block) {
    unsigned f11 = (fnum >> 10) & 1, rest = (fnum >> 7) & 7;
    return (int)((block << 2) | (f11 << 1) | (f11 ? rest != 0 : rest == 7));
}
static void op_frequency(int c, int o, unsigned *fnum, unsigned *block) {
    if (c == 2 && ch3_mode && o != 3) {                      /* channel 3 special mode: registers A9, AA, A8 for operators 1-3 */
        static const int slot[3] = { 1, 2, 0 };
        *fnum = ch3_fnum[slot[o]]; *block = ch3_block[slot[o]];
    } else { *fnum = ch[c].fnum; *block = ch[c].block; }
}
static int rate_of(const Operator *p, int rate, int kc) {
    int r;
    if (!rate) return 0;
    r = 2 * rate + (kc >> (3 - p->ks));
    return r > 63 ? 63 : r;
}
static void key_on(Operator *p, int kc) {
    if (p->key) return;
    p->key = 1; p->phase = 0; p->inverted = 0;
    p->stage = EG_ATTACK;
    if (rate_of(p, p->ar, kc) >= 62) { p->att = 0; p->stage = EG_DECAY; }
}
static void key_off(Operator *p) {
    if (!p->key) return;
    p->key = 0;
    if ((p->ssg & 8) && (p->inverted ^ ((p->ssg >> 2) & 1))) p->att = (0x200 - p->att) & 0x3FF;
    p->stage = EG_RELEASE;
}

void audio_synth_ym_write(int part, uint8_t reg, uint8_t value) {
    static const int op_of_slot[4] = { 0, 2, 1, 3 };          /* register offsets +0,+4,+8,+C are operators 1,3,2,4 */
    int low = reg & 3, c = low + (part ? 3 : 0);
    Operator *p;
    if (reg < 0x30) {
        if (part) return;
        switch (reg) {
        case 0x22: lfo_on = (value >> 3) & 1; lfo_rate = value & 7; if (!lfo_on) lfo_count = lfo_step = 0; break;
        case 0x27: ch3_mode = (value >> 6) != 0; break;
        case 0x28: {
            int o, n = value & 3, kc;
            unsigned fnum, block;
            if (n == 3) return;
            n += (value & 4) ? 3 : 0;
            for (o = 0; o < 4; o++) {
                op_frequency(n, o, &fnum, &block);
                kc = keycode(fnum, block);
                if (value & (0x10 << o)) key_on(&ch[n].op[o], kc); else key_off(&ch[n].op[o]);
            }
            break; }
        case 0x2A: dac_value = value; break;
        case 0x2B: dac_on = value >> 7; break;
        }
        return;
    }
    if (low == 3) return;
    if (reg < 0xA0) {
        p = &ch[c].op[op_of_slot[(reg >> 2) & 3]];
        switch (reg & 0xF0) {
        case 0x30: p->dt = (value >> 4) & 7; p->mul = value & 15; break;
        case 0x40: p->tl = value & 127; break;
        case 0x50: p->ks = value >> 6; p->ar = value & 31; break;
        case 0x60: p->am = value >> 7; p->d1r = value & 31; break;
        case 0x70: p->d2r = value & 31; break;
        case 0x80: p->d1l = value >> 4; p->rr = value & 15; break;
        case 0x90: p->ssg = value & 15; break;
        }
        return;
    }
    switch (reg & 0xFC) {
    case 0xA0: ch[c].fnum = (uint16_t)(((ch[c].latch & 7) << 8) | value); ch[c].block = (ch[c].latch >> 3) & 7; break;
    case 0xA4: ch[c].latch = value & 0x3F; break;
    case 0xA8: if (!part) { ch3_fnum[low] = (uint16_t)(((ch3_latch & 7) << 8) | value); ch3_block[low] = (ch3_latch >> 3) & 7; } break;
    case 0xAC: if (!part) ch3_latch = value & 0x3F; break;
    case 0xB0: ch[c].algorithm = value & 7; ch[c].feedback = (value >> 3) & 7; break;
    case 0xB4: ch[c].left = value >> 7; ch[c].right = (value >> 6) & 1; ch[c].ams = (value >> 4) & 3; ch[c].pms = value & 7; break;
    }
}

void audio_synth_psg_write(uint8_t value) {
    int reg;
    if (value & 0x80) sn.latch = (value >> 4) & 7;
    reg = sn.latch;
    if (reg & 1) sn.volume[reg >> 1] = value & 15;
    else if (reg == 6) { sn.noise = value & 7; sn.lfsr = 0x8000; }
    else {
        uint16_t *p = &sn.period[reg >> 1];
        if (value & 0x80) *p = (uint16_t)((*p & 0x3F0) | (value & 15));
        else *p = (uint16_t)((*p & 0x00F) | ((value & 0x3F) << 4));
    }
}

/* ---- envelope ---- */
static int eg_increment(int rate, unsigned counter) {
    static const uint8_t low[4][8] = { {0,1,0,1,0,1,0,1}, {0,1,0,1,1,1,0,1}, {0,1,1,1,0,1,1,1}, {0,1,1,1,1,1,1,1} };
    static const uint8_t high[4][8] = { {1,1,1,1,1,1,1,1}, {1,1,1,2,1,1,1,2}, {1,2,1,2,1,2,1,2}, {1,2,2,2,1,2,2,2} };
    int shift = 11 - (rate >> 2);
    if (rate < 2) return 0;
    if (shift < 0) shift = 0;
    if (counter & ((1u << shift) - 1)) return 0;
    if (rate < 48) return low[rate & 3][(counter >> shift) & 7];
    if (rate >= 60) return 8;
    return high[rate & 3][counter & 7] << ((rate - 48) >> 2);
}
static void eg_step(Operator *p, int kc) {
    int sustain = (p->d1l == 15 ? 31 : p->d1l) << 5, rate, inc;
    switch (p->stage) {
    case EG_ATTACK: rate = rate_of(p, p->ar, kc); break;
    case EG_DECAY: rate = rate_of(p, p->d1r, kc); break;
    case EG_SUSTAIN: rate = rate_of(p, p->d2r, kc); break;
    default: rate = rate_of(p, p->rr * 2 + 1, kc); break;
    }
    if (p->stage == EG_DECAY && p->att >= sustain) p->stage = EG_SUSTAIN;
    inc = eg_increment(rate, eg_counter);
    if (!inc) return;
    if (p->stage == EG_ATTACK) {
        if (rate < 62) p->att += (~p->att * inc) >> 4;
        if (p->att <= 0) { p->att = 0; p->stage = EG_DECAY; }
        return;
    }
    if (p->ssg & 8) { if (p->att >= 0x200) return; inc *= 4; }
    p->att += inc;
    if (p->att > 0x3FF) p->att = 0x3FF;
}
/* the repeating / alternating shapes of register 0x90 */
static void ssg_update(Operator *p, int kc) {
    if (!(p->ssg & 8) || p->att < 0x200 || !p->key) return;
    if (p->ssg & 1) {                                          /* hold */
        if (p->ssg & 2) p->inverted = 1;
        if (p->stage != EG_ATTACK && !(p->inverted ^ ((p->ssg >> 2) & 1))) p->att = 0x3FF;
    } else {
        if (p->ssg & 2) p->inverted ^= 1; else p->phase = 0;
        if (p->stage != EG_ATTACK) {
            p->stage = EG_ATTACK;
            if (rate_of(p, p->ar, kc) >= 62) { p->att = 0; p->stage = EG_DECAY; }
        }
    }
}

/* ---- phase and output ---- */
static void phase_step(int c, int o) {
    static const double cents[8] = { 0, 3.4, 6.7, 10, 14, 20, 40, 80 };
    Operator *p = &ch[c].op[o];
    unsigned fnum, block;
    uint32_t inc;
    int kc, f, d;
    op_frequency(c, o, &fnum, &block);
    kc = keycode(fnum, block);
    f = (int)fnum << 1;
    if (lfo_on && ch[c].pms) {
        int q = (int)(lfo_step >> 2), tri = q < 8 ? q : q < 16 ? 15 - q : q < 24 ? -(q - 16) : -(31 - q);
        f += (int)(f * (pow(2.0, cents[ch[c].pms] * tri / 7.0 / 1200.0) - 1.0));
    }
    inc = (((uint32_t)f & 0xFFF) << block) >> 2;
    d = (p->dt & 3) ? detune[(p->dt & 3) - 1][kc] : 0;
    inc = (p->dt & 4) ? inc - (uint32_t)d : inc + (uint32_t)d;
    inc &= 0x1FFFF;
    inc = p->mul ? inc * p->mul : inc >> 1;
    p->phase = (p->phase + inc) & 0xFFFFF;
}
/* one operator's signed 14 bit output; `modulation` is added to the 10 bit phase */
static int op_output(const Operator *p, int modulation, int am) {
    int phase = (int)(p->phase >> 10) + modulation, att = p->att, level, v;
    if ((p->ssg & 8) && p->stage != EG_RELEASE && (p->inverted ^ ((p->ssg >> 2) & 1))) att = (0x200 - att) & 0x3FF;
    att += (p->tl << 3) + (p->am ? am : 0);
    if (att > 0x3FF) att = 0x3FF;
    level = log_sine[(phase & 0x100) ? (~phase & 0xFF) : (phase & 0xFF)] + (att << 2);
    if (level >= 0x1A00) return 0;
    v = ((power[~level & 0xFF] | 0x400) << 2) >> (level >> 8);
    return (phase & 0x200) ? -v : v;
}
static int channel_output(Channel *c, int am) {
    Operator *p = c->op;
    int o1, o2, o3, o4, out;
    o1 = op_output(&p[0], c->feedback ? (c->fb[0] + c->fb[1]) >> (10 - c->feedback) : 0, am);
    c->fb[0] = c->fb[1]; c->fb[1] = o1;
#define MOD(x) ((x) >> 1)
    switch (c->algorithm) {
    case 0: o2 = op_output(&p[1], MOD(o1), am); o3 = op_output(&p[2], MOD(o2), am); out = op_output(&p[3], MOD(o3), am); break;
    case 1: o2 = op_output(&p[1], 0, am); o3 = op_output(&p[2], MOD(o1 + o2), am); out = op_output(&p[3], MOD(o3), am); break;
    case 2: o2 = op_output(&p[1], 0, am); o3 = op_output(&p[2], MOD(o2), am); out = op_output(&p[3], MOD(o1 + o3), am); break;
    case 3: o2 = op_output(&p[1], MOD(o1), am); o3 = op_output(&p[2], 0, am); out = op_output(&p[3], MOD(o2 + o3), am); break;
    case 4: o2 = op_output(&p[1], MOD(o1), am); o3 = op_output(&p[2], 0, am); o4 = op_output(&p[3], MOD(o3), am); out = o2 + o4; break;
    case 5: o2 = op_output(&p[1], MOD(o1), am); o3 = op_output(&p[2], MOD(o1), am); o4 = op_output(&p[3], MOD(o1), am); out = o2 + o3 + o4; break;
    case 6: o2 = op_output(&p[1], MOD(o1), am); o3 = op_output(&p[2], 0, am); o4 = op_output(&p[3], 0, am); out = o2 + o3 + o4; break;
    default: o2 = op_output(&p[1], 0, am); o3 = op_output(&p[2], 0, am); o4 = op_output(&p[3], 0, am); out = o1 + o2 + o3 + o4; break;
    }
#undef MOD
    return out > 8191 ? 8191 : out < -8192 ? -8192 : out;
}

static void noise_shift(void) {
    unsigned in = (sn.noise & 4) ? ((sn.lfsr ^ (sn.lfsr >> 3)) & 1) : (sn.lfsr & 1);    /* white or periodic */
    sn.lfsr = (uint16_t)((sn.lfsr >> 1) | (in << 15));
}
static int psg_sample(void) {
    int i, sum = 0;
    sn.clock += 3579545.0 / 16.0 / AUDIO_SYNTH_RATE;
    while (sn.clock >= 1.0) {
        sn.clock -= 1.0;
        for (i = 0; i < 3; i++)
            if (--sn.counter[i] <= 0) {
                sn.counter[i] = sn.period[i] ? sn.period[i] : 1;
                sn.out[i] ^= 1;
                if (i == 2 && (sn.noise & 3) == 3 && sn.out[2]) noise_shift();
            }
        if ((sn.noise & 3) != 3 && --sn.counter[3] <= 0) {
            sn.counter[3] = 0x10 << (sn.noise & 3);
            sn.out[3] ^= 1;
            if (sn.out[3]) noise_shift();
        }
    }
    for (i = 0; i < 3; i++) sum += sn.out[i] || sn.period[i] < 2 ? psg_level[sn.volume[i]] : -psg_level[sn.volume[i]];
    sum += (sn.lfsr & 1) ? psg_level[sn.volume[3]] : -psg_level[sn.volume[3]];
    return sum / 2;
}

void audio_synth_sample(int *left, int *right) {
    static const unsigned lfo_period[8] = { 108, 77, 71, 67, 62, 44, 8, 5 };
    static const int am_shift[4] = { 8, 3, 1, 0 };
    int c, o, l = 0, r = 0, am = 0, eg_now = 0, psg;
    if (lfo_on) {
        if (++lfo_count >= lfo_period[lfo_rate]) { lfo_count = 0; lfo_step = (lfo_step + 1) & 127; }
        am = (int)((lfo_step < 64 ? lfo_step ^ 63 : lfo_step & 63) << 1);
    }
    if (++eg_divider == 3) { eg_divider = 0; if (++eg_counter == 4096) eg_counter = 1; eg_now = 1; }
    for (c = 0; c < 6; c++) {
        int out;
        for (o = 0; o < 4; o++) {
            Operator *p = &ch[c].op[o];
            unsigned fnum, block;
            op_frequency(c, o, &fnum, &block);
            ssg_update(p, keycode(fnum, block));
            if (eg_now) eg_step(p, keycode(fnum, block));
            phase_step(c, o);
        }
        out = channel_output(&ch[c], am >> am_shift[ch[c].ams]);
        if (c == 5 && dac_on) out = ((int)dac_value - 128) * 64;
        if (ch[c].left) l += out;
        if (ch[c].right) r += out;
    }
    psg = psg_sample();
    *left = l * 2 / 3 + psg;
    *right = r * 2 / 3 + psg;
}
