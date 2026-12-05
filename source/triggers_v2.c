/*
triggers_v2.c - the triggers GD 2.0 added, for the PSP build

Groups: an object can be in a few of them (its key 57, "1.2.3"); the 2.0
triggers act on a group (their key 51):

  move   (901)   moves the group by (28, 29) over a time (10), eased (30, 85);
                 or follows the player's x/y for that time (58, 59)
  alpha  (1007)  fades the group to an opacity (35) over a time (10)
  toggle (1049)  turns the group off or back on (56): off, it isn't drawn,
                 doesn't collide, and its triggers don't run
  spawn  (1268)  after a delay (63), runs the group's triggers that only a
                 spawn starts (62)
  pulse  (1006)  a color over a channel or a group (52): in (45), held (46),
                 out (47); a color (7, 8, 9) or an HSV change (48, 49) of a
                 channel's color (50)

A group's movement is kept as its total offset: an object is where the
level put it plus its groups' offsets, so going back (a death, a practice
checkpoint) puts everything where it was. How these behave follows OpenGD
(github.com/Open-GD/OpenGD) and the decompiled GD 2.113.
*/
#ifdef __PSP__
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "triggers_v2.h"
#include "color.h"
#include "color_channels.h"
#include "level_loading.h"
#include "main.h"
#include "objects.h"
#include "state.h"
#include "player/collision.h"
#include "graphics.h" // TEXT_OBJECT

#define MAX_GROUP   1000
#define MAX_MOVES   128
#define MAX_SPAWNS  64
#define MAX_PULSES  64

#define TRIG_MOVE   901
#define TRIG_PULSE  1006
#define TRIG_ALPHA  1007
#define TRIG_TOGGLE 1049
#define TRIG_SPAWN  1268
#define TRIG_ROTATE 1346
// GD 2.1 item counts (the collectables' counter)
#define TRIG_COUNT          1611
#define TRIG_INSTANT_COUNT  1811
#define COUNTER_LABEL       1615   // the counter text (drawn by graphics.c)
#define TRIG_STOP           1616   // stops a group's moves and rotations
#define TRIG_ANIMATE        1585   // plays one of a monster's animations

#define MAX_ITEM_COUNTS 32
typedef struct { int id, value; } ItemCount;
static ItemCount item_counts[MAX_ITEM_COUNTS];
static int item_count_n;

static int get_item_count(int id) {
    for (int i = 0; i < item_count_n; i++) if (item_counts[i].id == id) return item_counts[i].value;
    return 0;
}
#ifdef __PSP__
extern void psp_log(const char *, ...);
int psp_rot_probe = 0;
#endif
void item_count_add(int id, int delta) {
    if (id < 0 || id > 9999) return;
    for (int i = 0; i < item_count_n; i++) if (item_counts[i].id == id) {
        item_counts[i].value += delta;
#ifdef __PSP__
        psp_log("ITEM %d -> %d\n", id, item_counts[i].value);
#endif
        return;
    }
    if (item_count_n < MAX_ITEM_COUNTS) { item_counts[item_count_n].id = id; item_counts[item_count_n].value = delta; item_count_n++; }
}
void item_counts_reset(void) { item_count_n = 0; }

// collectables' item id (key 80) and sub-count (78), by object
static int *pickup_item;
static u8 *pickup_sub;
static u8 *pickup_flag;   // key 79/381: this object really is a collectable
static void ensure_pickup_arrays(int n) {
    static int cap;
    if (cap >= n && pickup_item) return;
    cap = n + 64;
    free(pickup_item); free(pickup_sub); free(pickup_flag);
    pickup_item = malloc(sizeof(int) * cap);
    pickup_sub = calloc(cap, sizeof(u8));
    pickup_flag = calloc(cap, sizeof(u8));
    for (int i = 0; pickup_item && i < cap; i++) pickup_item[i] = -1;
}
static void count_watch_check(int item, int value);

// a collectable was taken: count its item (a sub-count takes one away)
void trig2_item_take(int obj) {
    if (!pickup_item || obj < 0 || pickup_item[obj] < 0) return;
    if (pickup_flag && !pickup_flag[obj]) return;   // not a collectable
    int item = pickup_item[obj];
    item_count_add(item, pickup_sub[obj] ? -1 : 1);
    // the count triggers watching it: one that gets to its target fires
    count_watch_check(item, get_item_count(item));
}

// a GD 2.1 counter label's text: its item's count, as a string
const char *item_count_text(int item_id) {
    static char buf[16];
    snprintf(buf, sizeof(buf), "%d", get_item_count(item_id));
    return buf;
}

void run_trigger(int obj);                          // color_channels.c
void move_object_section(int obj, float old_x, float old_y); // level_loading.c

typedef struct {
    u16 target;          // 51
    u8 easing;           // 30
    u8 pulse_mode;       // 48: 0 a color, 1 an HSV change
    u8 pulse_target;     // 52: 0 a color channel, 1 a group
    bool lock_x, lock_y; // 58, 59
    bool main_only, detail_only; // 65, 66
    bool activate;       // 56
    bool spawn_only;     // 62
    bool s_add, v_add;   // 49's 4th and 5th
    float dx, dy;        // 28, 29
    float rate;          // 85
    float opacity;       // 35
    float fade_in, hold, fade_out; // 45, 46, 47
    float spawn_delay;   // 63
    float h, s, v;       // 49
    int copied;          // 50
    // GD 2.1 item counts
    int item_id;         // 80
    int target_count;    // 77
    u8 count_mode;       // 88 (instant: 0 equal, 1 larger, 2 smaller)
    bool count_multi;    // 104
    bool count_prev_set;
    int count_prev;      // the count the last frame (edged detection)
    // rotate trigger
    int center_group;    // 71
    float rotate_deg;    // 68 + 69*360
    bool rotate_lock;    // 70/lock object rotation
    int anim;            // 76: an animate trigger's animation
} Trig;

typedef struct {
    float dx, dy;        // the group's offset so far
    float alpha, a_from, a_to, a_t, a_dur;
    bool a_active;
    bool off;
    unsigned char anim1; // an animate trigger's animation + 1 (0: none yet)
    float anim_t0;       // when it started (st.clock)
} Group;

typedef struct {
    bool active;
    u8 easing;
    bool lock_x, lock_y;
    u16 group;
    float dx, dy, dur, t, done_x, done_y, rate;
} Move;

typedef struct {
    bool active;
    u16 group;
    float left;
} Spawn;

