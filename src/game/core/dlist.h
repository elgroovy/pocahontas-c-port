/* Doubly linked list of intrusive nodes (ROM 0x7667E dlist_push_front / 0x766A4 dlist_remove; the original linked nodes with 16-bit RAM offsets). */
#ifndef DLIST_H
#define DLIST_H

typedef struct DListNode { struct DListNode *next, *prev; } DListNode;
typedef struct { DListNode *head; } DList;

void dlist_push_front(DList *list, DListNode *node);
void dlist_remove(DList *list, DListNode *node);
#endif
