#include "camera/camera_follow.h"
#include "core/frame_task.h"
#include "gfx/plane.h"
#include "player/player.h"
#include "level/camera_jump.h"
#include "gfx/fade.h"
#include "game.h"
#include <string.h>

/* Follow state (RAM -0x5714..-0x56E1). Positions are 16.16: the camera is plane A's position. */
typedef struct CameraFollow {
    uint32_t prev_pos;          /* -0x5702: player x (with fraction, plus the target offset) of the last step */
    uint32_t last_speed;        /* -0x5708: |movement| of the last step */
    int32_t  look_speed;        /* -0x570C: movement the look-ahead was computed for */
    int16_t  look_ahead;        /* -0x5704: horizontal look-ahead in pixels */
    int32_t  vel_x, vel_y;      /* -0x56FE / -0x56FA: smoothed camera velocity */
    int32_t  delta_x, delta_y;  /* -0x56F6 / -0x56F2: camera movement to apply this frame (limited to +-8 px) */
    int16_t  prev_target_y;     /* -0x56E6 */
    uint8_t  y_active, y_fast;  /* -0x56EE / -0x56ED: vertical follow engaged / fast */
    uint8_t  fast_x, fast_y;    /* -0x56E2 / -0x56E1: hysteresis flags of the locked follow */
    uint32_t region_list;       /* -0x5714 */
} CameraFollow;
static CameraFollow cf;

enum {
    CENTRE_X = 0xA0, CENTRE_Y = 0xB4, SWITCH_PLAYER_ID_UNSET = 0xFF,
    LOCK_OFFSET_X = 0x90, LOCK_OFFSET_X_FLIPPED = 0xB0, LOCK_OFFSET_Y = 0x70, FOLLOW_GAIN_X = 0x1800, FOLLOW_GAIN_Y = 0x3000,
    BOX_STEP_Y = 0x70, BOX_STEP_Y_LEVEL = 0xE0, MAX_STEP = 0x80000,
    BOXES_LOCKED = 0x76C62, BOXES_NORMAL = 0x76CA8, BOX_BYTES = 8, FRAME_TASK_PRIORITY = 0x1001, PREWARM_COUNT = 0xC8
};

/* The player states that freeze the player (pickup sequences, ROM 0x38FA0) clear the look-ahead memory: -0x570C, -0x5708 and -0x5702 */
void camera_follow_reset_look(void) { cf.look_speed = 0; cf.last_speed = 0; cf.prev_pos = 0; }