typedef struct {
    bool active;
    u8 target_type;
    bool hsv, s_add, v_add, main_only, detail_only;
    u16 target;
    int copied;
    Color color;
    float h, s, v;
    float fade_in, hold, fade_out, t;
} Pulse;

#define MAX_ROTATES 64
typedef struct {
    bool active;
    u16 group;
    u16 center_group;    // 71, read live: a group, not one object
    bool lock_rotation;  // don't rotate objects' own angle
    u8 easing;
    float rate;
    float total_deg;
    float dur, t, applied_deg;
    int source_obj;      // the trigger that started it
    bool from_checkpoint; // a checkpoint brought it back, still running
} Rotate;

// a count trigger watching an item: it fires when the count gets to its
// target. It kept only the count of the last frame, so nothing ever fired
#define MAX_COUNTS 64
typedef struct {
    bool live;
    u16 item, group;
    int count;
    bool activate;
} CountWatch;

typedef struct {
    int max_group;      // the level's highest
    float clock;        // seconds since the level started
    CountWatch counts[MAX_COUNTS];
    Group groups[MAX_GROUP];
    Move moves[MAX_MOVES];
    Spawn spawns[MAX_SPAWNS];
    Pulse pulses[MAX_PULSES];
    Rotate rotates[MAX_ROTATES];
    int npulses;        // active pulses are kept contiguous in activation order
    float player_x, player_y; // last frame's, for the moves that follow it
} State;

static State st;

float *trig2_obj_scale;

static Trig *trigs;
static int ntrigs, trigs_cap;
static int *trig_of;            // object -> trigs[] or -1
// the count triggers, in a list: they run every frame, and scanning
// every object for them costs a whole level's worth of reads each time
static int *count_objs;
static int count_n, count_cap;
static int nobjs;

// the groups each object is in, and the objects of each group
static int *og_start;
static u8 *og_count;
static u16 *og_data;
static int og_len, og_cap;
static int gm_start[MAX_GROUP + 1];
static int *gm_data;
static float *orig_x, *orig_y;  // where the level put them (grouped objects)
// GD's rotate trigger moves and turns objects; the offsets are kept per object
// (like the groups' own) instead of baked into orig_x/orig_y, or restoring a
// checkpoint snapped the rotated part back to where the level put it
static float *rot_dx, *rot_dy, *rot_ang, *orig_rot;
static bool has_rotations;

// channels a pulse changed this frame, and their own colors
static int pulsed[MAX_PULSES];
static Color pulsed_base[MAX_PULSES];
static int npulsed;
// active pulses that target a group (the ones trig2_object_color looks for)
static int group_pulses;

/* ---- loading -------------------------------------------------------- */

static void ensure_arrays(void) {
    if (trig_of && nobjs == objects.count) return;
    trig2_free();
    nobjs = objects.count;
    trig_of = malloc(sizeof(int) * nobjs);
    og_start = calloc(nobjs, sizeof(int));
    og_count = calloc(nobjs, sizeof(u8));
    trig2_obj_scale = malloc(sizeof(float) * nobjs);
    for (int i = 0; trig_of && i < nobjs; i++) trig_of[i] = -1;
    for (int i = 0; trig2_obj_scale && i < nobjs; i++) trig2_obj_scale[i] = 1.f;
}

static bool is_v2_trigger(int id) {
    return id == TRIG_MOVE || id == TRIG_PULSE || id == TRIG_ALPHA || id == TRIG_TOGGLE || id == TRIG_SPAWN
        || id == TRIG_COUNT || id == TRIG_INSTANT_COUNT || id == TRIG_ROTATE
        || id == TRIG_STOP || id == TRIG_ANIMATE;
}

// color triggers: run by color_channels.c, their 2.0 opacity and copy from here
static bool is_color_trigger(int id) {
    switch (id) {
        case BG_TRIGGER: case GROUND_TRIGGER: case LINE_TRIGGER: case V2_0_LINE_TRIGGER:
        case OBJ_TRIGGER: case OBJ_2_TRIGGER: case COL2_TRIGGER: case COL3_TRIGGER:
        case COL4_TRIGGER: case THREEDL_TRIGGER: case COL_TRIGGER: case 900:
            return true;
    }
    return false;
}

static bool has_params(int id) {
    return is_v2_trigger(id) || is_color_trigger(id) || id == 1594 /* TOGGLE_ORB */;
}

static Trig *new_trig(int obj) {
    if (ntrigs == trigs_cap) {
        trigs_cap = trigs_cap ? trigs_cap * 2 : 256;
        trigs = realloc(trigs, sizeof(Trig) * trigs_cap);
    }
    Trig *t = &trigs[ntrigs];
    memset(t, 0, sizeof(*t));
    t->rate = 2.f;
    t->opacity = 1.f;
    t->copied = -1;
    t->s = t->v = 1.f;
    trig_of[obj] = ntrigs++;
    return t;
}

