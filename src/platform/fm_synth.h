/* Small 4-operator FM test synthesiser (YM2612-like, approximate) driven by the game's AudioSink events.
 * It exists to hear the music while developing; the real target is the user's own synthesiser. */
#ifndef FM_SYNTH_H
#define FM_SYNTH_H
#include <stdint.h>
#include "../audio/audio.h"

void fm_init(int sample_rate);
const AudioSink *fm_sink(void);
void fm_render(int16_t *out, int frames);      /* mono */
#endif
