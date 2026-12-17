/* The 68000 side of the sound system (ROM 0x72AD2..0x72C28 and the command writers 0x74546..0x747BC): every routine puts one command,
 * 0xFF + opcode + arguments, into the ring of the Z80 sound driver (src/audio/audio_driver.c). */
#ifndef AUDIO_CTL_H
#define AUDIO_CTL_H
#include <stdint.h>

void audio_init(void);                                  /* ROM 0x72AD2: boot the driver and hand it the data tables */
void audio_effect_play(uint8_t id);                     /* ROM 0x72AE8: start sound `id`; ignored while sound is disabled (-0x3E2E) or id >= 0x7F */
void audio_track_play(uint8_t track);                   /* ROM 0x72B08: start music; ignored while the music option (-0x6E26) is off */
void audio_sound_stop(uint8_t id);                      /* ROM 0x72B26: stop sound `id` */
void audio_master_volume(uint8_t attenuation);          /* ROM 0x72B1C */
void audio_tempo_set(uint8_t tempo);                    /* ROM 0x72B5C */
void audio_pause(void);                                 /* ROM 0x72B66 */
void audio_resume(void);                                /* ROM 0x72B6E */
void audio_stop_all(void);                              /* ROM 0x72B76 */
void audio_command_17_short(uint8_t arg);               /* ROM 0x72B7A: command 0x17 with one of its three bytes */
void audio_command_0e_short(uint8_t arg);               /* ROM 0x72AFE: command 0x0E with one of its two bytes (the driver waits for the next) */
void audio_track_protect(uint8_t track);                /* ROM 0x72B84 */
void audio_track_unprotect(uint8_t track);              /* ROM 0x72B8E */
void audio_track_voice(uint8_t track, uint8_t voice);   /* ROM 0x72B98 */
void audio_note_on(uint8_t track, uint8_t note);        /* ROM 0x72BA4 */
void audio_note_off(uint8_t track, uint8_t note);       /* ROM 0x72BB0 */
void audio_track_priority(uint8_t track, uint8_t priority);    /* ROM 0x72BBC */
void audio_track_bend(uint8_t track, uint16_t bend);           /* ROM 0x72BC8 */
void audio_track_envelope(uint8_t track, uint8_t envelope);    /* ROM 0x72BD4 */
void audio_track_envelope_mode(uint8_t track, uint8_t on);     /* ROM 0x72BE0 */
void audio_track_no_reuse(uint8_t track, uint8_t on);          /* ROM 0x72BEC */
void audio_stream_mute(uint8_t stream, uint8_t song, uint8_t on);  /* ROM 0x72BF8 */
void audio_variable_set(uint8_t index, uint8_t value);         /* ROM 0x72C08 */
uint8_t audio_variable_get(uint8_t index);                     /* ROM 0x72C14 */
void audio_track_dac_rate(uint8_t track, uint8_t rate);        /* ROM 0x72C1E */
void audio_stream_bend(uint8_t song, uint8_t stream, uint16_t bend);  /* ROM 0x74716: no caller in the ROM */
#endif
