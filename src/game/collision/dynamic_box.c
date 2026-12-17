#include "collision/dynamic_box.h"

static DList boxes;

/* empties the dynamic box list */
void       dynamic_boxes_reset(void) { boxes.head = 0; }
/* ROM 0x7667E: links a box into the dynamic box list (dlist_push_front) */
void       dynamic_box_add(DListNode *node) { dlist_push_front(&boxes, node); }
/* ROM 0x766A4: unlinks a box from the dynamic box list (dlist_remove) */
void       dynamic_box_remove(DListNode *node) { dlist_remove(&boxes, node); }
/* ROM 0x77254: head of the list the dynamic wall tests walk */
DListNode *dynamic_box_first(void) { return boxes.head; }
