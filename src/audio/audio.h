/* C only: the port's sound machine: the game's sound driver (audio_driver.h) playing through the chip models (audio_synth.h).
 * Not thread safe: a platform with an audio thread locks around audio_send and audio_var while audio_render runs. */
#ifndef AUDIO_H
#define AUDIO_H
#include <stddef.h>
#include <stdint.h>

/* starts the driver (without the game's data tables: the 68000 side sends those, see audio_init in the game); `rom` must stay valid */
void audio_machine_init(const uint8_t *rom, size_t rom_len, unsigned output_rate);
/* command bytes for the driver's ring; the driver handles them at once, as the Z80 does between two samples */
void audio_send(const uint8_t *bytes, int count);
/* a byte of the driver's variable area (Z80 0x1B22+index) */
uint8_t audio_var(uint8_t index);
/* `frames` interleaved stereo samples; also runs the driver's 60 Hz interrupt and DAC feeder */
void audio_render(int16_t *out, int frames);
#endif
