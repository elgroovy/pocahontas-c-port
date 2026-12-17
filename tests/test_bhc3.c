/* Verifies the C BHC3 decoder against the Python reference output in gen/bhc3 (built by tools/extract_rom.py).
 * build: gcc -std=c99 -Isrc/game tests/test_bhc3.c src/game/assets/bhc3.c -o build/test_bhc3 ; run from the project root. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "assets/bhc3.h"
static uint8_t *slurp(const char *f, size_t *n) {
    FILE *fp = fopen(f, "rb"); uint8_t *b; if (!fp) return NULL;
    fseek(fp, 0, SEEK_END); *n = (size_t)ftell(fp); fseek(fp, 0, SEEK_SET);
    b = malloc(*n); if (fread(b, 1, *n, fp) != *n) { fclose(fp); free(b); return NULL; } fclose(fp); return b;
}
int main(void) {
    size_t rl; uint8_t *rom = slurp("gen/rom.bin", &rl); int bad = 0, ok = 0; size_t off;
    if (!rom) { puts("gen/rom.bin missing (run tools/extract_rom.py)"); return 2; }
    for (off = 0; off + 4 < rl; off += 2) {
        if (memcmp(rom + off, "BHC3", 4)) continue;
        { char name[64]; size_t el; uint8_t *ref, *out; size_t n; size_t cap = 1 << 20;
          sprintf(name, "gen/bhc3/%06zX.bin", off); ref = slurp(name, &el);
          if (!ref) continue;
          out = malloc(cap); n = bhc3_decompress(rom, rl, off, out, cap);
          if (n != el || memcmp(out, ref, el)) { printf("MISMATCH at %06zX (got %zu, want %zu)\n", off, n, el); bad++; } else ok++;
          free(out); free(ref); }
    }
    printf("%d blocks ok, %d bad\n", ok, bad); free(rom); return bad != 0;
}
