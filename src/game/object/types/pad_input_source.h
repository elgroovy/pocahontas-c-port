/* Object type 6 objtype_pad_input_source (ROM 0x790B4 update, 0x79166 init): copies the pad of the active character into the actor's control
 * word every frame. The control word is the low 16 bits of OwnerState.events:
 *   bits 11..8 = held Right/Left/Down/Up, bits 7..4 = newly pressed Start/A/C/B (pad1.current high byte | pad1.pressed low byte),
 *   plus derived bits: OWNER_INPUT_IDLE (not moving), OWNER_INPUT_FORWARD / OWNER_INPUT_BACK (direction relative to the facing flip). */
#ifndef PAD_INPUT_SOURCE_H
#define PAD_INPUT_SOURCE_H
#include "object/object.h"

extern const ObjectType objtype_pad_input_source;
#endif