void trig2_parse_object(int obj, char **tokens, int count) {
    ensure_arrays();
    if (!trig_of || !og_start || !og_count) return;

    int id = objects.id[obj];
    Trig *t = NULL;
    bool spawn_only = false;

    for (int i = 0; i + 1 < count; i += 2) {
        int key = atoi(tokens[i]);
        const char *v = tokens[i + 1];

        if (key == 57) {
            // its groups
            og_start[obj] = og_len;
            const char *p = v;
            while (*p && og_count[obj] < MAX_GROUPS_PER_OBJECT) {
                int g = atoi(p);
                if (g > 0 && g < MAX_GROUP) {
                    if (og_len == og_cap) {
                        og_cap = og_cap ? og_cap * 2 : 4096;
                        og_data = realloc(og_data, sizeof(u16) * og_cap);
                    }
                    og_data[og_len++] = g;
                    og_count[obj]++;
                    if (g > st.max_group) st.max_group = g;
                }
                while (*p && *p != '.') p++;
                if (*p == '.') p++;
            }
            continue;
        }
        if (key == 62) spawn_only = atoi(v) != 0;
        // a collectable's item id (80) and sub-count (78), and what makes it a
        // pickup at all (79 in 2.1 levels; 2.2 renamed it to 381). The item id
        // alone is not enough: count and counter-label triggers carry it too,
        // and they are not collectables (gd3ds-2.1 marks it the same way)
        if (key == 80 || key == 78 || key == 79 || key == 381) {
            ensure_pickup_arrays(nobjs);
            if (pickup_item) {
                if (key == 80) pickup_item[obj] = atoi(v);
                else if (key == 78) { if (atoi(v)) pickup_sub[obj] = 1; }
                else if (atoi(v)) pickup_flag[obj] = 1;
            }
        }
        if (key == 32 && trig2_obj_scale) {
            // its size: drawn and collides that big
            float sc = atof(v);
            if (sc > 0 && sc != 1.f) {
                trig2_obj_scale[obj] = sc;
                objects.width[obj] *= sc;
                objects.height[obj] *= sc;
            }
        }
        if ((key == 128 || key == 129) && trig2_obj_scale) {
            // GD 2.0's object scale (x, y). High Life's blocks and pits use
            // 1.2, 2, 0.5...; without them the sprite and its children stayed
            // at 1x and the level looked broken. This port keeps one scale:
            // the levels use the same x and y here
            float sc = atof(v);
            if (sc > 0 && sc != 1.f && trig2_obj_scale[obj] == 1.f) {
                trig2_obj_scale[obj] = sc;
                objects.width[obj] *= sc;
                objects.height[obj] *= sc;
            }
        }
    }

    if (id == TRIG_ROTATE) has_rotations = true;
    // any trigger can be spawn-only (color ones too): keep that
    if (!has_params(id) && !spawn_only) return;
    t = new_trig(obj);
    t->spawn_only = spawn_only;
    if (!has_params(id)) return;
    if (id == TRIG_COUNT) {
        if (count_n == count_cap) {
            int cap = count_cap ? count_cap * 2 : 16;
            int *grown = realloc(count_objs, sizeof(int) * cap);
            if (grown) { count_objs = grown; count_cap = cap; }
        }
        if (count_n < count_cap) count_objs[count_n++] = obj;
    }

    for (int i = 0; i + 1 < count; i += 2) {
        int key = atoi(tokens[i]);
        const char *v = tokens[i + 1];
        switch (key) {
            case 51: t->target = (u16)atoi(v); col_note_used(t->target); break;
            case 28: t->dx = atof(v); break;
            case 29: t->dy = atof(v); break;
            case 30: t->easing = (u8)atoi(v); break;
            case 85: t->rate = atof(v); break;
            case 58: t->lock_x = atoi(v) != 0; break;
            case 59: t->lock_y = atoi(v) != 0; break;
            case 35: t->opacity = atof(v); break;
            case 45: t->fade_in = atof(v); break;
            case 46: t->hold = atof(v); break;
            case 47: t->fade_out = atof(v); break;
            case 48: t->pulse_mode = (u8)atoi(v); break;
            case 52: t->pulse_target = (u8)atoi(v); break;
            case 50: t->copied = atoi(v); break;
            case 56: t->activate = atoi(v) != 0; break;
            case 63: t->spawn_delay = atof(v); break;
            case 65: t->main_only = atoi(v) != 0; break;
            case 66: t->detail_only = atoi(v) != 0; break;
            // GD 2.1 item counts
            case 80: t->item_id = atoi(v); break;
            case 76: t->anim = atoi(v); break;
            case 77: t->target_count = atoi(v); break;
            case 88: t->count_mode = (u8)atoi(v); break;
            case 104: t->count_multi = atoi(v) != 0; break;
            // rotate trigger
            case 68: t->rotate_deg = atof(v); break;
            case 69: t->rotate_deg += (float)atoi(v) * 360.f; break; // times360
            case 70: t->rotate_lock = atoi(v) != 0; break; // lock object rotation
            case 71: t->center_group = (u16)atoi(v); break;
            case 49: {
                // "hue a saturation a value a s_add a v_add"
                float f[5] = { 0, 1, 1, 0, 0 };
                const char *p = v;
                for (int k = 0; k < 5 && *p; k++) {
                    f[k] = atof(p);
                    while (*p && *p != 'a') p++;
                    if (*p == 'a') p++;
                }
                t->h = f[0]; t->s = f[1]; t->v = f[2];
                t->s_add = f[3] != 0; t->v_add = f[4] != 0;
                break;
            }
        }
    }
#ifdef __PSP__
    if (id == TRIG_COUNT || id == TRIG_INSTANT_COUNT || (pickup_item && obj < nobjs && pickup_item[obj] >= 0))
        psp_log("PARSED id %d obj %d item %d target %d group %d act %d multi %d mode %d\n",
                id, obj, t->item_id, t->target_count, t->target, t->activate, t->count_multi, t->count_mode);
#endif
}

void trig2_level_loaded(void) {
    if (!og_count) return;

    // the objects of each group
    memset(gm_start, 0, sizeof(gm_start));
    for (int o = 0; o < nobjs; o++)
        for (int k = 0; k < og_count[o]; k++)
            gm_start[og_data[og_start[o] + k] + 1]++;
    for (int g = 0; g < MAX_GROUP; g++)
        gm_start[g + 1] += gm_start[g];
    free(gm_data);
    gm_data = malloc(sizeof(int) * (gm_start[MAX_GROUP] + 1));
    int fill[MAX_GROUP];
    memcpy(fill, gm_start, sizeof(fill));
    for (int o = 0; o < nobjs; o++)
        for (int k = 0; k < og_count[o]; k++)
            gm_data[fill[og_data[og_start[o] + k]]++] = o;

    free(orig_x);
    free(orig_y);
    orig_x = malloc(sizeof(float) * nobjs);
    orig_y = malloc(sizeof(float) * nobjs);
    if (orig_x && orig_y) {
        memcpy(orig_x, objects.x, sizeof(float) * nobjs);
        memcpy(orig_y, objects.y, sizeof(float) * nobjs);
    }

    free(orig_rot); free(rot_dx); free(rot_dy); free(rot_ang);
    orig_rot = malloc(sizeof(float) * nobjs);
    rot_dx = calloc(nobjs, sizeof(float));
    rot_dy = calloc(nobjs, sizeof(float));
    rot_ang = calloc(nobjs, sizeof(float));
    if (orig_rot && rot_dx && rot_dy && rot_ang) {
        memcpy(orig_rot, objects.rotation, sizeof(float) * nobjs);
    } else {
        free(orig_rot); orig_rot = NULL;
        free(rot_dx); rot_dx = NULL;
        free(rot_dy); rot_dy = NULL;
        free(rot_ang); rot_ang = NULL;
    }

    trig2_reset();
}

