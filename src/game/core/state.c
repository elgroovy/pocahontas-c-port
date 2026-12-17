#include "game.h"
GameState gs;
/* C only: unfinished: stands for a 68000 bus read of work RAM, returns 0 */
uint16_t state_bus_read16(uint32_t addr) { (void)addr; return 0; }   /* TODO: map work-RAM buffers */
