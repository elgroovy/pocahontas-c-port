#include "random.h"

static uint16_t state_a = 0x4321, state_b = 0x1234;     /* the two words of the long at RAM -0x3800(a5) */

/* ROM 0x7A63E random_seed_init */
void random_seed_init(void) { state_a = 0x4321; state_b = 0x1234; }

/* ROM 0x7A648: ror by one bit, as random_below scrambles its state */
static uint16_t rotate_right_1(uint16_t v) { return (uint16_t)((v >> 1) | (v << 15)); }

/* ROM 0x7A648 random_below: swaps the state words, divides the old first word by n and scrambles the state with
 * quotient and remainder (xor, rotate, xor). The remainder is the result. */
uint16_t random_below(uint16_t n) {
    uint16_t old, quotient, remainder;
    if (n == 0) return 0;
    old = state_a; state_a = state_b; state_b = old;
    quotient = (uint16_t)(old / n); remainder = (uint16_t)(old % n);
    state_a ^= quotient;
    state_a = rotate_right_1(state_a);
    state_a ^= remainder;
    return remainder;
}
