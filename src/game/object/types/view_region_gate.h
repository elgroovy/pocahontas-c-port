/* Object type 9 objtype_view_region_gate (ROM 0x77EF0 update, 0x77F72 init): a list of objects that only runs while the camera is inside the
 * rectangle given by the template (+0xC x max, +0xE y max, +0x10 x min, +0x12 y min). After the camera leaves, the children run once more
 * if any of them drew sprites, so they can release their resources. Its suspend and resume methods are plain `rts`: they end the list walk. */
#ifndef VIEW_REGION_GATE_H
#define VIEW_REGION_GATE_H
#include "object/object.h"

extern const ObjectType objtype_view_region_gate;
#endif