void trig2_free(void) {
    free(trigs); trigs = NULL; ntrigs = trigs_cap = 0;
    free(count_objs); count_objs = NULL; count_n = count_cap = 0;
    free(trig_of); trig_of = NULL;
    free(og_start); og_start = NULL;
    free(og_count); og_count = NULL;
    free(og_data); og_data = NULL; og_len = og_cap = 0;
    free(gm_data); gm_data = NULL;
    free(orig_x); orig_x = NULL;
    free(orig_y); orig_y = NULL;
    free(orig_rot); orig_rot = NULL;
    free(rot_dx); rot_dx = NULL;
    free(rot_dy); rot_dy = NULL;
    free(rot_ang); rot_ang = NULL;
    has_rotations = false;
    free(trig2_obj_scale); trig2_obj_scale = NULL;
    memset(gm_start, 0, sizeof(gm_start));
    nobjs = 0;
    st.max_group = 0;
}

/* ---- group state ---------------------------------------------------- */

bool trig2_is_trigger(int obj);
bool trig2_spawn_only(int obj);
static bool is_trigger_obj(int obj) {
    int id = objects.id[obj];
    // (a text and a counter label have no sprite either, but they move:
    // graphics.c draws them. Without the label here, Fingerdash's counter
    // stayed up where the level put it while the "/ 10" beside it dropped
    // with the group, so it was drawn above the screen and never showed)
    if (id == TEXT_OBJECT || id == COUNTER_LABEL) return false;
    // Skip only real triggers (by ID/type), not visual objects that happen
    // to have no base texture (e.g. 2.1 gradient objects).
    return is_color_trigger(id) || trig2_spawn_only(obj) || has_params(id) || trig2_is_trigger(obj);
}

// every grouped object where its groups' offsets put it, and off when one
// of its groups is
static void place_objects(void) {
    if (!og_count || !orig_x) return;
    for (int o = 0; o < nobjs; o++) {
        if (!og_count[o]) continue;
        float dx = 0, dy = 0;
        bool off = false;
        for (int k = 0; k < og_count[o]; k++) {
            Group *g = &st.groups[og_data[og_start[o] + k]];
            dx += g->dx;
            dy += g->dy;
            off |= g->off;
        }
        objects.toggled[o] = off;
        if (is_trigger_obj(o)) continue;
        float x = orig_x[o] + dx, y = orig_y[o] + dy;
        if (has_rotations) {
            x += rot_dx[o];
            y += rot_dy[o];
            objects.rotation[o] = orig_rot[o] + rot_ang[o];
        }
        if (x != objects.x[o] || y != objects.y[o]) {
            float ox = objects.x[o], oy = objects.y[o];
            objects.x[o] = x;
            objects.y[o] = y;
            move_object_section(o, ox, oy);
        }
    }
}

void trig2_reset(void) {
    int max_group = st.max_group;
    memset(&st, 0, sizeof(st));
    st.max_group = max_group;
    for (int g = 0; g < MAX_GROUP; g++) st.groups[g].alpha = 1.f;
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    npulsed = 0;
    group_pulses = 0;
    item_counts_reset();
    if (trigs) for (int i = 0; i < ntrigs; i++) trigs[i].count_prev_set = false;
    if (has_rotations) {
        memset(rot_dx, 0, sizeof(float) * nobjs);
        memset(rot_dy, 0, sizeof(float) * nobjs);
        memset(rot_ang, 0, sizeof(float) * nobjs);
    }
    place_objects();
}

static void move_group(int g, float dx, float dy) {
    if ((!dx && !dy) || g <= 0 || g >= MAX_GROUP || !gm_data) return;
    st.groups[g].dx += dx;
    st.groups[g].dy += dy;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (is_trigger_obj(o)) continue;
        float ox = objects.x[o], oy = objects.y[o];
        objects.x[o] += dx;
        objects.y[o] += dy;
        move_object_section(o, ox, oy);
    }
}

// rotate a group's objects around (cx,cy) by ddeg degrees.
// GD 2.1: position rotates by -angleDelta (screen coords), sprite rotation by +angleDelta.
// turns group g around the center group's object, read live: GD's rotate
// trigger names a group (71), not an object, and that group can hold many
// (Fingerdash's rotate target 7 turns around a group of 5, 21 around 191).
// Taking its single object and giving up when there was not exactly one left
// those turns doing nothing at all.
static void rotate_group(int g, int center, float ddeg, bool lock_rotation) {
    if (!ddeg || g <= 0 || g >= MAX_GROUP || !gm_data || !has_rotations) return;
    bool has_center = false;
    float cx = 0, cy = 0;
    if (center > 0 && center < MAX_GROUP) {
        for (int i = gm_start[center]; i < gm_start[center + 1]; i++) {
            int o = gm_data[i];
            if (is_trigger_obj(o)) continue;
            cx = objects.x[o];
            cy = objects.y[o];
            has_center = true;
            break;
        }
    }
    float rad = -ddeg * (3.14159265f / 180.f);
    float c = cosf(rad), s = sinf(rad);
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (is_trigger_obj(o)) continue;
        float ox = objects.x[o], oy = objects.y[o];
        float nx = ox, ny = oy;
        if (has_center) {
            float dx = ox - cx, dy = oy - cy;
            nx = cx + dx * c - dy * s;
            ny = cy + dx * s + dy * c;
            objects.x[o] = nx;
            objects.y[o] = ny;
        }
        // kept as an offset, the way the groups' moves are: baking it into
        // orig_x lost it on every checkpoint restore
        rot_dx[o] += nx - ox;
        rot_dy[o] += ny - oy;
        if (!lock_rotation) {
            objects.rotation[o] += ddeg;
            rot_ang[o] += ddeg;
            if (objects.rotation[o] > 360.f || objects.rotation[o] < -360.f)
                objects.rotation[o] = fmodf(objects.rotation[o], 360.f);
        }
        move_object_section(o, ox, oy);
    }
}

static void run_spawn(int g);

// (spawn: turning a group on also fires its spawn-only triggers, as GD's
// toggleGroup does. Fingerdash's counter depends on it: its instant counts
// turn on group 225, which holds only a spawn trigger, nothing else)
static bool spawn_running;

