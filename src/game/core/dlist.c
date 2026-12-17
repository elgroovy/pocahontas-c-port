#include "dlist.h"

/* ROM 0x7667E dlist_push_front */
void dlist_push_front(DList *list, DListNode *node) {
    node->prev = 0; node->next = list->head;
    if (list->head) list->head->prev = node;
    list->head = node;
}

/* ROM 0x766A4 dlist_remove: unlinks node; the head pointer is updated when the node was first */
void dlist_remove(DList *list, DListNode *node) {
    if (node->prev) node->prev->next = node->next; else list->head = node->next;
    if (node->next) node->next->prev = node->prev;
    node->next = node->prev = 0;
}
