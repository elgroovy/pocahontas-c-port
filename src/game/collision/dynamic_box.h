/* List of dynamic boxes (RAM -0x56CA; ROM 0x77F9A reset, 0x77FA0 add, 0x77FAE remove): boxes of dynamic_box_object objects, searched by the
 * actor collision code. */
#ifndef DYNAMIC_BOX_H
#define DYNAMIC_BOX_H
#include "core/dlist.h"

void       dynamic_boxes_reset(void);
void       dynamic_box_add(DListNode *node);
void       dynamic_box_remove(DListNode *node);
DListNode *dynamic_box_first(void);
#endif
