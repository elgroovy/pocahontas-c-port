/* Core services + game entry point. TODO: port routine by routine, keep the original address in a comment above each function. */
#include "game.h"
const uint8_t *g_rom;          /* loaded by the platform layer from gen/rom.bin */
size_t g_rom_len;

