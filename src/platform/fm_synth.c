/* Approximate YM2612-style FM voice renderer.  Not cycle exact: envelopes use simple dB ramps, no detune/SSG-EG. */
#include <math.h>
#include <string.h>
#include "fm_synth.h"

#define NCH 6
enum { ATTACK, DECAY, SUSTAIN, RELEASE, OFF };

typedef struct { double phase, att, out1, out2; int stage; } Op;
typedef struct {
    uint8_t voice[32];
    int algo, fb, on;
    double freq;
    Op op[4];
} Chan;

static Chan g_ch[NCH];
static double g_rate = 44100.0;

static double rate_db_per_sec(int r)            /* r = 2*R(+...) 0..63 -> dB per second over the 96 dB range */
{
    if (r <= 0) return 0.0;
    return 96.0 / (12.0 * pow(2.0, -r / 6.0));
}

/* slot -> operator: register order is S1, S3, S2, S4 */
static const int k_slot_op[4] = { 0, 2, 1, 3 };

static int vp(const Chan *c, int group, int op)    /* voice parameter of operator `op` (1..4 = idx 0..3) */
{
    int slot = 0;
    for (int s = 0; s < 4; s++) if (k_slot_op[s] == op) slot = s;
    return c->voice[group * 4 + slot];
}

static void on_note_on(void *ctx, int t, int fnum, int block, int level, int voice)
{
    (void)ctx; (void)level; (void)voice;
    if (t < 0 || t >= NCH) return;
    Chan *c = &g_ch[t];
    c->freq = fnum * 53267.0 / (double)(1 << (21 - block)) * 0.5;       /* 0.5: MUL 1 plays the fundamental */
    c->on = 1;
    for (int i = 0; i < 4; i++) {
        if (c->op[i].stage == OFF) c->op[i].att = 96.0;
        c->op[i].phase = 0; c->op[i].stage = ATTACK; c->op[i].out1 = c->op[i].out2 = 0;
    }
}
static void on_note_off(void *ctx, int t)
{
    (void)ctx;
    if (t < 0 || t >= NCH) return;
    g_ch[t].on = 0;
    for (int i = 0; i < 4; i++) if (g_ch[t].op[i].stage != OFF) g_ch[t].op[i].stage = RELEASE;
}
static void on_voice(void *ctx, int t, int v, const uint8_t *v32)
{
    (void)ctx; (void)v;
    if (t >= 0 && t < NCH) memcpy(g_ch[t].voice, v32, 32);
}
static void on_effect(void *ctx, int t, int cmd, const uint8_t *p, int n)
{
    (void)ctx;
    if (cmd == 0xD4 && n >= 1 && t >= 0 && t < NCH) { g_ch[t].algo = p[0] & 7; g_ch[t].fb = (p[0] >> 3) & 7; }
}
static void on_pitch(void *ctx, int t, int fnum, int block)
{
    (void)ctx;
    if (t >= 0 && t < NCH) g_ch[t].freq = fnum * 53267.0 / (double)(1 << (21 - block)) * 0.5;
}

static const AudioSink k_sink = { on_note_on, on_note_off, on_voice, on_effect, on_pitch, 0 };
const AudioSink *fm_sink(void) { return &k_sink; }

void fm_init(int rate)
{
    g_rate = rate;
    memset(g_ch, 0, sizeof g_ch);
    for (int i = 0; i < NCH; i++) { g_ch[i].algo = 0; g_ch[i].fb = 5; for (int k = 0; k < 4; k++) { g_ch[i].op[k].stage = OFF; g_ch[i].op[k].att = 96.0; } }
}

