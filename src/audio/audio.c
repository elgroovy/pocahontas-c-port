/* C only: glue between the driver port and the chip models: the driver's timing and resampling to the output rate. */
#include "audio.h"
#include "audio_driver.h"
#include "audio_synth.h"

enum { VBLANK_HZ = 60 };

static unsigned rate, vblank_phase, dac_phase, out_phase;
static int previous[2], current[2];

static void ym_write(void *ctx, int part, uint8_t reg, uint8_t value) { (void)ctx; audio_synth_ym_write(part, reg, value); }
static void psg_write(void *ctx, uint8_t value) { (void)ctx; audio_synth_psg_write(value); }

void audio_machine_init(const uint8_t *rom, size_t rom_len, unsigned output_rate) {
    static const AudioChips chips = { ym_write, psg_write, 0 };
    rate = output_rate;
    vblank_phase = dac_phase = out_phase = 0;
    previous[0] = previous[1] = current[0] = current[1] = 0;
    audio_synth_reset();
    audio_driver_init(rom, rom_len, &chips);
    audio_driver_run_until_idle();
}

void audio_send(const uint8_t *bytes, int count) {
    if (!rate) return;
    while (count-- > 0) audio_driver_send(*bytes++);
    audio_driver_run_until_idle();
}

uint8_t audio_var(uint8_t index) { return rate ? audio_driver_var(index) : 0; }

/* one sample at the chip's own rate, with the events that fall on it */
static void native_sample(void) {
    unsigned dac_rate;
    vblank_phase += VBLANK_HZ;
    if (vblank_phase >= AUDIO_SYNTH_RATE) {
        vblank_phase -= AUDIO_SYNTH_RATE;
        audio_driver_vblank();
        audio_driver_run_until_idle();
    }
    dac_rate = audio_driver_dac_rate();
    if (!dac_rate) dac_phase = 0;
    else for (dac_phase += dac_rate; dac_phase >= AUDIO_SYNTH_RATE; dac_phase -= AUDIO_SYNTH_RATE) audio_driver_dac_step();
    previous[0] = current[0]; previous[1] = current[1];
    audio_synth_sample(&current[0], &current[1]);
}

void audio_render(int16_t *out, int frames) {
    int i, side;
    if (!rate) {                /* the output device can ask for samples before the game starts the machine */
        for (i = 0; i < frames * 2; i++) out[i] = 0;
        return;
    }
    for (i = 0; i < frames; i++) {
        for (out_phase += AUDIO_SYNTH_RATE; out_phase >= rate; out_phase -= rate) native_sample();
        for (side = 0; side < 2; side++) {
            int v = previous[side] + (int)((long long)(current[side] - previous[side]) * out_phase / rate);
            *out++ = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
}