static void toggle_group_ex(int g, bool on, bool spawn) {
    if (g <= 0 || g >= MAX_GROUP || !gm_data) return;
    st.groups[g].off = !on;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        bool off = false;
        for (int k = 0; k < og_count[o]; k++)
            off |= st.groups[og_data[og_start[o] + k]].off;
        objects.toggled[o] = off;
    }
    // a spawn trigger can turn on a group that spawns again: gd3ds guards it
    if (on && spawn && !spawn_running) {
        spawn_running = true;
        run_spawn(g);
        spawn_running = false;
    }
}

static void toggle_group(int g, bool on) {
    toggle_group_ex(g, on, false);
}

void trig2_toggle_group(int g, bool on) {
    toggle_group(g, on);
}

void trig2_spawn_group(int g) {
    run_spawn(g);
}

bool trig2_get_toggle(int obj, int *group, bool *activate, bool *spawn_only_flag) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return false;
    Trig *t = &trigs[trig_of[obj]];
    if (group) *group = t->target;
    if (activate) *activate = t->activate;
    if (spawn_only_flag) *spawn_only_flag = t->spawn_only;
    return true;
}

/* ---- easing (cocos2d's, which GD uses) ------------------------------ */

static float bounce_out(float t) {
    if (t < 1 / 2.75f) return 7.5625f * t * t;
    if (t < 2 / 2.75f) { t -= 1.5f / 2.75f; return 7.5625f * t * t + 0.75f; }
    if (t < 2.5f / 2.75f) { t -= 2.25f / 2.75f; return 7.5625f * t * t + 0.9375f; }
    t -= 2.625f / 2.75f;
    return 7.5625f * t * t + 0.984375f;
}

static float ease(int type, float rate, float t) {
    const float pi = 3.14159265f;
    float p;
    switch (type) {
        case 1: // ease in out
            t *= 2;
            return t < 1 ? 0.5f * powf(t, rate) : 1.f - 0.5f * powf(2 - t, rate);
        case 2: return powf(t, rate);           // ease in
        case 3: return powf(t, 1.f / rate);     // ease out
        case 4: // elastic in out
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f * 1.5f;
            t = t * 2 - 1;
            if (t < 0) return -0.5f * powf(2, 10 * t) * sinf((t - p / 4) * 2 * pi / p);
            return powf(2, -10 * t) * sinf((t - p / 4) * 2 * pi / p) * 0.5f + 1;
        case 5: // elastic in
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f;
            t -= 1;
            return -powf(2, 10 * t) * sinf((t - p / 4) * 2 * pi / p);
        case 6: // elastic out
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f;
            return powf(2, -10 * t) * sinf((t - p / 4) * 2 * pi / p) + 1;
        case 7: // bounce in out
            return t < 0.5f ? (1 - bounce_out(1 - t * 2)) * 0.5f : bounce_out(t * 2 - 1) * 0.5f + 0.5f;
        case 8: return 1 - bounce_out(1 - t);  // bounce in
        case 9: return bounce_out(t);          // bounce out
        case 10: // exponential in out
            if (t == 0 || t == 1) return t;
            t *= 2;
            return t < 1 ? 0.5f * powf(2, 10 * (t - 1)) : 0.5f * (-powf(2, -10 * (t - 1)) + 2);
        case 11: return t == 0 ? 0 : powf(2, 10 * (t - 1)) - 0.001f; // exponential in
        case 12: return t == 1 ? 1 : -powf(2, -10 * t) + 1;           // exponential out
        case 13: return -0.5f * (cosf(pi * t) - 1);                    // sine in out
        case 14: return -cosf(t * pi / 2) + 1;                         // sine in
        case 15: return sinf(t * pi / 2);                              // sine out
        case 16: { // back in out
            float o = 1.70158f * 1.525f;
            t *= 2;
            if (t < 1) return (t * t * ((o + 1) * t - o)) / 2;
            t -= 2;
            return (t * t * ((o + 1) * t + o)) / 2 + 1;
        }
        case 17: { float o = 1.70158f; return t * t * ((o + 1) * t - o); } // back in
        case 18: { float o = 1.70158f; t -= 1; return t * t * ((o + 1) * t + o) + 1; } // back out
    }
    return t;
}

/* ---- running triggers ----------------------------------------------- */

bool trig2_color_info(int obj, float *opacity, int *copied, float *h, float *s, float *v, bool *s_add, bool *v_add) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return false;
    const Trig *t = &trigs[trig_of[obj]];
    *opacity = t->opacity;
    *copied = t->copied;
    *h = t->h; *s = t->s; *v = t->v;
    *s_add = t->s_add; *v_add = t->v_add;
    return true;
}

// has_params covers the color triggers too, which run_trigger handles before
// it ever gets here: their trig is made at load either way
bool trig2_is_trigger(int obj) {
    if (!trig_of || obj < 0 || obj >= nobjs) return false;
    return trig_of[obj] >= 0 || has_params(objects.id[obj]);
}

bool trig2_spawn_only(int obj) {
    return trig_of && trig_of[obj] >= 0 && trigs[trig_of[obj]].spawn_only;
}

