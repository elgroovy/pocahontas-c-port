#include "heap.h"
#include <stdlib.h>

/* Blocks are tracked so heap_reset can release everything at once (screen_setup re-initialises the original's heap). */
typedef struct Block { struct Block *next, *prev; } Block;   /* header; the caller's memory follows (16-byte aligned) */
enum { HEADER = 16 };
static Block *blocks;

/* ROM 0x79E66 heap_alloc */
void *heap_alloc(size_t size) {
    Block *b = calloc(1, HEADER + (size ? size : 1));
    if (!b) return 0;
    b->next = blocks; if (blocks) blocks->prev = b; blocks = b;
    return (unsigned char *)b + HEADER;
}

/* ROM 0x79F00 heap_alloc_high */
void *heap_alloc_high(size_t size) { return heap_alloc(size); }

/* ROM 0x79F8E heap_free */
void heap_free(void *mem) {
    Block *b;
    if (!mem) return;
    b = (Block *)((unsigned char *)mem - HEADER);
    if (b->prev) b->prev->next = b->next; else blocks = b->next;
    if (b->next) b->next->prev = b->prev;
    free(b);
}

/* ROM 0x79E20 heap_init (called by screen_setup): everything allocated so far is gone */
void heap_reset(void) { while (blocks) heap_free((unsigned char *)blocks + HEADER); }

/* ROM 0x79A28 heap_free_chain */
void heap_free_chain(void **head) {
    void *block = *head;
    while (block) { void *next = *(void **)block; heap_free(block); block = next; }
    *head = 0;
}
