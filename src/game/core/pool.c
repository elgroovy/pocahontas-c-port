#include "pool.h"
#include <stdlib.h>
#include <string.h>

enum { POOL_GROW_SLOTS = 16 };          /* the original grows by 0x10 slots when the free list runs dry */

/* Adds a chunk of n slots to the pool; the first pointer-sized bytes of the chunk link the chunks together. */
/* C only: the port's pool allocator (the original uses a fixed table) */
static int pool_add_chunk(Pool *pool, size_t n) {
    unsigned char *chunk = calloc(1, sizeof(void *) + n * pool->slot_size);
    size_t i;
    if (!chunk) return 0;
    *(void **)chunk = pool->chunks; pool->chunks = chunk;
    for (i = 0; i < n; i++) {
        void *slot = chunk + sizeof(void *) + i * pool->slot_size;
        *(void **)slot = pool->free_list; pool->free_list = slot;
    }
    return 1;
}

/* ROM 0x7B450 pool_init */
void pool_init(Pool *pool, size_t initial_slots, size_t slot_size) {
    pool->slot_size = slot_size < sizeof(void *) ? sizeof(void *) : slot_size;
    pool->free_list = 0; pool->chunks = 0;
    if (initial_slots) pool_add_chunk(pool, initial_slots);
}

/* ROM 0x7B490 pool_alloc */
void *pool_alloc(Pool *pool) {
    void *slot;
    if (!pool->free_list && !pool_add_chunk(pool, POOL_GROW_SLOTS)) return 0;
    slot = pool->free_list; pool->free_list = *(void **)slot;
    memset(slot, 0, pool->slot_size);
    return slot;
}

/* ROM 0x7B4DC pool_free */
void pool_free(Pool *pool, void *slot) {
    if (!slot) return;
    *(void **)slot = pool->free_list; pool->free_list = slot;
}

/* C only: frees a pool of the port's allocator */
void pool_destroy(Pool *pool) {
    void *chunk = pool->chunks;                          /* chunks are plain C blocks, independent of the heap reset */
    while (chunk) { void *next = *(void **)chunk; free(chunk); chunk = next; }
    pool->chunks = 0; pool->free_list = 0;
}