bool trig2_run(int obj) {
    if (!trig_of || trig_of[obj] < 0) return false;
    Trig *t = &trigs[trig_of[obj]];
    int i;

    switch (objects.id[obj]) {
        case TRIG_MOVE:
            for (i = 0; i < MAX_MOVES && st.moves[i].active; i++);
            if (i == MAX_MOVES) return true;
            if (objects.trig_duration[obj] <= 0 && !t->lock_x && !t->lock_y) {
                move_group(t->target, t->dx, t->dy);
                return true;
            }
            st.moves[i] = (Move){ .active = true, .easing = t->easing, .lock_x = t->lock_x, .lock_y = t->lock_y,
                                  .group = t->target, .dx = t->dx, .dy = t->dy,
                                  .dur = objects.trig_duration[obj], .rate = t->rate };
            return true;

        case TRIG_ALPHA:
            if (t->target > 0 && t->target < MAX_GROUP) {
                Group *g = &st.groups[t->target];
                g->a_from = g->alpha;
                g->a_to = t->opacity;
                g->a_t = 0;
                g->a_dur = objects.trig_duration[obj];
                g->a_active = g->a_dur > 0;
                if (!g->a_active) g->alpha = t->opacity;
            }
            return true;

        case TRIG_TOGGLE:
            toggle_group(t->target, t->activate);
            return true;

        case TRIG_SPAWN:
            for (i = 0; i < MAX_SPAWNS && st.spawns[i].active; i++);
            if (i < MAX_SPAWNS) st.spawns[i] = (Spawn){ true, t->target, t->spawn_delay };
            return true;

        case TRIG_PULSE:
            if (st.npulses >= MAX_PULSES) return true;
            {
                int target = t->target;
                int copied = t->copied;
                if (t->pulse_target == 0) { // color channel
                    target = v2_channel(target);
                    if (copied > 0) copied = v2_channel(copied);
                }
                st.pulses[st.npulses] = (Pulse){
                    .active = true, .target_type = t->pulse_target, .hsv = t->pulse_mode == 1,
                    .s_add = t->s_add, .v_add = t->v_add, .main_only = t->main_only, .detail_only = t->detail_only,
                    .target = (u16)target, .copied = copied,
                    .color = { objects.trig_colorR[obj], objects.trig_colorG[obj], objects.trig_colorB[obj] },
                    .h = t->h, .s = t->s, .v = t->v,
                    .fade_in = t->fade_in, .hold = t->hold, .fade_out = t->fade_out,
                };
                st.npulses++;
            }
            if (t->pulse_target == 1) group_pulses++;
            return true;

        case TRIG_COUNT:
            // watches the item: its group toggles when the count gets there
            for (i = 0; i < MAX_COUNTS && st.counts[i].live; i++);
            if (i < MAX_COUNTS) {
            // item 0 is a real item no pickup ever adds to: GD leaves this
            // trigger dead, and Fingerdash's is (80=0, target group 1 and
            // deactivate). Pointing it at item 1 made it fire and switch
            // group 1 off, which holds the portal decorations at the wave's
            // end. The counter and the coins run on the instant counts
                st.counts[i] = (CountWatch){ true, (u16)t->item_id, (u16)t->target,
                                             t->target_count, t->activate };
                if (get_item_count(t->item_id) == t->target_count) {
                    st.counts[i].live = false;
                    toggle_group(t->target, t->activate);
                }
            }
            return true;

        case TRIG_INSTANT_COUNT:
        {
            int v = get_item_count(t->item_id);
            bool pass = (t->count_mode == 0) ? (v == t->target_count)
                      : (t->count_mode == 1) ? (v > t->target_count)
                                             : (v < t->target_count);
            if (pass) toggle_group_ex(t->target, t->activate, true);
            return true;
        }

        case TRIG_STOP:
            for (int k = 0; k < MAX_MOVES; k++)
                if (st.moves[k].active && st.moves[k].group == t->target) st.moves[k].active = false;
            for (int k = 0; k < MAX_ROTATES; k++)
                if (st.rotates[k].active && st.rotates[k].group == t->target) st.rotates[k].active = false;
            return true;

        case TRIG_ANIMATE:
            // the group's monsters play this animation from now on
            if (t->target > 0 && t->target < MAX_GROUP) {
                st.groups[t->target].anim1 = (unsigned char)(t->anim + 1);
                st.groups[t->target].anim_t0 = st.clock;
            }
            return true;

        case TRIG_ROTATE:
            // a checkpoint brought this trigger's rotation back and it is still
            // running: it must not start a second one. GD's checkpoint holds the
            // trigger's own state, so touching it again carries on with the turn
            // already in progress. Starting another one turned the group twice
            // per frame, which is what made it go faster after a death near it.
            for (i = 0; i < MAX_ROTATES; i++)
                if (st.rotates[i].active && st.rotates[i].source_obj == obj &&
                    st.rotates[i].from_checkpoint) {
                    st.rotates[i].from_checkpoint = false;
#ifdef __PSP__
                    if (psp_rot_probe > 0)
                        psp_log("ROTARM reuse obj %d group %d t %.2f/%.2f applied %.1f\n",
                                obj, st.rotates[i].group, st.rotates[i].t,
                                st.rotates[i].dur, st.rotates[i].applied_deg);
#endif
                    return true;
                }
            // no duration: the turn happens all at once (wiidash does this)
            if (objects.trig_duration[obj] <= 0) {
                rotate_group(t->target, t->center_group, t->rotate_deg, t->rotate_lock);
                return true;
            }
            for (i = 0; i < MAX_ROTATES && st.rotates[i].active; i++);
            if (i == MAX_ROTATES) return true;
            {
                st.rotates[i] = (Rotate){
                    .active = true, .group = t->target, .center_group = t->center_group,
                    .lock_rotation = t->rotate_lock,
                    .easing = t->easing, .rate = t->rate > 0 ? t->rate : 2.f,
                    .total_deg = t->rotate_deg, .dur = objects.trig_duration[obj], .t = 0,
                    .source_obj = obj, .from_checkpoint = false
                };
#ifdef __PSP__
                if (psp_rot_probe > 0) {
                    int n = 0;
                    for (int k = 0; k < MAX_ROTATES; k++)
                        if (st.rotates[k].active && st.rotates[k].group == t->target) n++;
                    psp_log("ROTARM new   obj %d group %d center %d dur %.2f (active on this group: %d)\n",
                            obj, t->target, t->center_group, objects.trig_duration[obj], n);
                }
#endif
            }
            return true;
    }
    return false;
}

static void run_spawn(int g) {
    if (g <= 0 || g >= MAX_GROUP || !gm_data) return;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (trig_of[o] >= 0 && trigs[trig_of[o]].spawn_only && !objects.toggled[o])
            run_trigger(o);
    }
}

// a teleport moves the player without moving him through the level: the moves
// that follow the player must not take the jump (High Life's monster followed
// him down the map), and a lock across the jump belongs to the section that
// ended, so it stops
void trig2_player_teleported(void) {
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (m->active && (m->lock_x || m->lock_y))
            m->active = false;
    }
}

