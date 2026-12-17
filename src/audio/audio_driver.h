/* Port of the Z80 sound driver (ROM 0x72C2A..0x7448B, loaded at Z80 address 0). It keeps the driver's 8 KB of RAM, loaded from the ROM image,
 * takes the command bytes the 68000 side sends and reports every write the driver makes to the YM2612 and the SN76489. Addresses in comments are
 * Z80 addresses unless they say ROM. */
#ifndef AUDIO_DRIVER_H
#define AUDIO_DRIVER_H
#include <stddef.h>
#include <stdint.h>

typedef struct AudioChips {
    void (*ym)(void *ctx, int part, uint8_t reg, uint8_t value);     /* part 0 = ports 0x4000/1, 1 = 0x4002/3 */
    void (*psg)(void *ctx, uint8_t value);                           /* port 0x7F11 */
    void *ctx;
} AudioChips;

/* loads the driver from the ROM and runs its start-up code; `rom` must stay valid */
void audio_driver_init(const uint8_t *rom, size_t rom_len, const AudioChips *chips);
/* puts one byte into the command ring (ROM 0x74640..: a command is 0xFF, opcode, arguments) */
void audio_driver_send(uint8_t byte);
/* the Z80 vblank interrupt, 60 times a second */
void audio_driver_vblank(void);
/* one pass of the driver's main loop: due updates, chip writes, at most one command */
void audio_driver_run(void);
/* all passes until there is nothing left to do (call after audio_driver_vblank) */
void audio_driver_run_until_idle(void);
/* output rate of the running DAC sample in Hz, 0 when none plays */
unsigned audio_driver_dac_rate(void);
/* one turn of the DAC feeder: writes the next sample to YM register 0x2A and refills the sample ring */
void audio_driver_dac_step(void);
/* a byte of the variable area at 0x1B22, which the 68000 reads (ROM 0x74790) */
uint8_t audio_driver_var(uint8_t index);
#endif
