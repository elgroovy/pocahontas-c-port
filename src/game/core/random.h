/* Pseudo-random generator of the original game (deterministic: gameplay and demos depend on the exact sequence). */
#ifndef RANDOM_H
#define RANDOM_H
#include <stdint.h>

void     random_seed_init(void);          /* ROM 0x7A63E: state = 0x43211234 */
uint16_t random_below(uint16_t n);        /* ROM 0x7A648: value in 0..n-1 (0 when n == 0) */
#endif