void trig2_update(float dt) {
    float pdx = state.player.x - st.player_x;
    float pdy = state.player.y - st.player_y;
    st.player_x = state.player.x;
    st.player_y = state.player.y;

    // the GD 2.1 count triggers: fire on the edge of reaching their target
    for (int k = 0; k < count_n; k++) {
        int o = count_objs[k];
        if (trig_of[o] < 0) continue;
        Trig *t = &trigs[trig_of[o]];
        if (!t->count_prev_set) { t->count_prev_set = true; t->count_prev = get_item_count(t->item_id); }
        int v = get_item_count(t->item_id);
        if (v == t->target_count && v != t->count_prev) {
            toggle_group(t->target, t->activate);
#ifdef __PSP__
            psp_log("COUNT fired item %d v %d target %d group %d\n", t->item_id, v, t->target_count, t->target);
#endif
            if (!t->count_multi) t->count_prev_set = false; // one shot unless multi
        }
        t->count_prev = v;
    }

    if (!gm_data) return;

    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (!m->active) continue;
        m->t += dt;
        float p = m->dur > 0 ? m->t / m->dur : 1;
        if (p > 1) p = 1;
        float e = ease(m->easing, m->rate, p);
        float tx = m->dx * e, ty = m->dy * e;
        float ddx = tx - m->done_x, ddy = ty - m->done_y;
        m->done_x = tx;
        m->done_y = ty;
        if (m->lock_x) ddx += pdx;
        if (m->lock_y) ddy += pdy;
        move_group(m->group, ddx, ddy);
        if (p >= 1) m->active = false;
    }

    for (int g = 1; g <= st.max_group; g++) {
        Group *gr = &st.groups[g];
        if (!gr->a_active) continue;
        gr->a_t += dt;
        float p = gr->a_t / gr->a_dur;
        if (p >= 1) { p = 1; gr->a_active = false; }
        gr->alpha = gr->a_from + (gr->a_to - gr->a_from) * p;
    }

    for (int i = 0; i < MAX_SPAWNS; i++) {
        Spawn *s = &st.spawns[i];
        if (!s->active) continue;
        s->left -= dt;
        if (s->left <= 0) {
            s->active = false;
            run_spawn(s->group);
        }
    }

    st.clock += dt;

    // GD 2.1 rotate triggers: rotate a group around a center object
    for (int i = 0; i < MAX_ROTATES; i++) {
        Rotate *r = &st.rotates[i];
        if (!r->active) continue;
        r->t += dt;
        float prog = r->dur > 0 ? r->t / r->dur : 1.f;
        if (prog > 1.f) prog = 1.f;
        float eased = ease(r->easing, r->rate, prog);
        float target_deg = r->total_deg * eased;
        float ddeg = target_deg - r->applied_deg;
        r->applied_deg = target_deg;
        if (ddeg != 0.f)
            rotate_group(r->group, r->center_group, ddeg, r->lock_rotation);
        if (prog >= 1.f) r->active = false;
    }

    // advance pulses and compact to keep activation order contiguous
    for (int i = 0; i < st.npulses; ) {
        Pulse *p = &st.pulses[i];
        p->t += dt;
        if (p->t >= p->fade_in + p->hold + p->fade_out) {
            if (p->target_type == 1 && group_pulses > 0) group_pulses--;
            for (int j = i; j < st.npulses - 1; j++) st.pulses[j] = st.pulses[j + 1];
            st.npulses--;
            continue;
        }
        i++;
    }
}

/* ---- pulses --------------------------------------------------------- */

static float pulse_strength(const Pulse *p) {
    if (p->fade_in > 0 && p->t < p->fade_in) return p->t / p->fade_in;
    if (p->t < p->fade_in + p->hold) return 1;
    if (p->fade_out > 0) {
        float s = 1 - (p->t - p->fade_in - p->hold) / p->fade_out;
        return s < 0 ? 0 : (s > 1 ? 1 : s);
    }
    return 0;
}

static Color apply_hsv(Color c, const Pulse *p) {
    return col_apply_hsv(c, p->h, p->s, p->v, p->s_add, p->v_add);
}

static Color lerp_color(Color a, Color b, float k) {
    Color c;
    c.r = (unsigned char)(a.r + (b.r - a.r) * k);
    c.g = (unsigned char)(a.g + (b.g - a.g) * k);
    c.b = (unsigned char)(a.b + (b.b - a.b) * k);
    return c;
}

// what a pulse turns a color into, at full strength.
// `own_base` is the target's non-pulsed color this frame (after copies).
static Color pulse_target(const Pulse *p, Color own_base) {
    if (!p->hsv) return p->color;
    Color src = own_base;
    if (p->copied > 0) {
        int copied = v2_channel(p->copied);
        int sidx = get_col_channel_index(copied);
        // prefer a tracked non-pulsed base if that channel is being pulsed
        src = channels[sidx].color;
        for (int j = 0; j < npulsed; j++) {
            if (pulsed[j] == sidx) { src = pulsed_base[j]; break; }
        }
    }
    return apply_hsv(src, p);
}

void trig2_unpulse_channels(void) {
    for (int i = npulsed - 1; i >= 0; i--)
        channels[pulsed[i]].color = pulsed_base[i];
    npulsed = 0;
}

void trig2_pulse_channels(void) {
    col_apply_copies(); // copied channels first: pulses go on top
    for (int i = 0; i < st.npulses; i++) {
        const Pulse *p = &st.pulses[i];
        if (!p->active || p->target_type != 0) continue;
        int idx = get_col_channel_index(v2_channel(p->target));

        int slot = -1;
        for (int j = 0; j < npulsed; j++) {
            if (pulsed[j] == idx) { slot = j; break; }
        }
        if (slot < 0) {
            if (npulsed >= MAX_PULSES) continue;
            slot = npulsed++;
            pulsed[slot] = idx;
            pulsed_base[slot] = channels[idx].color; // non-pulsed base (after copies)
        }

        // chain in activation order: blend base progresses, target from non-pulsed bases
        Color own_base = pulsed_base[slot];
        Color base = channels[idx].color;
        channels[idx].color = lerp_color(base, pulse_target(p, own_base), pulse_strength(p));
    }
}

void trig2_object_color(int obj, int col_type, Color *color, float *opacity) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return;

    for (int k = 0; k < og_count[obj]; k++) {
        int g = og_data[og_start[obj] + k];
        *opacity *= st.groups[g].alpha;

        // most frames have no group pulses at all; the 64 slots per group
        // and sprite were checked for nothing
        if (!group_pulses) continue;

        for (int i = 0; i < st.npulses; i++) {
            const Pulse *p = &st.pulses[i];
            if (!p->active || p->target_type != 1 || p->target != g) continue;
            bool is_main = col_type == COLOR_TYPE_BASE;
            bool is_detail = col_type == COLOR_TYPE_DETAIL;
            if (p->main_only && !is_main) continue;
            if (p->detail_only && !is_detail) continue;
            if (!p->main_only && !p->detail_only && !is_main && !is_detail) continue;
            // for group pulses, HSV-without-copy targets the object's own color (gd3ds-2.1)
            Color own = *color;
            *color = lerp_color(own, pulse_target(p, own), pulse_strength(p));
        }
    }
}

