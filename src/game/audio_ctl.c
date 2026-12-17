#include "audio_ctl.h"
#include "game.h"

enum { AUDIO_ID_LIMIT = 0x7F, MARKER = 0xFF, ARGS_MAX = 14 };
enum {
    ROM_VOICE_TABLE = 0xB3AAB, ROM_ENVELOPE_TABLE = 0xB3A68, ROM_SONG_TABLE = 0xB4DD5, ROM_SAMPLE_TABLE = 0x7B528,   /* ROM 0xDB2..0xDC4 */
};
enum {
    OP_NOTE_ON = 0x00, OP_NOTE_OFF = 0x01, OP_VOICE = 0x02, OP_BEND = 0x04, OP_TEMPO = 0x05, OP_ENVELOPE = 0x06, OP_ENVELOPE_MODE = 0x07,
    OP_TABLES = 0x0B, OP_PAUSE = 0x0C, OP_RESUME = 0x0D, OP_NO_REUSE = 0x0E, OP_PLAY = 0x10, OP_STOP = 0x12, OP_PRIORITY = 0x14,
    OP_STOP_ALL = 0x16, OP_STREAM_MUTE = 0x17, OP_DAC_RATE = 0x1A, OP_VARIABLE = 0x1B, OP_PROTECT = 0x1C, OP_UNPROTECT = 0x1D,
    OP_STREAM_BEND = 0x1E, OP_VOLUME = 0x20
};

/* ROM 0x74572 / 0x745BA / 0x745A8: one command written while the Z80 bus is held */
static void command(uint8_t op, const uint8_t *args, int count) {
    uint8_t bytes[2 + ARGS_MAX];
    int i;
    bytes[0] = MARKER; bytes[1] = op;
    for (i = 0; i < count; i++) bytes[2 + i] = args[i];
    hw_audio_send(bytes, 2 + count);
}
static void command0(uint8_t op) { command(op, 0, 0); }
static void command1(uint8_t op, uint8_t a) { command(op, &a, 1); }              /* ROM 0x74650 */
static void command2(uint8_t op, uint8_t a, uint8_t b) {                         /* ROM 0x746C2 */
    uint8_t args[2] = { a, b };
    command(op, args, 2);
}

/* ROM 0x72AD2 (with 0x74600) */
void audio_init(void) {
    static const uint32_t tables[4] = { ROM_VOICE_TABLE, ROM_ENVELOPE_TABLE, ROM_SONG_TABLE, ROM_SAMPLE_TABLE };
    uint8_t args[12];
    int i;
    gs.sound_disabled = 0; gs.sound_paused = 0;
    hw_audio_start();
    for (i = 0; i < 4; i++) {                                                    /* ROM 0x745E4: 24 bits, low byte first */
        args[3 * i] = (uint8_t)tables[i]; args[3 * i + 1] = (uint8_t)(tables[i] >> 8); args[3 * i + 2] = (uint8_t)(tables[i] >> 16);
    }
    command(OP_TABLES, args, 12);
}
/* ROM 0x72AE8 */
void audio_effect_play(uint8_t id) {
    if (gs.sound_disabled || id >= AUDIO_ID_LIMIT) return;
    command1(OP_PLAY, id);
}
/* ROM 0x72B08 */
void audio_track_play(uint8_t track) {
    if (!gs.music_enabled) return;
    gs.last_track = track;
    command1(OP_PLAY, track);
}
/* ROM 0x72B26 */
void audio_sound_stop(uint8_t id) { command1(OP_STOP, id); }
/* ROM 0x72B1C */
void audio_master_volume(uint8_t attenuation) { command1(OP_VOLUME, attenuation); }
/* ROM 0x72B5C */
void audio_tempo_set(uint8_t tempo) { command1(OP_TEMPO, tempo); }
/* ROM 0x72B66 */
void audio_pause(void) { gs.sound_paused = 0xFF; command0(OP_PAUSE); }
/* ROM 0x72B6E */
void audio_resume(void) { gs.sound_paused = 0; command0(OP_RESUME); }
/* ROM 0x72B76 */
void audio_stop_all(void) { command0(OP_STOP_ALL); }
/* ROM 0x72B7A */
void audio_command_17_short(uint8_t arg) { command1(OP_STREAM_MUTE, arg); }
/* ROM 0x72AFE */
void audio_command_0e_short(uint8_t arg) { command1(OP_NO_REUSE, arg); }
/* ROM 0x72B84 */
void audio_track_protect(uint8_t track) { command1(OP_PROTECT, track); }
/* ROM 0x72B8E */
void audio_track_unprotect(uint8_t track) { command1(OP_UNPROTECT, track); }
/* ROM 0x72B98 */
void audio_track_voice(uint8_t track, uint8_t voice) { command2(OP_VOICE, track, voice); }
/* ROM 0x72BA4 */
void audio_note_on(uint8_t track, uint8_t note) { command2(OP_NOTE_ON, track, note); }
/* ROM 0x72BB0 */
void audio_note_off(uint8_t track, uint8_t note) { command2(OP_NOTE_OFF, track, note); }
/* ROM 0x72BBC */
void audio_track_priority(uint8_t track, uint8_t priority) { command2(OP_PRIORITY, track, priority); }
/* ROM 0x72BC8 */
void audio_track_bend(uint8_t track, uint16_t bend) {
    uint8_t args[3] = { track, (uint8_t)bend, (uint8_t)(bend >> 8) };
    command(OP_BEND, args, 3);
}
/* ROM 0x72BD4 */
void audio_track_envelope(uint8_t track, uint8_t envelope) { command2(OP_ENVELOPE, track, envelope); }
/* ROM 0x72BE0 */
void audio_track_envelope_mode(uint8_t track, uint8_t on) { command2(OP_ENVELOPE_MODE, track, on); }
/* ROM 0x72BEC */
void audio_track_no_reuse(uint8_t track, uint8_t on) { command2(OP_NO_REUSE, track, on); }
/* ROM 0x72BF8 */
void audio_stream_mute(uint8_t stream, uint8_t song, uint8_t on) {
    uint8_t args[3] = { stream, song, on };
    command(OP_STREAM_MUTE, args, 3);
}
/* ROM 0x72C08 */
void audio_variable_set(uint8_t index, uint8_t value) { command2(OP_VARIABLE, index, value); }
/* ROM 0x72C14 (with 0x74790) */
uint8_t audio_variable_get(uint8_t index) { return hw_audio_var(index); }
/* ROM 0x72C1E */
void audio_track_dac_rate(uint8_t track, uint8_t rate) { command2(OP_DAC_RATE, track, rate); }
/* ROM 0x74716 */
void audio_stream_bend(uint8_t song, uint8_t stream, uint16_t bend) {
    uint8_t args[4] = { song, stream, (uint8_t)bend, (uint8_t)(bend >> 8) };
    command(OP_STREAM_BEND, args, 4);
}
