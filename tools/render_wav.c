/* Test tool: plays one of the game's sounds through the ported driver and chip models into a 16 bit stereo WAV file.
 * usage: render_wav <sound id> <seconds> out.wav [rom] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/audio/audio.h"

#define RATE 44100
int main(int argc, char **argv)
{
    static const uint32_t tables[4] = { 0xB3AAB, 0xB3A68, 0xB4DD5, 0x7B528 };
    uint8_t *rom, init[14] = { 0xFF, 0x0B }, play[3] = { 0xFF, 0x10, 0 };
    size_t len;
    FILE *f;
    int i, frames;
    int16_t *buf;
    double peak = 0, sum = 0;
    uint32_t data, riff, sr = RATE, bytes_per_second = RATE * 4, sixteen = 16;
    uint16_t pcm = 1, channels = 2, block = 4, bits = 16;
    if (argc < 4) { fprintf(stderr, "usage: render_wav id seconds out.wav [rom]\n"); return 1; }
    f = fopen(argc > 4 ? argv[4] : "gen/rom.bin", "rb");
    if (!f) { fprintf(stderr, "cannot open the ROM\n"); return 1; }
    rom = malloc(0x400000); len = fread(rom, 1, 0x400000, f); fclose(f);
    for (i = 0; i < 12; i++) init[2 + i] = (uint8_t)(tables[i / 3] >> (8 * (i % 3)));
    play[2] = (uint8_t)atoi(argv[1]);
    frames = atoi(argv[2]) * RATE;
    buf = malloc((size_t)frames * 4);
    audio_machine_init(rom, len, RATE);
    audio_send(init, sizeof init);
    audio_send(play, sizeof play);
    audio_render(buf, frames);
    for (i = 0; i < frames * 2; i++) { double v = fabs(buf[i] / 32768.0); if (v > peak) peak = v; sum += v * v; }
    printf("sound %d: peak %.3f rms %.3f\n", play[2], peak, sqrt(sum / (frames * 2)));
    f = fopen(argv[3], "wb");
    if (!f) return 1;
    data = (uint32_t)frames * 4; riff = 36 + data;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&channels, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&bytes_per_second, 4, 1, f); fwrite(&block, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f); fwrite(buf, 4, (size_t)frames, f); fclose(f);
    return 0;
}