/* graphics.c: every group the object is in is at alpha 0 (an alpha trigger
faded it out), so it draws nothing this frame: the scan of the objects skips
it instead of making its sprites for the sort and the draw to throw away */
bool trig2_object_hidden(int obj) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return false;

    for (int k = 0; k < og_count[obj]; k++)
        if (st.groups[og_data[og_start[obj] + k]].alpha > 0.f) return false;

    return true;
}

/* graphics.c: the animation an animate trigger gave the object (through any
of its groups, the latest one), and how long it has played; -1: none */
int trig2_object_anim(int obj, float *since) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return -1;
    int best = -1;
    float t0 = 0;
    for (int k = 0; k < og_count[obj]; k++) {
        const Group *g = &st.groups[og_data[og_start[obj] + k]];
        if (g->anim1 && (best < 0 || g->anim_t0 >= t0)) {
            best = g->anim1 - 1;
            t0 = g->anim_t0;
        }
    }
    if (best >= 0 && since) *since = st.clock - t0;
    return best;
}

// a count trigger watching this item fires when the count gets to its target
static void count_watch_check(int item, int value) {
    for (int i = 0; i < MAX_COUNTS; i++) {
        CountWatch *c = &st.counts[i];
        if (c->live && c->item == item && value == c->count) {
            c->live = false;
            toggle_group_ex(c->group, c->activate, true);
#ifdef __PSP__
            psp_log("COUNTWATCH fired item %d value %d group %d act %d\n", c->item, value, c->group, c->activate);
#endif
        }
    }
}

/* ---- practice checkpoints ------------------------------------------- */

// only the groups the level uses (up to its highest), not all MAX_GROUP:
// there can be a hundred checkpoints
typedef struct {
    Move moves[MAX_MOVES];
    Spawn spawns[MAX_SPAWNS];
    Pulse pulses[MAX_PULSES];
    Rotate rotates[MAX_ROTATES];
    int npulses;
    int ngroups;
    float *rot;          // rot_dx, rot_dy, rot_ang (a level with rotations)
    u8 *act;             // which triggers/collectables had already run
    Group groups[];
} Snapshot;

void *trig2_save(void) {
    int n = st.max_group + 1;
    Snapshot *s = malloc(sizeof(Snapshot) + sizeof(Group) * n);
    if (!s) return NULL;
    memcpy(s->moves, st.moves, sizeof(st.moves));
    memcpy(s->spawns, st.spawns, sizeof(st.spawns));
    memcpy(s->pulses, st.pulses, sizeof(st.pulses));
    memcpy(s->rotates, st.rotates, sizeof(st.rotates));
    s->act = NULL;
    if (objects.activated && nobjs > 0 && (s->act = malloc(nobjs)))
        memcpy(s->act, objects.activated, nobjs);
    s->rot = NULL;
    if (has_rotations && (s->rot = malloc(sizeof(float) * 3 * nobjs))) {
        memcpy(s->rot, rot_dx, sizeof(float) * nobjs);
        memcpy(s->rot + nobjs, rot_dy, sizeof(float) * nobjs);
        memcpy(s->rot + 2 * nobjs, rot_ang, sizeof(float) * nobjs);
    }
    s->npulses = st.npulses;
    s->ngroups = n;
    memcpy(s->groups, st.groups, sizeof(Group) * n);
    return s;
}

void trig2_restore(const void *snapshot) {
    if (!snapshot) {
        trig2_reset();
        return;
    }
    const Snapshot *s = snapshot;
    trig2_reset();
    memcpy(st.moves, s->moves, sizeof(st.moves));
    memcpy(st.spawns, s->spawns, sizeof(st.spawns));
    memcpy(st.pulses, s->pulses, sizeof(st.pulses));
    memcpy(st.rotates, s->rotates, sizeof(st.rotates));
    // gd3ds marks every buffer a checkpoint restored and still running: the
    // trigger starts no second one for it (uploadToRotateBuffer's guard)
    for (int i = 0; i < MAX_ROTATES; i++)
        st.rotates[i].from_checkpoint = st.rotates[i].active;
#ifdef __PSP__
    if (psp_rot_probe > 0) {
        int n = 0;
        for (int i = 0; i < MAX_ROTATES; i++) if (st.rotates[i].active) {
            if (n < 6)
                psp_log("ROTREST2 obj %d group %d t %.2f/%.2f applied %.1f\n",
                        st.rotates[i].source_obj, st.rotates[i].group, st.rotates[i].t,
                        st.rotates[i].dur, st.rotates[i].applied_deg);
            n++;
        }
        psp_log("ROTREST2 live %d\n", n);
    }
#endif
    if (has_rotations && s->rot) {
        memcpy(rot_dx, s->rot, sizeof(float) * nobjs);
        memcpy(rot_dy, s->rot + nobjs, sizeof(float) * nobjs);
        memcpy(rot_ang, s->rot + 2 * nobjs, sizeof(float) * nobjs);
    }
    // restore the trigger state exactly as it was. gd3ds never re-activates
    // triggers on a respawn; re-activating the ones ahead of the player made a
    // finished rotate/move fire again on top of the offsets the snapshot had
    // already brought back (the "7-8 blocks ahead" band). Only collectables
    // come back: their item counts reset, so one left activated would never
    // count again.
    if (s->act && objects.activated)
        memcpy(objects.activated, s->act, nobjs);
    st.npulses = s->npulses;
    if (st.npulses < 0) st.npulses = 0;
    if (st.npulses > MAX_PULSES) st.npulses = MAX_PULSES;
    group_pulses = 0;
    for (int i = 0; i < st.npulses; i++)
        if (st.pulses[i].active && st.pulses[i].target_type == 1) group_pulses++;
    memcpy(st.groups, s->groups, sizeof(Group) * (s->ngroups < MAX_GROUP ? s->ngroups : MAX_GROUP));
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    npulsed = 0;
    place_objects();

    // collectables only: item counts restarted, so a pickup that stayed
    // activated would never add its item again. Triggers keep the activated
    // state from the checkpoint snapshot (gd3ds does the same).
    for (int o = 0; o < nobjs; o++) {
        if (objects.x[o] < state.player.x) continue;
        if (pickup_item && pickup_item[o] >= 0) {
            objects.activated[o] = 0;
            objects.toggled[o] = false;
        }
    }
}

void trig2_free_snapshot(void *snapshot) {
    if (!snapshot) return;
    Snapshot *s = snapshot;
    free(s->act);
    free(s->rot);
    free(snapshot);
}
#endif
