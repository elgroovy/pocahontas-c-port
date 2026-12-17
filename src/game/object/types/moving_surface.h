/* Object types 3 objtype_moving_surface (ROM 0x78512 update, 0x78544 init, 0x785B0 destroy, 0x785D2 suspend, 0x785EA resume) and
 * 10 objtype_moving_surface_b (0x791CA, 0x791FC, 0x79254): a collision surface that follows the actor origin. Each frame the surface's terrain
 * segment is moved to the origin and the vertical movement is recorded (Surface.dy). Type 3 templates: +0xC shape, +0x10..+0x16 extents,
 * +0x18 parameter, +0x1C/+0x1D mask bytes; type 10: +0xC mask word, +0xE..+0x12 extents, +0x14 parameter. */
#ifndef MOVING_SURFACE_H
#define MOVING_SURFACE_H
#include "object/object.h"

extern const ObjectType objtype_moving_surface;
extern const ObjectType objtype_moving_surface_b;
#endif