/* limits a value to a range */
static int32_t clamp32(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
/* plane A x as 16.16 */
void camera_follow_delta(int32_t *dx, int32_t *dy) { *dx = cf.delta_x; *dy = cf.delta_y; }

static int32_t camera_x_long(void) { return planes[PLANE_A].x; }
/* plane A y as 16.16 */
static int32_t camera_y_long(void) { return planes[PLANE_A].y; }
/* low word of a long */
static uint32_t low16(uint32_t v) { return v & 0xFFFF; }
/* replaces the low word of a long */
static uint32_t set_low16(uint32_t v, int32_t w) { return (v & 0xFFFF0000u) | (uint16_t)w; }

/* ROM 0x76DAC */
static void camera_apply_task(FrameTask *t) {
    (void)t;
    if (gs.engine_paused) return;
    planes[PLANE_A].x += cf.delta_x; planes[PLANE_A].y += cf.delta_y;
    gs.camera_x = plane_x_px(&planes[PLANE_A]); gs.camera_y = plane_y_px(&planes[PLANE_A]);
}

/* ROM 0x766DE */
void camera_follow_init(uint32_t region_list) {
    memset(&cf, 0, sizeof cf);
    cf.region_list = region_list;
    frame_task_register(sizeof(FrameTask), FRAME_TASK_PRIORITY, camera_apply_task);
    gs.player_character_shown = 0xFF;
    gs.camera_target_x = gs.camera_target_y = 0;
    gs.camera_jump_pending = 0;
}

/* ROM 0x76CE6: keeps the camera position (d0 = x, d1 = y, low words) out of a region box. A box is {kind, valid, x, y, length}: the kinds are
 * a wall left of x (0), a wall right of x (even), a ceiling above y (1) and a floor below y (3) (kinds 1 and 3 were swapped before); the wall/floor applies while the
 * camera's span (x +- 0xA0, or y .. y + step) overlaps it and the other coordinate lies within [start, start + length]. */
static void clamp_to_box(uint32_t box, uint32_t *d0, uint32_t *d1, int16_t step) {
    uint8_t kind = rom8(box);
    int16_t x = (int16_t)low16(*d0), y = (int16_t)low16(*d1), bx = (int16_t)rom16(box + 2), by = (int16_t)rom16(box + 4), len = (int16_t)rom16(box + 6);
    if (kind == 0) {
        if (x > bx) return;
        if ((int16_t)(x + CENTRE_X) > bx && y > by && y < (int16_t)(by + len)) *d0 = (uint16_t)bx;
        return;
    }
    if (!(kind & 1)) {
        if (x < bx) return;
        if ((int16_t)(x - CENTRE_X) < bx && y > by && y < (int16_t)(by + len)) *d0 = (uint16_t)bx;
        return;
    }
    if (!(kind & 2)) {                                                              /* kind 1 (ROM 0x76D20): a ceiling at y */
        if (y > by) return;
        if ((int16_t)(y + step) > by && x > bx && x < (int16_t)(bx + len)) *d1 = (uint16_t)by;
        return;
    }
    if (y < by) return;                                                             /* kind 3 (ROM 0x76CF6): a floor at y */
    if ((int16_t)(y - step) < by && x > bx && x < (int16_t)(bx + len)) *d1 = (uint16_t)by;
}

/* applies every clamp box of a region list */
static void clamp_to_list(uint32_t list, uint32_t *d0, uint32_t *d1, int16_t step) {
    for (; list && rom8(list + 1); list += BOX_BYTES) clamp_to_box(list, d0, d1, step);
}

/* The follow offsets are tracked with hysteresis while the player is locked (cutscenes): flag set = far from the target, move fast */
/* speed limited approach of a locked axis */
static int32_t locked_axis(int32_t d, uint8_t *fast) {
    if (*fast) {
        if (d >= 0) { *fast = d <= 0x40000 ? 0xFF : 0; return d <= 0x20000 ? d : 0x20000; }
        *fast = d >= (int32_t)0xFFFC0000 ? 0xFF : 0; return d >= (int32_t)0xFFFE0000 ? d : (int32_t)0xFFFE0000;
    }
    if (d >= 0) { *fast = d >= 0x400000 ? 0xFF : 0; return d <= 0x10000 ? d : 0x10000; }
    *fast = d <= (int32_t)0xFFC00000 ? 0xFF : 0; return d >= (int32_t)0xFFFF0000 ? d : (int32_t)0xFFFF0000;
}

/* Horizontal velocity chases the player's offset from the camera centre, vertical follows only once the player leaves a dead zone */
/* accelerates the camera toward the actor horizontally */
static void follow_x(const OwnerState *o, int16_t look_ahead) {
    int32_t d = (int16_t)((int16_t)look_ahead + gs.actor_origin_x + gs.camera_target_x - gs.camera_x - CENTRE_X) * FOLLOW_GAIN_X;
    (void)o;
    if (d >= 0) { d = d > MAX_STEP ? MAX_STEP : d; d -= cf.vel_x; if (d >= 0 && d > 0x2000) d = 0x2000; }
    else { d = d < -MAX_STEP ? -MAX_STEP : d; d -= cf.vel_x; if (d < 0 && d < -0x2000) d = -0x2000; }
    cf.vel_x += d;
}

/* the vertical follow */
static void follow_y(void) {
    int16_t d = (int16_t)(gs.actor_origin_y + gs.camera_target_y), t = gs.camera_target_y;
    int32_t v; int positive;
    if (t != 0) { if (cf.prev_target_y != 0) cf.y_active = 0xFF; }
    else if (cf.prev_target_y == 0) cf.y_active = 0xFF;
    cf.prev_target_y = t;
    d = (int16_t)(d - gs.camera_y - CENTRE_Y);
    if (d >= 0) { if (d > 0xC) { cf.y_active = 0xFF; if (d > 0x18) cf.y_fast = 0xFF; } }
    else if (d < -0xC) { cf.y_active = 0xFF; if (d < -0x18) cf.y_fast = 0xFF; }
    v = (int32_t)d * FOLLOW_GAIN_Y;
    if (!cf.y_active) { cf.vel_y = 0; return; }
    v = cf.y_fast ? clamp32(v, -0x80000, 0x80000) : clamp32(v, -0x20000, 0x20000);
    positive = v >= 0;                                  /* the clamp below depends on the sign before the velocity is subtracted */
    v -= cf.vel_y;
    if (positive) { if (v >= 0 && v > 0x20000) v = 0x20000; }
    else if (v < 0 && v < -0x20000) v = -0x20000;
    cf.vel_y += v;
    if (cf.vel_y > -0x1000 && cf.vel_y < 0x1000) { cf.y_active = 0; cf.y_fast = 0; cf.vel_y = 0; }
}

void camera_follow_clear_look_ahead(void) { cf.last_speed = 0; cf.look_speed = 0; cf.look_ahead = 0; }

/* C only: the end of the follow step (ROM 0x76B94): keeps the wanted position (16.16) inside the region boxes and limits the movement */
static void set_delta(uint32_t d0, uint32_t d1) {
    d0 = (d0 << 16) | (d0 >> 16); d1 = (d1 << 16) | (d1 >> 16);                       /* swap: the pixel position in the low word */
    clamp_to_list(cf.region_list, &d0, &d1, BOX_STEP_Y);
    {
        uint32_t table = ((gs.player_character_id == 1 && player.underwater) ? BOXES_LOCKED : BOXES_NORMAL);
        uint32_t list = table + rom16(table + gs.level_number * 2);
        clamp_to_list(list, &d0, &d1, BOX_STEP_Y_LEVEL);
    }
    d0 = (d0 << 16) | (d0 >> 16); d1 = (d1 << 16) | (d1 >> 16);
    cf.delta_x = clamp32((int32_t)d0 - camera_x_long(), -MAX_STEP, MAX_STEP);
    cf.delta_y = clamp32((int32_t)d1 - camera_y_long(), -MAX_STEP, MAX_STEP);
}

/* ROM 0x76A12: the free follow toward the actor origin */
static void follow_step(int16_t look) {
    cf.look_ahead = look;
    follow_x(NULL, look); follow_y();
    set_delta((uint32_t)(cf.vel_x + camera_x_long()), (uint32_t)(cf.vel_y + camera_y_long()));
}

/* ROM 0x76736: runs 201 follow steps at once so that the camera settles at its place */
void camera_follow_prewarm(void) {
    int16_t x = gs.actor_origin_x, y = gs.actor_origin_y; int i;
    gs.actor_origin_x = (int16_t)(gs.camera_x + CENTRE_X); gs.actor_origin_y = (int16_t)(gs.camera_y + CENTRE_Y);
    for (i = 0; i <= PREWARM_COUNT; i++) { follow_step(0); camera_apply_task(NULL); }
    gs.actor_origin_x = x; gs.actor_origin_y = y;
}

/* ROM 0x76786 */
void camera_follow_update(OwnerState *o) {
    uint32_t pos; int32_t d3, raw;
    if (o->character_id != gs.player_character_id) return;
    if (o->character_id != gs.player_character_shown) {
        if (gs.camera_jump_pending || !gs.fade_done[FADE_IN_FROM_BLACK]) { gs.player_character_id = gs.player_character_shown; return; }
        cf.prev_pos = ((uint32_t)(uint16_t)gs.actor_origin_x << 16) | (uint16_t)o->x;
        camera_follow_clear_look_ahead();
        if (gs.player_character_shown != SWITCH_PLAYER_ID_UNSET) {          /* a change of character: jump if the other one is far */
            int tx = (int16_t)(gs.actor_origin_x - CENTRE_X), ty = (int16_t)(gs.actor_origin_y - CENTRE_Y);
            if ((gs.player_character_id == 1 || gs.player_character_shown == 1) && player.underwater) camera_jump_to(tx, ty);
            else camera_jump_to_if_far(tx, ty);
        }
        gs.player_character_shown = gs.player_character_id;
    }
    pos = ((uint32_t)(uint16_t)(gs.actor_origin_x + gs.camera_target_x) << 16) | (uint16_t)o->x;
    d3 = (int32_t)(pos - cf.prev_pos); cf.prev_pos = pos; raw = d3;
    { uint32_t mag = d3 < 0 ? (uint32_t)-d3 : (uint32_t)d3; if (mag > cf.last_speed) d3 = d3 < 0 ? -(int32_t)cf.last_speed : (int32_t)cf.last_speed; cf.last_speed = raw < 0 ? (uint32_t)-raw : (uint32_t)raw; }
    if (gs.player_character_id == 1 && player.underwater) {                       /* locked: follow the actor tightly */
        int32_t x = o->x - (((o->base_attr & 0x800) ? LOCK_OFFSET_X_FLIPPED : LOCK_OFFSET_X) << 16), y = o->y - (LOCK_OFFSET_Y << 16);
        cf.vel_x = cf.vel_y = 0; cf.last_speed = 0; cf.look_speed = 0; cf.look_ahead = 0; cf.y_active = cf.y_fast = 0; cf.prev_target_y = 0;
        gs.camera_target_x = gs.camera_target_y = 0;
        y = locked_axis(y - camera_y_long(), &cf.fast_y); x = locked_axis(x - camera_x_long(), &cf.fast_x);
        set_delta((uint32_t)(x + camera_x_long()), (uint32_t)(y + camera_y_long()));
    } else {
        int16_t look;
        int hflip = (o->base_attr & 0x800) != 0;
        if (hflip ? d3 < cf.look_speed : d3 > cf.look_speed) {
            int32_t s = clamp32(d3 >> 8, -0x300, 0x300);
            cf.look_speed = d3;
            look = (int16_t)((s * 0x2000) >> 16);
        } else look = cf.look_ahead;
        if (!(o->group_bit & 1)) look = 0;
        follow_step(look);
    }
}
