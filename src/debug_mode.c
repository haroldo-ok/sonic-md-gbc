#pragma bank 67
/* Debug mode (_incObj/DebugMode.asm): Sonic turns into the item to place. The D-pad moves it (slowly at first, faster
   while held), B picks the next item of the zone's own list, A places it, SELECT gives Sonic back.
   The item under the cursor is a real object of the pool that starts over every frame, so it shows but never acts. */
#include "engine.h"
#include "debug_lists.h"

#define PLACED 511U                             /* spawn slot of placed objects: no act's object list is that long */
#define NONE 255
static uint8_t s_delay, s_speed, s_ghost;
static int16_t s_y;                             /* the cursor's real height while the objects run */

static uint8_t list_no(void) {                  /* GHZ MZ SYZ LZ SLZ SBZ, the ending's */
    return g_cur_act == 17 ? 3 : g_cur_act == 18 ? 5 : g_cur_act == 19 ? 6 : g_cur_act / 3U;
}

static void put(ActiveObj *o) {
    const uint8_t *d = dbg_items[dbg_off[list_no()] + g_debug_item];
    memset(o, 0, sizeof(ActiveObj));
    o->active = 1;
    o->id = d[0];
    o->subtype = d[1];
    o->spawn_slot = PLACED;
    o->x = o->base_x = g_sonic.x;
    o->y = o->base_y = g_sonic.y;
    o->vx = -0x80;                              /* as the object spawner leaves it */
    o->hp = 1;
}

static uint8_t free_slot(void) {
    uint8_t s;
    for (s = 0; s < MAX_ACTIVE_OBJS && g_objs[s].active; s++) {}
    return s < MAX_ACTIVE_OBJS ? s : NONE;
}

void debug_toggle(void) BANKED {
    if (g_debug_active) {
        g_debug_active = 0;
        g_hud_dirty = 1;
    } else {
        g_debug_active = 1;
        s_speed = 15;
        if (g_debug_item >= dbg_off[list_no() + 1] - dbg_off[list_no()]) g_debug_item = 0;
        hw_play_sfx(SFX_RING);
    }
    /* Sonic back to his normal state (`FixBugs`) */
    g_sonic.x_sub = (int32_t)g_sonic.x << 8;
    g_sonic.y_sub = (int32_t)g_sonic.y << 8;
    g_sonic.xsp = g_sonic.ysp = g_sonic.gsp = 0;
    g_sonic.on_ground = g_sonic.rolling = g_sonic.jumping = g_sonic.dead = 0;
    g_sonic.angle = 0;
    g_sonic.air_frames = 1800;
    g_sonic.anim = ANI_WALK;
    g_stand_obj = 0;
    g_objctl = 0;
}

void debug_step(uint8_t pad, uint8_t pressed) BANKED {
    uint8_t dir = pad & (J_LEFT | J_RIGHT | J_UP | J_DOWN), n = dbg_off[list_no() + 1] - dbg_off[list_no()];
    if (!dir) {
        s_delay = 12;
        s_speed = 15;
    } else {
        int32_t d;
        if (!(pressed & dir)) {
            if (s_delay > 1) { s_delay--; if (s_delay > 1) dir = 0; }
            else if (s_speed < 255) s_speed++;
        }
        d = (int32_t)(uint16_t)(s_speed + 1U) << 4;
        if (dir & J_LEFT) g_sonic.x_sub -= d;
        if (dir & J_RIGHT) g_sonic.x_sub += d;
        if (dir & J_UP) g_sonic.y_sub -= d;
        if (dir & J_DOWN) g_sonic.y_sub += d;
        /* the camera stops at the edges of the act: the item stays in its view */
        if ((int16_t)(g_sonic.x_sub >> 8) < g_dyn_left_bound + 16) g_sonic.x_sub = (int32_t)(g_dyn_left_bound + 16) << 8;
        if ((int16_t)(g_sonic.x_sub >> 8) > g_dyn_right_bound + 304) g_sonic.x_sub = (int32_t)(g_dyn_right_bound + 304) << 8;
        if (!g_wrap) {
            if ((int16_t)(g_sonic.y_sub >> 8) < g_dyn_top_bound + 16) g_sonic.y_sub = (int32_t)(g_dyn_top_bound + 16) << 8;
            if ((int16_t)(g_sonic.y_sub >> 8) > g_dyn_bottom_bound + 240) g_sonic.y_sub = (int32_t)(g_dyn_bottom_bound + 240) << 8;
        }
        g_sonic.x = (int16_t)(g_sonic.x_sub >> 8);
        g_sonic.y = (int16_t)(g_sonic.y_sub >> 8);
    }
    if (pressed & J_B) {
        if (++g_debug_item >= n) g_debug_item = 0;
        hw_play_sfx(SFX_SWITCH);
    }
    if (pressed & J_A) {
        uint8_t s = free_slot();
        if (s != NONE) {
            put(&g_objs[s]);
            hw_play_sfx(SFX_RING);
        }
    }
}

/* Around the object pass: nothing may touch, carry or hurt the cursor, so Sonic himself is far above the act. */
void debug_objects(uint8_t after) BANKED {
    if (!after) {
        s_ghost = free_slot();                  /* only taken while the objects run */
        if (s_ghost != NONE) put(&g_objs[s_ghost]);
        s_y = g_sonic.y;
        g_sonic.y = -0x2000;
        return;
    }
    if (s_ghost != NONE) g_objs[s_ghost].active = 0;
    g_sonic.y = s_y;
    g_sonic.x = (int16_t)(g_sonic.x_sub >> 8);
    g_sonic.xsp = g_sonic.ysp = g_sonic.gsp = 0;
    g_stand_obj = 0;
    g_objctl = 0;
}
