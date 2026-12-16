#pragma once
/*
triggers_v2 - the triggers GD 2.0 added (PSP build): groups, move, alpha,
toggle, spawn, pulse. See triggers_v2.c
*/
#ifdef __PSP__
#include <stdbool.h>
#include "color_channels.h"

// level_loading.c: an object's 2.0 keys, as the level has them
void trig2_parse_object(int obj, char **tokens, int count);
// after every object is in (groups -> their objects), and when it goes
void trig2_level_loaded(void);
void trig2_free(void);
// back to the level's start (death, restart)
void trig2_reset(void);

// color_channels.c: run a 2.0 trigger (false: not one of them)
bool trig2_run(int obj);
// only spawn triggers start it, never the player passing it
bool trig2_spawn_only(int obj);
// color_channels.c: whether running this object has any effect (any kind of
// trigger, 1.9 or 2.0). The scan of the level skips everything else
bool trig2_is_trigger(int obj);
// a color trigger's 2.0 opacity (35) and channel copy (50, HSV 49)
bool trig2_color_info(int obj, float *opacity, int *copied, float *h, float *s, float *v, bool *s_add, bool *v_add);

// main.c, each frame the level runs: moves, fades, spawns, pulses
void trig2_update(float dt);
// GD 2.1 item counts (collectables): take an item's count, reset them
void trig2_item_take(int obj);
int trig2_object_anim(int obj, float *since);
void item_counts_reset(void);
const char *item_count_text(int item_id);
// a teleport: the player's jump is not movement for the moves that follow him
void trig2_player_teleported(void);
// around the color channels' own update: channel pulses go on top of the
// channels' colors and come off again before the next update
void trig2_unpulse_channels(void);
void trig2_pulse_channels(void);

// graphics.c: an object's color and opacity with its groups' alpha and pulses
void trig2_object_color(int obj, int col_type, Color *color, float *opacity);
// graphics.c: whether its groups' alpha is 0, so it draws nothing
bool trig2_object_hidden(int obj);
// player.c: whether HIDE_PLAYER_TRIGGER (1612) hid the player
bool trig2_player_hidden(void);

// each object's size (key 32), NULL with no level
extern float *trig2_obj_scale;
#define OBJ_SCALE(o) (trig2_obj_scale ? trig2_obj_scale[o] : 1.f)

// orbs/other objects: toggle or spawn a group directly
void trig2_toggle_group(int g, bool on);
void trig2_spawn_group(int g);
bool trig2_get_toggle(int obj, int *group, bool *activate, bool *spawn_only_flag);
// original Y position of an object before move triggers (for portal camera bounds)
float trig2_orig_y(int obj);
// custom saw rotation speed (key 97) / disable rotation (key 98)
bool trig2_rot_override(int obj, float *speed_out);
bool trig2_is_multi_activate(int obj);
// vertical velocity (units/sec) and last-step dy of an object from MOVE triggers
float trig2_obj_vy(int obj);
float trig2_obj_dy(int obj);

// practice.c: the groups' state in a checkpoint
void *trig2_save(void);
void trig2_restore(const void *snapshot);
void trig2_free_snapshot(void *snapshot);
#endif
