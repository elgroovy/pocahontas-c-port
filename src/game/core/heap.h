/* Work-RAM heap (ROM 0x79E20 heap_init, 0x79E66 heap_alloc, 0x79F00 heap_alloc_high, 0x79F8E heap_free).
 * The original managed a fixed block of RAM with 16-bit offsets; here blocks come from the C heap. Out-of-memory handling and the
 * low/high placement are not modelled: allocations only fail when the host runs out of memory. */
#ifndef HEAP_H
#define HEAP_H
#include <stddef.h>

void *heap_alloc(size_t size);          /* zero-filled block, NULL on failure (the original returned -1) */
void *heap_alloc_high(size_t size);     /* same as heap_alloc: placement at the high end of the heap is not modelled */
void  heap_free(void *block);           /* NULL is ignored */
void  heap_reset(void);                 /* ROM 0x79E20 heap_init: releases every block */
void  heap_free_chain(void **head);     /* ROM 0x79A28: frees every block of a list whose link is the first pointer of each block */
#endif
