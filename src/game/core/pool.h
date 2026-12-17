/* Fixed-size slot pool (ROM 0x7B450 pool_init, 0x7B490 pool_alloc, 0x7B4DC pool_free). Used for object slots and terrain segments. */
#ifndef POOL_H
#define POOL_H
#include <stddef.h>

typedef struct Pool {
    size_t slot_size;        /* bytes per slot (>= sizeof(void *)) */
    void  *free_list;        /* singly linked through the first pointer of each free slot */
    void  *chunks;           /* chain of heap chunks, released by pool_destroy */
} Pool;

void  pool_init(Pool *pool, size_t initial_slots, size_t slot_size);
void *pool_alloc(Pool *pool);           /* zero-filled slot; grows by 16 slots when empty; NULL if the heap is exhausted */
void  pool_free(Pool *pool, void *slot);
void  pool_destroy(Pool *pool);
#endif