/* advance one operator's envelope and return its amplitude 0..1 */
static double env_step(Chan *c, int k)
{
    Op *o = &c->op[k];
    int ar = vp(c, 2, k) & 31, d1r = vp(c, 3, k) & 31, d2r = vp(c, 4, k) & 31;
    int sl = vp(c, 5, k) >> 4, rr = vp(c, 5, k) & 15, tl = vp(c, 1, k) & 127;
    double dt = 1.0 / g_rate, sl_db = sl == 15 ? 93.0 : sl * 3.0;
    switch (o->stage) {
    case ATTACK:
        if (ar == 0) break;
        o->att -= (o->att + 0.5) * (1.0 - exp(-dt * (2 * ar) * 3.0)) * 1.2;
        if (ar >= 30 || o->att <= 0.3) { o->att = 0; o->stage = DECAY; }
        break;
    case DECAY:
        o->att += rate_db_per_sec(2 * d1r) * dt;
        if (o->att >= sl_db) { o->att = sl_db; o->stage = SUSTAIN; }
        break;
    case SUSTAIN:
        o->att += rate_db_per_sec(2 * d2r) * dt;
        break;
    case RELEASE:
        o->att += rate_db_per_sec(2 * rr + 1) * dt;
        break;
    default: break;
    }
    if (o->att >= 96.0) { o->att = 96.0; if (o->stage == RELEASE || o->stage == SUSTAIN) o->stage = OFF; }
    if (o->stage == OFF && !c->on) return 0.0;
    return pow(10.0, -(o->att + tl * 0.75) / 20.0);
}

static double op_out(Chan *c, int k, double mod)
{
    static const double mulv[16] = { 0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    Op *o = &c->op[k];
    double amp = env_step(c, k);
    o->phase += c->freq * mulv[vp(c, 0, k) & 15] * 2.0 / g_rate;     /* *2 undoes the 0.5 above */
    if (o->phase >= 1.0) o->phase -= floor(o->phase);
    return sin(o->phase * 6.283185307 + mod) * amp;
}

static double chan_sample(Chan *c)
{
    const double B = 6.283185307;               /* modulation depth in radians per unit output */
    static const double fbk[8] = { 0, 1 / 16.0, 1 / 8.0, 1 / 4.0, 1 / 2.0, 1, 2, 4 };
    double fb = c->fb ? (c->op[0].out1 + c->op[0].out2) * 0.5 * fbk[c->fb] * 3.14159 : 0.0;
    double o1 = op_out(c, 0, fb);
    c->op[0].out2 = c->op[0].out1; c->op[0].out1 = o1;
    double o2, o3, o4;
    switch (c->algo) {
    case 0: o2 = op_out(c, 1, o1 * B); o3 = op_out(c, 2, o2 * B); o4 = op_out(c, 3, o3 * B); return o4;
    case 1: o2 = op_out(c, 1, 0);      o3 = op_out(c, 2, (o1 + o2) * B); o4 = op_out(c, 3, o3 * B); return o4;
    case 2: o2 = op_out(c, 1, 0);      o3 = op_out(c, 2, o2 * B); o4 = op_out(c, 3, (o1 + o3) * B); return o4;
    case 3: o2 = op_out(c, 1, o1 * B); o3 = op_out(c, 2, 0);     o4 = op_out(c, 3, (o2 + o3) * B); return o4;
    case 4: o2 = op_out(c, 1, o1 * B); o3 = op_out(c, 2, 0);     o4 = op_out(c, 3, o3 * B); return o2 + o4;
    case 5: o2 = op_out(c, 1, o1 * B); o3 = op_out(c, 2, o1 * B); o4 = op_out(c, 3, o1 * B); return o2 + o3 + o4;
    case 6: o2 = op_out(c, 1, o1 * B); o3 = op_out(c, 2, 0);     o4 = op_out(c, 3, 0);      return o2 + o3 + o4;
    default: o2 = op_out(c, 1, 0);     o3 = op_out(c, 2, 0);     o4 = op_out(c, 3, 0);      return o1 + o2 + o3 + o4;
    }
}

void fm_render(int16_t *out, int frames)
{
    for (int i = 0; i < frames; i++) {
        double m = 0;
        for (int c = 0; c < NCH; c++) {
            Chan *ch = &g_ch[c];
            int live = 0;
            for (int k = 0; k < 4; k++) if (ch->op[k].stage != OFF) live = 1;
            if (live) m += chan_sample(ch);
        }
        m *= 0.45;
        if (m > 1) m = 1; else if (m < -1) m = -1;
        out[i] = (int16_t)(m * 30000.0);
    }
}
