/* Object type 11 objtype_dynamic_box_object (ROM 0x77FBC update, 0x77FD6 init, 0x7800C destroy): a box definition (template +0xC, 12 bytes)
 * kept in the dynamic box list while the object exists; it records the actor origin every frame. */
#ifndef DYNAMIC_BOX_OBJECT_H
#define DYNAMIC_BOX_OBJECT_H
#include "object/object.h"

extern const ObjectType objtype_dynamic_box_object;
#endif
