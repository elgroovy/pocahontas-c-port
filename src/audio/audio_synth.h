/* C only: software models of the two sound chips, driven by the register writes of the sound driver (audio_driver.h). */
#ifndef AUDIO_SYNTH_H
#define AUDIO_SYNTH_H
#include <stdint.h>

#define AUDIO_SYNTH_RATE 53267          /* the YM2612's own output rate on an NTSC console: 7670453 / 144 */

void audio_synth_reset(void);
void audio_synth_ym_write(int part, uint8_t reg, uint8_t value);   /* part 0: channels 1-3 and globals, 1: channels 4-6 */
void audio_synth_psg_write(uint8_t value);
/* one stereo sample at AUDIO_SYNTH_RATE */
void audio_synth_sample(int *left, int *right);
#endif
