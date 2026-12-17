/* Shows the game's messages one after another, one per press of pad bit 3 (not a button of the standard pad). Unreached in the ROM. */
#include "text/message_cycler.h"
#include "text/text.h"
#include "core/frame_task.h"
#include "input/pad.h"
#include "game.h"

enum { ROM_MESSAGE_LIST = 0x10432, PRIORITY = 0x1000, ADVANCE_BIT = 0x08 };

typedef struct CyclerTask { FrameTask base; uint32_t next; } CyclerTask;

/* ROM 0x10410: shows the next message of the list (long pointers, ended by zero, then from the start) */
static void cycler_task(FrameTask *task) {
    CyclerTask *c = (CyclerTask *)task; uint32_t message;
    if (!(pad[0].pressed & ADVANCE_BIT)) return;
    message = rom32(c->next);
    if (!message) { c->next = ROM_MESSAGE_LIST; message = rom32(c->next); }
    c->next += 4;
    text_message_show(message);
}

/* ROM 0x103EC */
void message_cycler_start(void) {
    CyclerTask *c = (CyclerTask *)frame_task_register(sizeof *c, PRIORITY, cycler_task);
    if (c) c->next = ROM_MESSAGE_LIST;
}
