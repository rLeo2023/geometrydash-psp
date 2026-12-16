#include "graphics.h"
#include "c2d/base.h"
#include "c2d/spritesheet.h"
#include "objects.h"
#include "main.h"
#include "math_helpers.h"
#include "color_channels.h"
#include <stdlib.h>
#include <math.h>
#include "mp3_player.h"
#include "icons.h"
#include "menus/icon_kit.h"
#include "menus/palette_kit.h"

#include "player/player.h"
#include "state.h"
#include "player/collision.h"

#include "utils/gfx.h"

#include "particles/object_particles.h"
#include "particles/circles.h"
#include "particles/coin_effect.h"
#include "particles/key_effect.h"

#include "menus/settings.h"
#include "menus/gameplay.h"

#include "menus/core/ui_screen.h"

#include "fonts/bigFont.h"
#include "fonts/level_fonts.h"
#include "particles/rays.h"
#include "practice.h"

#include "save/saving.h"
#include "menus/level_select.h"

#ifdef __PSP__
#include "../psp/src/psp_port.h"
#include "triggers_v2.h"
#endif

const Color white = { 255, 255, 255 };

#ifdef __PSP__
int psp_dump_glow_budget = 0;
#endif

int sprite_count = 0;

static bool blending_state = false;

C2D_SpriteSheet spriteSheet;
C2D_SpriteSheet spriteSheet2;
C2D_SpriteSheet glowSheet;
C2D_SpriteSheet bgSheet;
C2D_SpriteSheet bg2Sheet;
C2D_SpriteSheet groundSheet;
C2D_SpriteSheet iconSheet;
C2D_SpriteSheet trailSheet;
C2D_SpriteSheet particleSheet;
#ifdef __PSP__
// gfx/fx/boost.t3s: GD's fireBoost_001.png, the flame under the robot's feet
C2D_SpriteSheet boostSheet;
#endif

static SortItem buf_a[MAX_SPRITES];
static SortItem buf_b[MAX_SPRITES];

static SpriteObject viewable_objects[MAX_SPRITES];
static SpriteObject *viewable_objects_ptr[MAX_SPRITES];

#ifdef __PSP__
// every object's widest half-extent, in world units, from the sprites it
// draws (cache_all_sprites): the scan culls with it, not with a flat 60
static float object_cull_radius[GAME_OBJECT_COUNT];
#define CULL_MARGIN 60.f
#endif

bool p1_trail = false;
int current_fading_effect = FADE_NONE;
int current_pulserod_ball_image = 0;

SpriteTemplate sprite_templates[GAME_OBJECT_COUNT]; // global cache

float touch_effect_drag_timer = 0.f;

#ifdef __PSP__
// the 2.0 objects' sheet (psp/tools/mkv2sheet.py, from the user's GD): may
// not be there, then those objects draw nothing
C2D_SpriteSheet spriteSheetV2;
// GD 2.1's objects (psp/tools/import2p1.py): their sprites in two sheets of
// their own, from SHEET_2P1_START and SHEET_ANIM_START (main.c loads them)
C2D_SpriteSheet spriteSheet2p1;
C2D_SpriteSheet spriteSheetAnim;
// the dash fire/outline (GD 2.1): romfs:/gfx/playerEffects.psheet
C2D_SpriteSheet player_effects_sheet;

// GD 2.0's animated objects, as wiidash animates them (psp/tools/wii2objects.py):
// fire, water and the loading circles swap sprites (FrameAnim); monsters and
// the sludge move their parts (SkelAnim, from GD's plists). A "slot" is one
// of the row's sprites: 0 the object's own, then each detail's
typedef struct { float x, y, sx, sy, rot; } AnimPose;
typedef struct {
    short id;
    unsigned char fps, frames, slots, own_clock;
    const short *tex;             // frames x slots
    const unsigned char *flip;    // per frame: drawn flipped
    const float *scale;           // per slot
} FrameAnim;
typedef struct {
    short id;
    unsigned char fps, frames, parts, slots;
    const unsigned char *part_of; // per slot, the plist's part it is
    const AnimPose *poses;        // frames x parts
} SkelAnim;
#include "objects_v2_anim.inc"
/* the GD 2.1 frame-swap objects (psp/tools/import2p1.py) */
static const FrameAnim frame_anims_2p1[];
#include "objects_2p1_anim.inc"
#include "objects_2p1_dragon.inc"

static float anim_clock;

void obj_anim_tick(float dt) {
    anim_clock += dt;
    if (anim_clock > 3600.f) anim_clock -= 3600.f;
}

// the lookups were linear, once per object and frame: an id's answer never
// changes, so it is looked up once and kept (NULL too)
#define ANIM_CACHE_MAX 2000
static const FrameAnim *frame_anim_of(int id) {
    static const FrameAnim *cache[ANIM_CACHE_MAX];
    static unsigned char done[ANIM_CACHE_MAX];
    if (id < 0 || id >= ANIM_CACHE_MAX) return NULL;
    if (!done[id]) {
        done[id] = 1;
        for (size_t i = 0; i < sizeof(frame_anims) / sizeof(frame_anims[0]); i++)
            if (frame_anims[i].id == id) { cache[id] = &frame_anims[i]; break; }
        if (!cache[id])
            for (size_t i = 0; i < sizeof(frame_anims_2p1) / sizeof(frame_anims_2p1[0]); i++)
                if (frame_anims_2p1[i].id == id) { cache[id] = &frame_anims_2p1[i]; break; }
    }
    return cache[id];
}

static const SkelAnim *skel_anim_of(int id) {
    static const SkelAnim *cache[ANIM_CACHE_MAX];
    static unsigned char done[ANIM_CACHE_MAX];
    if (id < 0 || id >= ANIM_CACHE_MAX) return NULL;
    if (!done[id]) {
        done[id] = 1;
        for (size_t i = 0; i < sizeof(skel_anims) / sizeof(skel_anims[0]); i++)
            if (skel_anims[i].id == id) { cache[id] = &skel_anims[i]; break; }
        for (size_t i = 0; !cache[id] && i < sizeof(skel_anims_2p1) / sizeof(skel_anims_2p1[0]); i++)
            if (skel_anims_2p1[i].id == id) { cache[id] = (const SkelAnim *)&skel_anims_2p1[i]; break; }
    }
    return cache[id];
}

// the animation an animate trigger asked for (its index in the object's own
// list: the dragon has ten, the monsters one or two)
static const SkelAnim *skel_anim_for(int id, int anim) {
    const SkelAnim *first = NULL;
    int seen = 0;
    for (size_t i = 0; i < sizeof(skel_anims_2p1) / sizeof(skel_anims_2p1[0]); i++) {
        if (skel_anims_2p1[i].id != id) continue;
        if (!first) first = (const SkelAnim *)&skel_anims_2p1[i];
        if (seen++ == anim) return (const SkelAnim *)&skel_anims_2p1[i];
    }
    for (size_t i = 0; i < sizeof(skel_anims) / sizeof(skel_anims[0]); i++) {
        if (skel_anims[i].id != id) continue;
        if (!first) first = &skel_anims[i];
        if (seen++ == anim) return &skel_anims[i];
    }
    return first;
}

// each object its own phase (wiidash starts each one's clock when it shows)
static float anim_time(int obj, bool own) {
    return anim_clock + (own ? (objects.random[obj] & 1023) * (1.f / 256.f) : 0.f);
}

static void skel_pose(const SkelAnim *a, int slot, float t, AnimPose *out) {
    float ft = t * a->fps;
    int f = (int)ft;
    float k = ft - f;
    f %= a->frames;
    int g = (f + 1) % a->frames;
    int part = a->part_of[slot];
    const AnimPose *p = &a->poses[f * a->parts + part];
    const AnimPose *q = &a->poses[g * a->parts + part];
    out->x = p->x + (q->x - p->x) * k;
    out->y = p->y + (q->y - p->y) * k;
    out->sx = p->sx + (q->sx - p->sx) * k;
    out->sy = p->sy + (q->sy - p->sy) * k;
    float d = q->rot - p->rot;
    if (d > 180.f) d -= 360.f;
    if (d < -180.f) d += 360.f;
    out->rot = p->rot + d * k;
}

static C2D_SpriteSheet *get_sprite_sheet(int index, int *rel_index);

// a frame animation's sprite for a slot this frame (false: keep the row's)
static bool frame_sprite(const FrameAnim *a, int slot, float t, C2D_Sprite *spr, float *scale, bool *flip) {
    if (slot < 0 || slot >= a->slots) return false;
    int f = (int)(t * a->fps) % a->frames;
    int tex = a->tex[f * a->slots + slot];
    if (tex < 0) return false;
    int rel;
    C2D_SpriteSheet *sheet = get_sprite_sheet(tex, &rel);
    if (!sheet || !*sheet) return false;
    C2D_Sprite none = { 0 };
    *spr = none;
    C2D_SpriteFromSheet(spr, *sheet, rel);
    C2D_SpriteSetCenter(spr, 0.5f, 0.5f);
    *scale = a->scale[slot];
    *flip = a->flip[f];
    return true;
}
#endif

static C2D_SpriteSheet *get_sprite_sheet(int index, int *rel_index) {
#ifdef __PSP__
    if (index >= SHEET_ANIM_START) {
        *rel_index = index - SHEET_ANIM_START;
        return spriteSheetAnim ? &spriteSheetAnim : NULL;
    }
    if (index >= SHEET_2P1_START) {
        *rel_index = index - SHEET_2P1_START;
        return spriteSheet2p1 ? &spriteSheet2p1 : NULL;
    }
    if (index >= V2_TEXTURE_START) {
        *rel_index = index - V2_TEXTURE_START;
        return spriteSheetV2 ? &spriteSheetV2 : NULL;
    }
#endif
    // Check if index belongs to spritesheet 1 (most objects)
    if (index < SPRITESHEET2_START) {
        *rel_index = index;
        return &spriteSheet;
    }

    // Return spritesheet 2 (portals)
    *rel_index = index - SPRITESHEET2_START;
    return &spriteSheet2;
}

// A texture number to a ready-to-place sprite (the key effect draws its own,
// outside a level object). False if its sheet is not loaded.
bool get_sprite_from_texture(int tex, C2D_Sprite *out) {
    if (!out) return false;

    int rel;
    C2D_SpriteSheet *sheet = get_sprite_sheet(tex, &rel);
    if (!sheet || !*sheet) return false;

    C2D_Sprite none = { 0 };
    *out = none;
    C2D_SpriteFromSheet(out, *sheet, rel);
    C2D_SpriteSetCenter(out, 0.5f, 0.5f);
    return true;
}

// GD 2.0's key bobs up and down while it waits to be taken
#define KEY_FLOAT_AMP 1.5f
#define KEY_FLOAT_PERIOD 0.8f
static inline float key_float_offset(int obj) {
    float phase = objects.x[obj] * 0.05f;
    return KEY_FLOAT_AMP * sinf(6.2831853f * (key_float_time / KEY_FLOAT_PERIOD) + phase);
}

Color get_color_abgr8(u32 color) {
    Color col;
    col.r = R_ABGR8(color);
    col.g = G_ABGR8(color);
    col.b = B_ABGR8(color);

    return col;
}

void update_player_colors() {
    Color p1 = get_color_abgr8(colors[selected_p1]);
    Color p2 = get_color_abgr8(colors[selected_p2]);
    Color glow = get_color_abgr8(colors[selected_glow]);

    set_player_colors(p1, p2, glow);
}

Color get_white_if_black(Color color) {
    if ((color.r | color.g | color.b) == 0) return white;
    
    return color;
}

// Gets p1 color accounting for p1 and p2 being black
Color get_p2_if_black(Color color) {
    // Check if p1 is black
    if ((color.r | color.g | color.b) == 0) {
        // If p1 is also black, return white
        if ((p2_color.r | p2_color.g | p2_color.b) == 0) {
            return white;
        }
        // Else just return p2
        return p2_color;
    }
    
    return color;
}

// Gets p2 color accounting for p1 and p2 being black
Color get_p1_if_black(Color color) {
    // Check if p2 is black
    if ((color.r | color.g | color.b) == 0) {
        // If p1 is also black, return white
        if ((p1_color.r | p1_color.g | p1_color.b) == 0) {
            return white;
        }
        // Else return p1
        return p1_color;
    }
    
    return color;
}

void set_player_colors(Color p1, Color p2, Color glow) {
    p1_color = p1;
    p2_color = p2;
    glow_color = glow;
}

// This might make sprite making faster, im not sure thought
#ifdef __PSP__
// how far a sprite reaches from the object's point, in world units: its own
// offset plus half its size, as a diagonal so any rotation fits
static float sprite_reach(const C2D_Sprite *spr, float ox, float oy, float sx, float sy) {
    float w = spr->image.subtex->width * fabsf(sx);
    float h = spr->image.subtex->height * fabsf(sy);
    float rx = fabsf(ox) + w * 0.5f;
    float ry = fabsf(oy) + h * 0.5f;
    return sqrtf(rx * rx + ry * ry);
}
#endif

#ifdef __PSP__
// one of a 2.0 animation's frames as a sprite (frame_sprite's lookup)
static bool anim_tex_sprite(int tex, C2D_Sprite *out) {
    if (tex < 0) return false;
    int rel;
    C2D_SpriteSheet *sheet = get_sprite_sheet(tex, &rel);
    if (!sheet || !*sheet) return false;
    C2D_Sprite none = { 0 };
    *out = none;
    C2D_SpriteFromSheet(out, *sheet, rel);
    C2D_SpriteSetCenter(out, 0.5f, 0.5f);
    return out->image.subtex != NULL;
}
#endif

#ifdef __PSP__
static u8 obj_color_mask[GAME_OBJECT_COUNT]; // bit 0: has_main, bit 1: has_detail
#define OBJ_HAS_MAIN(id)   ((obj_color_mask[id] & 1) != 0)
#define OBJ_HAS_DETAIL(id) ((obj_color_mask[id] & 2) != 0)
#endif

void cache_all_sprites() {
    for (int id = 0; id < GAME_OBJECT_COUNT; id++) {
        const GameObject* obj = &game_objects[id];
#ifdef __PSP__
        obj_color_mask[id] = (u8)((obj_has_main(obj) ? 1 : 0) | (obj_has_detail(obj) ? 2 : 0));
#endif

        // An object with no sprite of its own can still have children (the 2.1
        // monsters: a -1 texture with detail parts): its children's templates
        // are cached below all the same, the draw loop expects them
        if (obj->texture >= 0) {
            int tex;
            C2D_SpriteSheet *sheet = get_sprite_sheet(obj->texture, &tex);
            if (sheet && *sheet) {
                C2D_SpriteFromSheet(&sprite_templates[id].parent_template, *sheet, tex);
                C3D_TexSetFilter(sprite_templates[id].parent_template.image.tex, GPU_LINEAR, GPU_LINEAR);
                C2D_SpriteSetCenter(&sprite_templates[id].parent_template, 0.5f, 0.5f);
            }
        }

        // Get glow frame
        if (obj->glow_frame >= 0) {
            bool glow_ok = false;
#ifdef __PSP__
            // the 2.0 objects' glows are in their own sheet
            if (obj->glow_frame >= V2_TEXTURE_START) {
                if (spriteSheetV2) {
                    C2D_SpriteFromSheet(&sprite_templates[id].glow_template, spriteSheetV2, obj->glow_frame - V2_TEXTURE_START);
                    glow_ok = sprite_templates[id].glow_template.image.subtex != NULL;
                }
            } else
#endif
            {
                C2D_SpriteFromSheet(&sprite_templates[id].glow_template, glowSheet, obj->glow_frame);
                glow_ok = sprite_templates[id].glow_template.image.subtex != NULL;
            }
            if (glow_ok) {
                C3D_TexSetFilter(sprite_templates[id].glow_template.image.tex, GPU_LINEAR, GPU_LINEAR);
                C2D_SpriteSetCenter(&sprite_templates[id].glow_template, 0.5f, 0.5f);
            }
        }

        // Children
        sprite_templates[id].child_count = obj->child_count;
        if (obj->child_count > 0) {
            sprite_templates[id].child_templates = calloc(obj->child_count, sizeof(C2D_Sprite));
            for (int i = 0; i < obj->child_count; i++) {
                const ChildSprite* c = &obj->children[i];
                if (c->texture < 0) continue;

                int c_tex;
                C2D_SpriteSheet *c_sheet = get_sprite_sheet(c->texture, &c_tex);
                if (!c_sheet || !*c_sheet) continue;

                C2D_SpriteFromSheet(&sprite_templates[id].child_templates[i], *c_sheet, c_tex);
                C3D_TexSetFilter(sprite_templates[id].child_templates[i].image.tex, GPU_LINEAR, GPU_LINEAR);
                C2D_SpriteSetCenter(&sprite_templates[id].child_templates[i], 0.5f, 0.5f);
            }
        } else {
            sprite_templates[id].child_templates = NULL;
        }
    }

#ifdef __PSP__
    // Every object's reach, for the scan of the visible objects: the half
    // diagonal of its widest sprite (with its own offset from the object's
    // point), so a turned one still fits. It was a flat 60 units each way,
    // a window nearly twice the screen: about 40% of the sprites made were
    // off it, to be clipped at the end
    for (int id = 0; id < GAME_OBJECT_COUNT; id++) {
        const GameObject *obj = &game_objects[id];
        SpriteTemplate *t = &sprite_templates[id];
        float r = 0.f;

        if (obj->texture >= 0 && t->parent_template.image.subtex) {
            r = sprite_reach(&t->parent_template, obj->x, obj->y, 1.f, 1.f);
        }
        if (obj->glow_frame >= 0 && t->glow_template.image.subtex) {
            float g = sprite_reach(&t->glow_template, 0.f, 0.f, 1.f, 1.f);
            if (g > r) r = g;
        }
        for (int i = 0; i < obj->child_count; i++) {
            const ChildSprite *c = &obj->children[i];
            if (c->texture < 0 || !t->child_templates || !t->child_templates[i].image.subtex) continue;
            float g = sprite_reach(&t->child_templates[i], c->x, c->y, c->scale_x, c->scale_y);
            if (g > r) r = g;
        }

        object_cull_radius[id] = r;
    }

    /*
    The animated ones change sprite, and their parts' pose, every frame: the
    reach has to cover the widest of all their frames or they pop in late.
    Worked out here they no longer need the flat 60 units each way they were
    given before, which made a window almost twice the screen wide for every
    2.0 object there is (in a heavy part of Deadlocked that is a tenth of the
    sprites made, all of them clipped at the end)
    */
    for (int id = 0; id < GAME_OBJECT_COUNT; id++) {
        const GameObject *obj = &game_objects[id];
        const FrameAnim *fa = frame_anim_of(id);
        const SkelAnim *sa = fa ? NULL : skel_anim_of(id);
        if (!fa && !sa) continue;

        float r = object_cull_radius[id];
        int slots = fa ? fa->slots : sa->slots;

        for (int s = 0; s < slots; s++) {
            // slot 0 is the object's own sprite, the rest its children's
            const ChildSprite *c = NULL;
            if (s > 0) {
                if (s - 1 >= obj->child_count) break;
                c = &obj->children[s - 1];
                if (c->texture < 0) continue; // not drawn
            }
            float ox = c ? c->x : obj->x;
            float oy = c ? c->y : obj->y;
            float bsx = c ? c->scale_x : 1.f;
            float bsy = c ? c->scale_y : 1.f;

            if (fa) {
                float sc = fa->scale[s];
                for (int f = 0; f < fa->frames; f++) {
                    C2D_Sprite spr;
                    if (!anim_tex_sprite(fa->tex[f * fa->slots + s], &spr)) continue;
                    float g = sprite_reach(&spr, ox, oy, bsx * sc, bsy * sc);
                    if (g > r) r = g;
                }
            } else {
                const C2D_Sprite *base;
                if (s == 0) base = &sprite_templates[id].parent_template;
                else if (sprite_templates[id].child_templates) base = &sprite_templates[id].child_templates[s - 1];
                else break;
                if (!base->image.subtex) continue;

                for (int f = 0; f < sa->frames; f++) {
                    const AnimPose *p = &sa->poses[f * sa->parts + sa->part_of[s]];
                    float g = sprite_reach(base, p->x, p->y, bsx * p->sx, bsy * p->sy);
                    if (g > r) r = g;
                }
            }
        }
        object_cull_radius[id] = r;
    }
#endif
}

void free_cached_sprites() {
    for (int i = 0; i < GAME_OBJECT_COUNT; i++) {
        if (sprite_templates[i].child_templates)
            free(sprite_templates[i].child_templates);
        sprite_templates[i].child_templates = NULL;
    }
}

float mirror_angle(float angle, bool hflip, bool vflip) {
    if (hflip && vflip) {
        angle += 180.0f;
    } else if (hflip) {
        angle = 180.0f - angle;
    } else if (vflip) {
        angle = -angle;
    }

    return normalize_angle(angle);
}

// Returns true if the object is a invisible object
bool object_fades(int obj) {
    switch (objects.id[obj]) {
        case 144:
        case 145:
        case 146:
        case 147:
        case 204:
        case 205:
        case 206:
        case 459:
        case 673:
        case 674:
        case 740:
        case 741:
        case 742:
            return true;
    }
    return false;
}

static inline int get_color_channel(int col_type, int obj, const GameObject *game_obj) {
    int obj_id = objects.id[obj];
    int col_channel = game_obj->base_color;
#ifdef __PSP__
    // the monster/only-detail case: the detail color, picked below as DETAIL
    if (col_type == COLOR_TYPE_ONLY_DETAIL) col_type = COLOR_TYPE_DETAIL;
#endif
    if (col_type == COLOR_TYPE_BLACK) col_channel = 0;
    else if (col_type == COLOR_TYPE_WHITE) col_channel = -1;
    else {
        // Check for the presence of 1.9 color channel
        if (objects.v1p9_col_channel[obj]) {
            // If pulserods, use base instead of detail
            if (obj_id >= 15 && obj_id <= 17) {
                if (col_type != COLOR_TYPE_DETAIL) col_channel = objects.v1p9_col_channel[obj];
            } else {
                if (col_type == COLOR_TYPE_DETAIL) col_channel = objects.v1p9_col_channel[obj];
            }
        } else {
            // 2.0 color channels, here for 1.9 levels that got updated in 2.0 (and for making 1.9 levels in 2.2)
            if (objects.col_channel[obj]) {
                if (col_type != COLOR_TYPE_DETAIL) {
                    col_channel = objects.col_channel[obj];
                } else if (!obj_has_main(game_obj)) {
                    col_channel = objects.col_channel[obj];
                }
            }

            if (objects.detail_col_channel[obj]) {
                if (col_type == COLOR_TYPE_DETAIL) {
#ifdef __PSP__
                    // a 2.0 block whose only colored part is its detail one
                    // (block007_color: Geometrical Dominator's blocks that
                    // flash colors at the end) has no main for the check to
                    // find, and the detail channel is exactly what the level
                    // animates. Only the channel the level set counts, not the
                    // default one the loader leaves in.
                    int def = game_obj->detail_color ? game_obj->detail_color : 1;
                    int base_def = game_obj->base_color;
                    if (obj_has_main(game_obj) ||
                        ((!objects.col_channel[obj] || (objects.col_channel[obj] == base_def && obj_id >= 467 && obj_id <= 472)) &&
                         objects.detail_col_channel[obj] != def && objects.detail_col_channel[obj] != base_def))
                        col_channel = objects.detail_col_channel[obj];
#else
                    if (obj_has_main(game_obj)) {
                        col_channel = objects.detail_col_channel[obj];
                    }
#endif
                }
            }
        }
    }
#ifdef __PSP__
    return v2_channel(col_channel);
#else
    return col_channel;
#endif
}

// Baby's first reverse engineered function

const float leftFadeBound = (SCREEN_WIDTH_AREA/2) - 75.f;
const float leftFadeWidth = leftFadeBound - 30;
const float rightFadeBound = leftFadeBound + 110;
const float rightFadeWidth = (SCREEN_WIDTH_AREA) - (leftFadeBound + 190);

float get_fading_obj_fade(int obj, float right_edge, float *glow_out) {
    if (!state.dead) {
        // Offset fade checks slightly so invisible blocks
        // begin fading before reaching the actual boundary
        float objX = objects.x[obj];
        float marginX = objX;
        if (objX <= state.camera_x_middle) {
            marginX += 0;//object->m_fadeMargin;
        } else {
            marginX -= 0;//object->m_fadeMargin;
        }
        objX = marginX;

        float halfCameraWidth = (SCREEN_WIDTH_AREA / 2);
        float camX = state.camera_x;
        
        // Additional screen-edge fade so objects near the
        // far edges of the screen become less visible
        float edgeFactor;
        float distanceFromCenter;
        if (objX <= halfCameraWidth + camX) {
            // Left fade
            edgeFactor = 0.014285714f;
            distanceFromCenter = ((halfCameraWidth + camX) - objX);
        } else {
            // Right fade
            edgeFactor = 0.02f;
            distanceFromCenter = (objX - camX) - halfCameraWidth;
        }
        
        // Convert edge distance into a normalized visibility factor
        float visibilityScale = (halfCameraWidth - distanceFromCenter) * edgeFactor;
        float edgeVisibilityFactor = CLAMP(visibilityScale, 0.0f, 1.0f);

        // Compute fade distance from the invisible region bounds
        float distanceFromFade;
        float fadeWidth;

        if (marginX <= camX + rightFadeBound) {
            // Left fade
            distanceFromFade = (camX + leftFadeBound) - marginX;
            fadeWidth = leftFadeWidth;
        } else {
            // Right fade
            distanceFromFade = (marginX - camX) - rightFadeBound;
            fadeWidth = rightFadeWidth;
        }

        // Set a minimum of 1
        if (fadeWidth <= 1.0f) {
            fadeWidth = 1.0f;
        }
        
        // Minimum opacity is 5%
        float fadeAlpha = CLAMP(distanceFromFade / fadeWidth, 0.0f, 1.0f);
        int objectOpacity = (fadeAlpha * 0.95f + 0.05f) * 255;
        
        int edgeVisibility = edgeVisibilityFactor * 255;
        if (objectOpacity >= edgeVisibility) {
            objectOpacity = edgeVisibility;
        }

        int glowOpacity = (fadeAlpha * 0.85f + 0.15f) * 255;
        if (glowOpacity >= edgeVisibility) {
            glowOpacity = edgeVisibility;
        }

       *glow_out = glowOpacity / 255.f;
        return objectOpacity / 255.f;
    }

    return 1.f;
}

// Get the glow color channel
int get_glow_channel(int obj) {
    if (object_fades(obj)) {
        return CHANNEL_INVISIBLE_GLOW;
    }

    int id = objects.id[obj];
    switch (id) {
        case 143:
        case 177:
        case 178:
        case 179:
        case 183:
        case 184:
        case 185:
        case 186:
        case 187:
        case 188:
            return CHANNEL_LBG_NOLERP;
        case 144:
        case 145:
        case 146:
        case 147:
        case 204:
        case 205:
        case 206:
        case 459:
        case 673:
        case 674:
        case 740:
        case 741:
        case 742:
            return CHANNEL_LBG;
        case 35:
        case 36:
            return CHANNEL_YELLOW_GLOW;
        case 67:
        case 84:
            return CHANNEL_BLUE_GLOW;
        case 140:
        case 141:
            return CHANNEL_PINK_GLOW;
        case 200:
        case 201:
        case 202:
        case 203:
            return CHANNEL_WHITE;
        case 397:
        case 398:
        case 399:
        case 675:
        case 676:
        case 677:
            return CHANNEL_LBG;

    }
    // a colored object's glow takes its own color, as GD tints it: a spike
    // set to color 3 glows color 3, not the white OBJ channel. Uncolored
    // objects keep the OBJ channel (1004), which is that same white
    const GameObject *g = &game_objects[id];
    if (g->color_type == COLOR_TYPE_BASE)
        return get_color_channel(COLOR_TYPE_BASE, obj, g);
    return CHANNEL_OBJ_BLENDING;
}

int get_coin_texture(int tex, int ticks) {
    return tex + ((level_frame / ticks) & 0b11);;
}

// Some objects have a randomized texture at level load, get those
int get_obj_random_layer(int obj, int id) {
    int tex = game_objects[id].texture;
    switch (id) {
        case 9:
            int offset = objects.random[obj] & 0b11;
            if (offset == 3) offset = 0;
            
            if (offset > 0) offset += 3;

            return tex + offset;
        case 135:
            return tex + (objects.random[obj] & 0b11);
        
        case SECRET_COIN:
            // a custom level's coins are user coins: the secretCoin_2 frames,
            // white when the level is rated and orange when it isn't (the tint
            // in draw_objects). The Extras levels are GD's own, so they get
            // the gold secret coin, the same as the main levels'
            return get_coin_texture(tex + ((state.custom_level && !state.extras_level) ? (is_coin_collected(obj) ? 8 : 4) : (is_coin_collected(obj) ? 12 : 0)), 26);
    }
    return -1;
}

// Deco saws rotate slower than normal saws. If not a saw, rotation speed is just 0
float get_rotation_speed(int id) {
#ifdef __PSP__
    // GD 2.0/2.1 (wiidash's speeds): it was a walk of the table for every
    // object on screen, every frame; now one read (0: it doesn't turn)
    {
        static short lut[GAME_OBJECT_COUNT];
        static bool ready;
        if (!ready) {
            ready = true;
            for (size_t i = 0; i < sizeof(v2_spin) / sizeof(v2_spin[0]); i++)
                if (v2_spin[i].id < GAME_OBJECT_COUNT) lut[v2_spin[i].id] = v2_spin[i].speed;
            // GD 2.1's rotating objects (their speed in gd3ds-2.1's
            // getRotationSpeed); 88..742 are the base table's below
            static const struct { short id; short speed; } spin2p1[] = {
                { 1022, 180 }, // green orb
                { 1330, 180 }, // the black orb turns (gd3ds-2.1's getRotationSpeed)
                { 1582, 180 }, // fireball (gd3ds-2.1's getRotationSpeed)
                { 1521, 180 }, { 1525, 180 },
                { 1522, 150 }, { 1526, 150 },
                { 1523, 120 }, { 1527, 120 },
                { 1524, 80 },  { 1528, 80 },
                { 1619, 720 }, { 1620, 720 },
                { 1705, 360 }, { 1706, 360 }, { 1707, 360 }, { 1708, 360 },
                { 1709, 360 }, { 1710, 360 }, { 1734, 360 }, { 1735, 360 },
                { 1736, 360 }, { 1752, 360 },
                { 1831, 300 }, { 1832, 300 }, { 1833, 300 }, { 1834, 300 },
            };
            for (size_t i = 0; i < sizeof(spin2p1) / sizeof(spin2p1[0]); i++)
                if (spin2p1[i].id < GAME_OBJECT_COUNT) lut[spin2p1[i].id] = spin2p1[i].speed;
        }
        if (id >= 746 && id < GAME_OBJECT_COUNT) return lut[id];
        if (id >= GAME_OBJECT_COUNT) return 0.f;
    }
#endif
    switch (id) {
        case 88: 
        case 89:
        case 98:
        case 183:
        case 184:
        case 185:
        case 186:
        case 187:
        case 188:
        case 397:
        case 398:
        case 399:
        case 675:
        case 676:
        case 677:
        case 678:
        case 679:
        case 680:
        case 740:
        case 741:
        case 742:
            return 360.f;
        
        case 85:
        case 86:
        case 87:
        case 97:
        case 137:
        case 138:
        case 139:
        case 154:
        case 155:
        case 156:
        case 180:
        case 181:
        case 182:
        case 222:
        case 223:
        case 224:
        case 375:
        case 376:
        case 377:
        case 378:
        case 394:
        case 395:
        case 396:
            return 180.f;
    }
    return 0.f;
}

// Map amplitude pulsing to ranges
float get_object_pulse(float amplitude, int id, int layer) {
     // No pulse if one of those is 0
    amplitude *= music_volume > 0 && global_volume > 0;
    amplitude = MAX(0.1f, amplitude); // Cap at 0.1
    switch (id) {
        case 36:
        case 84:
        case 141:
        case 1022: // the green (gravity) orb pulses like the others
        case 1330: // the 2.1 orbs: black, red, dash, gravity dash, toggle
        case 1333:
        case 1704:
        case 1751:
        case 1594:
            return map_range(amplitude, 0.f, 1.f, 0.3f, 1.2f);
        case 15:
        case 16:
        case 17:
            if (layer == 2) {    
                return amplitude;
            }
            return 1.0f;
        case 50:
        case 51:
        case 52:
        case 53:
        case 54:
        case 60:
        case 148:
        case 149:
        case 405:
            return amplitude;
        case 132:
        case 133:
        case 136:
        case 150:
        case 236:
        case 460:
        case 494:
        case 495:
        case 496:
        case 497:
            return map_range(amplitude, 0.f, 1.f, 0.6f, 1.2f);
    }
    return 1.0f;
}

int get_obj_opacity(int obj, float x);
#ifdef __PSP__
static u8 chan_blending_lut[COL_CHANNEL_NUM];
static u8 particle_emit_lut[GAME_OBJECT_COUNT];
static bool particle_emit_lut_ready = false;

static void init_particle_emit_lut(void) {
    static const int ids[] = {
        YELLOW_PAD, BLUE_PAD, PINK_PAD, RED_PAD,
        YELLOW_ORB, BLUE_ORB, PINK_ORB, GREEN_ORB,
        RED_ORB, BLACK_ORB, DASH_ORB, GRAVITY_DASH_ORB,
        TOGGLE_ORB, SECRET_COIN,
        CUBE_PORTAL, SHIP_PORTAL, BALL_PORTAL, UFO_PORTAL,
        WAVE_PORTAL, ROBOT_PORTAL,
        BLUE_GRAVITY_PORTAL, YELLOW_GRAVITY_PORTAL,
        ORANGE_MIRROR_PORTAL, BLUE_MIRROR_PORTAL,
        BIG_PORTAL, MINI_PORTAL,
        SLOW_SPEED_PORTAL, NORMAL_SPEED_PORTAL,
        FAST_SPEED_PORTAL, FASTER_SPEED_PORTAL, FASTEST_SPEED_PORTAL,
        DUAL_PORTAL, DIVORCE_PORTAL,
        BLUE_TP_PORTAL, ORANGE_TP_PORTAL
    };
    memset(particle_emit_lut, 0, sizeof(particle_emit_lut));
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        if (ids[i] >= 0 && ids[i] < GAME_OBJECT_COUNT)
            particle_emit_lut[ids[i]] = 1;
    }
    particle_emit_lut_ready = true;
}
#endif

static uint32_t compute_sort_key(SpriteObject *s);

/*
One sprite's tint and draw-order key: its color channel, the 2.0 channels'
own opacity, its groups' alpha and pulses, the fades and the levels' edge.
The tint was a pass of its own over all the sprites after the sort, and the
key was worked out inside the sort: both re-read the object and its
definition there, long after the cache had let them go. Done here, right
where the sprite is made, that data is still in it.
*/
// returns false when the sprite would be fully invisible (skip sort/draw)
// one tint per channel: the channel fetch, HSV, the user coin, the channel's
// alpha and the groups' color and alpha (2.0 triggers) come out the same for
// every sprite of an object (parent, glow, children: 3-4 sprites each), and
// they are what dominates the frame's "make". Only the glow's layer tweaks
// and the fade stay per sprite. Keyed by channel, not by color type: the
// glow's channel can differ from the parent's even for the same type
// (CHANNEL_OBJ_BLENDING vs the object's own). INVISIBLE_GLOW is never
// cached: it reads objects.opacity, which the parent's tint below writes
typedef struct {
    bool used;
    int chan;
    Color color;
    bool blending;
    bool layer1_blend; // the plain-channel branch: the glow's layer sets blending
    float alpha;       // the channel's alpha x the groups' alpha
} ObjTint;

#define OBJ_TINT_SLOTS 4

static bool set_sprite_tint(SpriteObject *vo, float obj_opacity, int base_channel,
                            ObjTint *tints, bool has_fade, float fade_val, float fade_glow) {
    int col_channel = vo->col_channel;
    int game_object = vo->obj;
    float opacity = vo->opacity;

    ColorChannel col;
    bool layer1_blend = false;

    ObjTint *t = NULL;
#ifdef __PSP__
    if (col_channel != CHANNEL_INVISIBLE_GLOW) {
        for (int i = 0; i < OBJ_TINT_SLOTS; i++) {
            if (tints[i].used && tints[i].chan == col_channel) {
                t = &tints[i];
                break;
            }
        }
        if (t) {
            col.color = t->color;
            col.blending = t->blending;
            layer1_blend = t->layer1_blend;
            opacity *= t->alpha;
            goto have_tint;
        }
        for (int i = 0; i < OBJ_TINT_SLOTS; i++) {
            if (!tints[i].used) { t = &tints[i]; break; }
        }
    }
#endif
    if (col_channel < 0) {
        col.color.r = 255;
        col.color.g = 255;
        col.color.b = 255;
        col.blending = false;
    } else if (col_channel == CHANNEL_INVISIBLE_GLOW) { // Handle invisible blocks color lerping
        int chan = get_col_channel_index(CHANNEL_LBG_NOLERP);

        Color lbg = channels[chan].color;
        Color p1 = get_white_if_black(p1_color);
        float op = objects.opacity[vo->obj];

        if (op < 0.8f || state.dead) {
            col = channels[chan];
        } else {
            float blendFactor = 1.9f - 1.5f * op;
            float oneMinusFactor = 1.0f - blendFactor;

            int r = (float)p1.r * oneMinusFactor + (float)lbg.r * blendFactor;
            int g = (float)p1.g * oneMinusFactor + (float)lbg.g * blendFactor;
            int b = (float)p1.b * oneMinusFactor + (float)lbg.b * blendFactor;

            col.color.r = CLAMP(r, 0, 255);
            col.color.g = CLAMP(g, 0, 255);
            col.color.b = CLAMP(b, 0, 255);
            col.blending = true;
        }
#ifdef __PSP__
    } else if (col_channel == CHANNEL_V2_LIGHTER) {
        // 2.0's "lighter": the object's main color, halfway to white
        int base = base_channel;
        Color c = { 255, 255, 255 };
        if (base == 0) c = (Color){ 0, 0, 0 };
        else if (base > 0 && base != CHANNEL_V2_LIGHTER) c = channels[get_col_channel_index(base)].color;
        if (objects.main_col_HSV_enabled && objects.main_col_HSV_enabled[vo->obj] &&
            objects.main_col_HSV_idx && objects.main_col_HSV_idx[vo->obj] && objects.hsv_pool) {
            HSV hsv = hsv_unpack(objects.hsv_pool[objects.main_col_HSV_idx[vo->obj] - 1]);
            c = col_apply_hsv(c, hsv.h, hsv.s, hsv.v, hsv.sChecked, hsv.vChecked);
        }
        col.color.r = (c.r + 255) / 2;
        col.color.g = (c.g + 255) / 2;
        col.color.b = (c.b + 255) / 2;
        col.blending = false;
#endif
    } else {
        col = channels[get_col_channel_index(col_channel)];
        layer1_blend = true;
    }

#ifdef __PSP__
    if (t) {
        // fill the slot: the parent computes it, the glow and the children
        // (and any other sprite on the same channel) reuse it
        bool is_detail = (vo->col_type == COLOR_TYPE_DETAIL || vo->col_type == COLOR_TYPE_ONLY_DETAIL);
        if (objects.main_col_HSV_enabled && objects.detail_col_HSV_enabled && objects.hsv_pool) {
            u16 hidx = 0;
            if (!is_detail && objects.main_col_HSV_enabled[game_object]) {
                hidx = objects.main_col_HSV_idx[game_object];
            } else if (is_detail && objects.detail_col_HSV_enabled[game_object]) {
                hidx = objects.detail_col_HSV_idx[game_object];
            } else if (is_detail && objects.main_col_HSV_enabled[game_object] &&
                       !obj_has_main(&game_objects[objects.id[game_object]])) {
                // detail-only objects (e.g. 2.1 gradients 1888) store their HSV in main_col_HSV (keys 41/43)
                hidx = objects.main_col_HSV_idx[game_object];
            } else if (!is_detail && objects.detail_col_HSV_enabled[game_object]) {
                // stars and similar base objects whose level data set the detail HSV
                hidx = objects.detail_col_HSV_idx[game_object];
            }
            if (hidx) {
                HSV hsv = hsv_unpack(objects.hsv_pool[hidx - 1]);
                col.color = col_apply_hsv(col.color, hsv.h, hsv.s, hsv.v, hsv.sChecked, hsv.vChecked);
            }
        }

        // a user coin whose level isn't rated (or whose coins aren't
        // verified) is drawn orange, not white
        if (objects.id[game_object] == SECRET_COIN && level_has_unverified_coins()) {
            col.color.r = USER_COIN_UNRATED_R;
            col.color.g = USER_COIN_UNRATED_G;
            col.color.b = USER_COIN_UNRATED_B;
        }

        float a = 1.f;
        if (col_channel > 0 && col_channel != CHANNEL_INVISIBLE_GLOW && col_channel != CHANNEL_V2_LIGHTER)
            a = channels[get_col_channel_index(col_channel)].alpha * (1.f / 255.f);
        float trig_alpha = 1.f;
        trig2_object_color(game_object, vo->col_type, &col.color, &trig_alpha);

        t->used = true;
        t->chan = col_channel;
        t->color = col.color;
        t->blending = col.blending;
        t->layer1_blend = layer1_blend;
        t->alpha = a * trig_alpha;
        opacity *= t->alpha;
    } else
#endif
    {
        // the uncached path (INVISIBLE_GLOW, or no free slot): as before
#ifdef __PSP__
        if (objects.main_col_HSV_enabled && objects.detail_col_HSV_enabled && objects.hsv_pool) {
            bool is_detail = (vo->col_type == COLOR_TYPE_DETAIL || vo->col_type == COLOR_TYPE_ONLY_DETAIL);
            u16 hidx = 0;
            if (!is_detail && objects.main_col_HSV_enabled[game_object]) {
                hidx = objects.main_col_HSV_idx[game_object];
            } else if (is_detail && objects.detail_col_HSV_enabled[game_object]) {
                hidx = objects.detail_col_HSV_idx[game_object];
            } else if (is_detail && objects.main_col_HSV_enabled[game_object] &&
                       !obj_has_main(&game_objects[objects.id[game_object]])) {
                // detail-only objects (e.g. 2.1 gradients 1888) store their HSV in main_col_HSV (keys 41/43)
                hidx = objects.main_col_HSV_idx[game_object];
            } else if (!is_detail && objects.detail_col_HSV_enabled[game_object]) {
                hidx = objects.detail_col_HSV_idx[game_object];
            }
            if (hidx) {
                HSV hsv = hsv_unpack(objects.hsv_pool[hidx - 1]);
                col.color = col_apply_hsv(col.color, hsv.h, hsv.s, hsv.v, hsv.sChecked, hsv.vChecked);
            }
        }
        if (objects.id[game_object] == SECRET_COIN && level_has_unverified_coins()) {
            col.color.r = USER_COIN_UNRATED_R;
            col.color.g = USER_COIN_UNRATED_G;
            col.color.b = USER_COIN_UNRATED_B;
        }
        if (col_channel > 0 && col_channel != CHANNEL_INVISIBLE_GLOW && col_channel != CHANNEL_V2_LIGHTER)
            opacity *= channels[get_col_channel_index(col_channel)].alpha * (1.f / 255.f);
        trig2_object_color(game_object, vo->col_type, &col.color, &opacity);
    }
#else
    (void)tints;
    }
#endif

have_tint: ;
    // a collected key stays a solid color (no fade / no group alpha)
    if (objects.id[game_object] == KEY_OBJ && GET_ACTIVATED(game_object)) {
        opacity = 1.0f;
    }

    // Handle invisible object opacity
    if (has_fade) {
        if (vo->layer == 1) opacity *= fade_glow;
        else opacity *= fade_val;
    }

    int real_opacity = obj_opacity * opacity;
#ifdef __PSP__
    if (vo->layer == 1 && layer1_blend) col.blending = true;
    // Match 3DS/Wii U TEV (alpha = alpha * alpha) on additive sprites:
    // T8 textures square texA via clut_add, and we square vertA here.
    if (col.blending) real_opacity = (real_opacity * real_opacity + 127) / 255;
#endif

    // Set opacity here
    if (vo->layer == 0) objects.opacity[game_object] = real_opacity / 255.f;

#ifdef __PSP__
    if (real_opacity <= 0) return false;
    if ((col.color.r | col.color.g | col.color.b) == 0 && col.blending) return false;
    vo->color = C2D_Color32(col.color.r, col.color.g, col.color.b, real_opacity);
    vo->skey = compute_sort_key(vo);
    vo->blend = col.blending;
#else
    C2D_PlainImageTint(&vo->tint, C2D_Color32(col.color.r, col.color.g, col.color.b, real_opacity), 1.f);
    (void)base_channel;
#endif
    return true;
}

// the color channel of one object, looked for once per color type (the
// parent and every child asked for the same one again)
static int chan_of_cached(int *cache, int col_type, int obj_game, const GameObject *obj) {
    if (col_type < 0 || col_type > COLOR_TYPE_ONLY_DETAIL)
        return get_color_channel(col_type, obj_game, obj);
    if (cache[col_type] == -2) cache[col_type] = get_color_channel(col_type, obj_game, obj);
    return cache[col_type];
}

static int get_obj_opacity_from_fade(int obj, int opacity);

static void spawn_object_at_fade(
    int obj_game,
    int id,
    float x,
    float y,
    float deg,
    unsigned char flip_x,
    unsigned char flip_y,
    float scale,
    int pre_fade_val
) {
    const GameObject* obj = &game_objects[id];

    // one look per object, not one per sprite: same opacity for the parent,
    // its glow and its children, and the channels by type
    float obj_opacity;
    if (pre_fade_val == 255) {
        obj_opacity = 255.f;
    } else if (pre_fade_val >= 0) {
#ifdef __PSP__
        if (objects.obj_flags && (objects.obj_flags[obj_game] & OBJ_FLAG_DONT_FADE))
            obj_opacity = 255.f;
        else
#endif
            obj_opacity = (float)get_obj_opacity_from_fade(obj_game, pre_fade_val);
    } else {
        obj_opacity = (float)get_obj_opacity(obj_game, objects.x[obj_game] - state.camera_x);
    }
    if (obj_opacity <= 0.f) {
        objects.opacity[obj_game] = 0.f;
        return;
    }
    int base_channel = get_color_channel(COLOR_TYPE_BASE, obj_game, obj);
    int chan_of[COLOR_TYPE_ONLY_DETAIL + 1];
    for (int i = 0; i <= COLOR_TYPE_ONLY_DETAIL; i++) chan_of[i] = -2;

    // one fade for the whole object (same args for every sprite of it), and
    // the tint cache the sprites of the object share
    bool has_fade = object_fades(obj_game);
    float fade_val = 0.f, fade_glow = 0.f;
    if (has_fade) fade_val = get_fading_obj_fade(obj_game, SCREEN_WIDTH / SCALE, &fade_glow);
    ObjTint tints[OBJ_TINT_SLOTS];
    for (int i = 0; i < OBJ_TINT_SLOTS; i++) tints[i].used = false;

    float rad = C3D_AngleFromDegrees(adjust_angle(deg, 0, state.mirror_mult < 0));
#ifdef __PSP__
    // every object on screen, every frame: one VFPU instruction, and most
    // blocks are not turned at all
    float cos_r, sin_r;
    if (rad == 0.f) {
        cos_r = 1.f;
        sin_r = 0.f;
    } else {
        psp_sincosf(rad, &sin_r, &cos_r);
    }
#else
    float cos_r = cosf(rad);
    float sin_r = sinf(rad);
#endif

    int flip_x_mult = (flip_x ? -1 : 1);
    int flip_y_mult = (flip_y ? -1 : 1);

    float m00 = cos_r;
    float m01 = sin_r;
    float m10 = sin_r;
    float m11 = -cos_r;

    float sx = scale * flip_x_mult;
    float sy = scale * flip_y_mult;

    if (sprite_count >= MAX_SPRITES - 1) return;

#ifdef __PSP__
    // an animated 2.0 object: its sprites this frame / its parts' poses
    const FrameAnim *fa = NULL;
    const SkelAnim *sa = NULL;
    float at = 0;
    if (id >= 918 && obj_game >= 0) {
        // an animate trigger's animation (2.1: the group's monsters) wins
        // over the object's default loop
        float since = 0;
        int tr_anim = trig2_object_anim(obj_game, &since);
        if (tr_anim >= 0) {
            sa = skel_anim_for(id, tr_anim);
            if (sa) at = since;
        }
        if (!sa) {
            fa = frame_anim_of(id);
            if (!fa) sa = skel_anim_of(id);
            if (fa) at = anim_time(obj_game, fa->own_clock);
            else if (sa) at = anim_time(obj_game, true);
        }
    }
    bool turned = (flip_x != 0) ^ (flip_y != 0);
#endif

    // Spawn parent, skip if no texture
    if (obj->texture >= 0) {
        SpriteObject *vo = &viewable_objects[sprite_count];

        float local_x = obj->x * flip_x_mult;
        float local_y = obj->y * flip_y_mult;
#ifdef __PSP__
        float ex = 1.f, ey = 1.f, erot = 0.f;
        if (sa) {
            AnimPose p;
            skel_pose(sa, 0, at, &p);
            local_x = p.x * flip_x_mult;
            local_y = p.y * flip_y_mult;
            ex = p.sx;
            ey = p.sy;
            erot = C3D_AngleFromDegrees(turned ? -p.rot : p.rot);
        }
#endif

        float rot_x = local_x * m00 + local_y * m01;
        float rot_y = local_x * m10 + local_y * m11;

        float p_x = x + rot_x * scale;
        float p_y = y + rot_y * scale;

        int random_layer = get_obj_random_layer(obj_game, id);
        if (random_layer < 0) {
            vo->spr = sprite_templates[id].parent_template;
        } else {
            int rel_index;
            C2D_SpriteSheet *sheet = get_sprite_sheet(random_layer, &rel_index);
            C2D_Sprite rnd = { 0 };
            vo->spr = rnd;
            C2D_SpriteFromSheet(&vo->spr, *sheet, rel_index);
            C2D_SpriteSetCenter(&vo->spr, 0.5f, 0.5f);
        }

        float pulse_scale = get_object_pulse(amplitude, id, 0);

        C2D_SpriteSetPos(&vo->spr, p_x, p_y);
#ifdef __PSP__
        if (fa) {
            float fs;
            bool ff;
            if (frame_sprite(fa, 0, at, &vo->spr, &fs, &ff)) {
                ex = ff ? -fs : fs;
                ey = fs;
            }
            C2D_SpriteSetPos(&vo->spr, p_x, p_y);
        }
        float psx = sx * pulse_scale * ex;
        float psy = sy * pulse_scale * ey;
        if (psx != 1.f || psy != 1.f)
            C2D_SpriteSetScale(&vo->spr, psx, psy);
        float prot = rad + erot;
        if (prot != 0.f)
            C2D_SpriteSetRotation(&vo->spr, prot);
#else
        C2D_SpriteSetScale(&vo->spr, sx * pulse_scale, sy * pulse_scale);
        C2D_SpriteSetRotation(&vo->spr, rad);
#endif

        vo->obj = obj_game;
        vo->layer = 0;
        vo->col_type = get_color_type(obj, obj->color_type);
        vo->opacity = obj->opacity;
        vo->col_channel = chan_of_cached(chan_of, obj->color_type, obj_game, obj);
        if (set_sprite_tint(vo, obj_opacity, base_channel, tints, has_fade, fade_val, fade_glow)) {
            viewable_objects_ptr[sprite_count] = vo;
            sprite_count++;
        }

    }

    // Skip if no glow frame
    if (settingsState.glowEnabled && !settingsState.lowDetailMode && obj->glow_frame >= 0) {
        if (sprite_count >= MAX_SPRITES - 1) return;

        SpriteObject *vo = &viewable_objects[sprite_count];

        vo->spr = sprite_templates[id].glow_template;

        float pulse_scale = get_object_pulse(amplitude, id, 1);

        C2D_SpriteSetPos(&vo->spr, x, y);
        C2D_SpriteSetScale(&vo->spr, sx * pulse_scale, sy * pulse_scale);
        C2D_SpriteSetRotation(&vo->spr, rad);

        vo->obj = obj_game;
        vo->layer = 1;
        vo->col_type = COLOR_TYPE_BASE;
        vo->opacity = obj->opacity;
        vo->col_channel = get_glow_channel(obj_game);
        if (set_sprite_tint(vo, obj_opacity, base_channel, tints, has_fade, fade_val, fade_glow)) {
            viewable_objects_ptr[sprite_count] = vo;
            sprite_count++;
        }

    }

    // Spawn children
    for (int i = 0; i < obj->child_count; i++) {
        const ChildSprite* c = &obj->children[i];
        
        if (sprite_count >= MAX_SPRITES - 1) return;
        
        // Skip if no texture
        if (c->texture >= 0) {    
            SpriteObject *vo = &viewable_objects[sprite_count];

            float c_local_x = c->x * flip_x_mult;
            float c_local_y = c->y * flip_y_mult;
#ifdef __PSP__
            float cex = 1.f, cey = 1.f, crot = c->rot;
            if (c->color_type == COLOR_TYPE_GLOW && (!settingsState.glowEnabled || settingsState.lowDetailMode)) continue;
            if (sa) {
                AnimPose p;
                skel_pose(sa, i + 1, at, &p);
                c_local_x = p.x * flip_x_mult;
                c_local_y = p.y * flip_y_mult;
                cex = p.sx;
                cey = p.sy;
                crot = turned ? -p.rot : p.rot;
            }
#endif

            float c_rot_x = c_local_x * m00 + c_local_y * m01;
            float c_rot_y = c_local_x * m10 + c_local_y * m11;

            float c_x = x + c_rot_x * scale;
            float c_y = y + c_rot_y * scale;

            int c_flip_x_mult = (c->flip_x ? -1 : 1);
            int c_flip_y_mult = (c->flip_y ? -1 : 1);

            if (sprite_templates[id].child_templates)
                vo->spr = sprite_templates[id].child_templates[i];
            else {
                C2D_Sprite none = { 0 };
                vo->spr = none;
            }

            float pulse_scale = get_object_pulse(amplitude, id, i + 2);

            C2D_SpriteSetPos(&vo->spr, c_x, c_y);
#ifdef __PSP__
            if (fa) {
                float fs;
                bool ff;
                if (frame_sprite(fa, i + 1, at, &vo->spr, &fs, &ff)) {
                    cex = ff ? -fs : fs;
                    cey = fs;
                }
                C2D_SpriteSetPos(&vo->spr, c_x, c_y);
            }
            if (fa || sa) {
                C2D_SpriteSetScale(&vo->spr, c->scale_x * c_flip_x_mult * sx * pulse_scale * cex,
                                          c->scale_y * c_flip_y_mult * sy * pulse_scale * cey);
                C2D_SpriteSetRotation(&vo->spr, C3D_AngleFromDegrees(crot) + rad);
            } else
#endif
            if (id < 15 || id > 17) {
                C2D_SpriteSetScale(&vo->spr, c->scale_x * c_flip_x_mult * sx * pulse_scale,
                                          c->scale_y * c_flip_y_mult * sy * pulse_scale);
                C2D_SpriteSetRotation(&vo->spr, C3D_AngleFromDegrees(c->rot) + rad);
            } else {
                C2D_SpriteSetScale(&vo->spr, fabsf(c->scale_x * c_flip_x_mult * sx * pulse_scale),
                                          fabsf(c->scale_y * c_flip_y_mult * sy * pulse_scale));
            }

            vo->obj = obj_game;
            vo->layer = i + 2;
            vo->col_type = get_color_type(obj, c->color_type);
            vo->opacity = c->opacity;
            vo->col_channel = chan_of_cached(chan_of, c->color_type, obj_game, obj);
#ifdef __PSP__
            // a glow detail: gd3ds-2.1's getGlowChannel (the object's own color,
            // or the background light for the few ids that use it), not a flat
            // background-light for every monster glow
            if (c->color_type == COLOR_TYPE_GLOW) vo->col_channel = get_glow_channel(obj_game);
#endif
            if (set_sprite_tint(vo, obj_opacity, base_channel, tints, has_fade, fade_val, fade_glow)) {
                viewable_objects_ptr[sprite_count] = vo;
                sprite_count++;
            }
        }
    }
}

void spawn_object_at(
    int obj_game,
    int id,
    float x,
    float y,
    float deg,
    unsigned char flip_x,
    unsigned char flip_y,
    float scale
) {
    spawn_object_at_fade(obj_game, id, x, y, deg, flip_x, flip_y, scale, -1);
}

// the slot the player's marker takes in the draw order (compute_sort_key)
#define PLAYER_Z_LAYER 4

static uint32_t compute_sort_key(SpriteObject *s)
{
    const int obj = s->obj;

    // Player sprite is -1: GD draws it between z 3 and 5 layers.
    if (obj == -1) {
        return ((PLAYER_Z_LAYER + 8) << 18) | (2 << 16) | (255 << 8) | 128;
    }

    const int id = objects.id[obj];
    const GameObject *game_obj = &game_objects[id];

    // use the level's z layer/order; fall back to the object's defaults if unset
    int zlayer = objects.zlayer[obj] ? objects.zlayer[obj] : game_obj->z_layer;
    int zorder = objects.zorder[obj] ? objects.zorder[obj] : game_obj->z_order;

    // Blending makes zlayer one lower (matches gd3ds-2.1 / GD behavior)
    bool blending;
    const bool z_even = ((zlayer & 1) == 0);
#ifdef __PSP__
    if (OBJ_HAS_MAIN(id) && OBJ_HAS_DETAIL(id)) {
        int ch_m = objects.col_channel[obj];
        int ch_d = objects.detail_col_channel[obj];
        bool blending_main = (ch_m > 0 && ((chan_blending_lut[get_col_channel_index(ch_m)] != 0) ^ z_even));
        bool blending_detail = (ch_d > 0 && ((chan_blending_lut[get_col_channel_index(ch_d)] != 0) ^ z_even));
        blending = blending_main && blending_detail;
    } else {
        int col_channel = s->col_channel;
        blending = col_channel > 0 && ((chan_blending_lut[get_col_channel_index(col_channel)] != 0) ^ z_even);
    }
#else
    if (obj_has_main(game_obj) && obj_has_detail(game_obj)) {
        bool blending_main = (objects.col_channel[obj] > 0 &&
            (channels[get_col_channel_index(objects.col_channel[obj])].blending ^ z_even));
        bool blending_detail = (objects.detail_col_channel[obj] > 0 &&
            (channels[get_col_channel_index(objects.detail_col_channel[obj])].blending ^ z_even));
        blending = blending_main && blending_detail;
    } else {
        int col_channel = s->col_channel;
        blending = col_channel > 0 &&
            (channels[get_col_channel_index(col_channel)].blending ^ z_even);
    }
#endif

    // If layer is a glow layer or it has blending, decrement it
    if (s->layer == 1 || blending) {
        zlayer--;
    }

    int child_z = 0;
    int tex = game_obj->texture;

    // If layer is a child/glow-derived layer
    if (s->layer > 1) {
        const ChildSprite *child = &game_obj->children[s->layer - 2];
        child_z = child->z - 1;
        tex = child->texture;
        zlayer += child->z_layer_offset;
    }

    // Order among sprites at the same z (gd3ds-2.1's sheet buckets, mapped to
    // the port's texture ranges): ports draws glow layers last (0), the
    // portals sheet behind them (2), everything else normal (1), and the few
    // animated swap-sheet ids first of all (3)
    int sheet;
    if (s->layer == 1) {
        sheet = 0;
    } else {
        sheet = (tex >= SPRITESHEET2_START && tex < V2_TEXTURE_START) ? 2 : 1;
        switch (id) {
            case 918: case 1327: case 1328: case 920: case 921: case 923: case 924:
                sheet = 3;
                break;
        }
    }

    // Move the pulserod ball
    if (id >= 15 && id <= 17 && s->layer == 2) {
        zlayer += 2;
    }

    s->zlayer = zlayer;

    // Pack into 24 bits (3-pass radix sort).
    // On PSP, pack child_z into 5 bits (-16..15) and use the lowest 3 bits
    // for the texture pointer hash so sprites at the exact same
    // (zlayer, sheet, zorder, child_z) batch by texture without changing draw order.
#ifdef __PSP__
    uint32_t zl = (uint32_t)(zlayer + 8) & 0x3Fu;               // 6 bits (18..23)
    uint32_t zs = (uint32_t)(3 - sheet) & 0x3u;                 // 2 bits (16..17)
    uint32_t zo = (uint32_t)(zorder + 128) & 0xFFu;             // 8 bits (8..15)
    int cz_s = child_z + 16;
    if (cz_s < 0) cz_s = 0; else if (cz_s > 31) cz_s = 31;
    uint32_t cz = (uint32_t)cz_s;                               // 5 bits (3..7)
    uint32_t tx = (uint32_t)((((uintptr_t)s->spr.image.tex * 2654435761u) >> 29) & 0x7u); // 3 bits (0..2)

    return (zl << 18) | (zs << 16) | (zo << 8) | (cz << 3) | tx;
#else
    uint32_t zl = (uint32_t)(zlayer + 8);     // fits in 6 bits
    uint32_t zs = (uint32_t)(3 - sheet);      // fits in 2 bits
    uint32_t zo = (uint32_t)(zorder + 128);   // fits in 8 bits
    uint32_t cz = (uint32_t)(child_z + 128);  // fits in 8 bits

    return (zl << 18) | (zs << 16) | (zo << 8) | cz;
#endif
}

// the key the sprite got when it was made (set_sprite_tint: the object's
// definition is in the cache there, it is not by the time the sort runs)
static inline uint32_t make_sort_key(SpriteObject *s)
{
#ifndef __PSP__
    return compute_sort_key(s);
#else
    if (s->obj == -1) return (PLAYER_Z_LAYER + 8) << 18;
    return s->skey;
#endif
}

#define VIEW_OBJECTS (12 * 6)
#define INSERTION_SORT_THRESHOLD 16

// Insertion sort moment
void sort_viewable_objects(SpriteObject **objects, int count) {
    if (count <= 1) return;

    // a handful of sprites (the menus, a level's start): the buckets' 768
    // counters cost more than the compares
    if (count <= INSERTION_SORT_THRESHOLD) {
        for (int i = 1; i < count; i++) {
            SpriteObject *cur = objects[i];
            uint32_t key = make_sort_key(cur);
            int j = i - 1;
            while (j >= 0) {
                uint32_t kj = make_sort_key(objects[j]);
                if (kj <= key) break;
                objects[j + 1] = objects[j];
                j--;
            }
            objects[j + 1] = cur;
        }
        return;
    }

    for (int i = 0; i < count; i++) {
        buf_a[i].obj = objects[i];
        buf_a[i].key = make_sort_key(objects[i]);
    }

    SortItem *src = buf_a;
    SortItem *dst = buf_b;

    for (int pass = 0; pass < 3; pass++) {
        uint16_t buckets[256] = {0}; // Crum buckets, speak to da weeb, began duh uh oh oh, oh, oh oh oh oh wiguwiguwi
        int shift = pass * 8;

        for (int i = 0; i < count; i++) {
            buckets[(src[i].key >> shift) & 0xFF]++;
        }

        // Skip pass if every sprite shares the same byte at this shift
        uint8_t first_b = (src[0].key >> shift) & 0xFF;
        if (buckets[first_b] == (uint16_t)count) continue;

        uint16_t sum = 0;
        for (int i = 0; i < 256; i++) {
            uint16_t t = buckets[i];
            buckets[i] = sum;
            sum += t;
        }

        for (int i = 0; i < count; i++) {
            uint8_t b = (src[i].key >> shift) & 0xFF;
            dst[buckets[b]++] = src[i];
        }

        SortItem *tmp = src;
        src = dst;
        dst = tmp;
    }

    for (int i = 0; i < count; i++) {
        objects[i] = src[i].obj;
    }
}

int get_object_layers(int id) {
    int count = 0;
    if (id < 0 || id >= GAME_OBJECT_COUNT) return 0;

    const GameObject *obj = &game_objects[id];
    if (obj->texture >= 0) count++;
    
    for (size_t c = 0; c < obj->child_count; c++) {
        if (obj->children[c].texture >= 0) count++;
    }
    return count;
}

int obj_edge_fade(float x, int right_edge) {
    if (x < 0 || x > right_edge)
        return 0;
    else if (x < FADE_WIDTH_LEFT)
        return (int)(255.0f * (x / FADE_WIDTH_LEFT));
    else if (x > right_edge - FADE_WIDTH_RIGHT)
        return (int)(255.0f * ((right_edge - x) / FADE_WIDTH_RIGHT));
    else
        return 255;
}

int get_xy_fade_offset(float x, int right_edge) {
    int fade = obj_edge_fade(x, right_edge);
    return (255 - fade) / 2;
}

float get_in_scale_fade(float x, int right_edge) {
    int fade = obj_edge_fade(x, right_edge);
    return (fade / 255.f);
}

float get_out_scale_fade(float x, int right_edge) {
    int fade = 255 - obj_edge_fade(x, right_edge);
    return 1 + ((fade / 255.f) / 2);
}

// Some objects dont change opacity on fade transitions
static int get_obj_opacity_from_fade(int obj, int opacity) {
#ifdef __PSP__
    if (objects.obj_flags && (objects.obj_flags[obj] & OBJ_FLAG_DONT_FADE)) return 255;
#endif
    bool blending;

    switch (objects.id[obj]) {
        case 90:
        case 91:
        case 92:
        case 93:
        case 94:
        case 95:
        case 96:
        case 309:
        case 311:
        case 687:
        case 688:
            if (objects.transition_applied[obj] == FADE_NONE) opacity = 255;
            break;
        case KEY_OBJ:
            if (GET_ACTIVATED(obj)) opacity = 255;
            break;
            
        case 211:
            blending = channels[get_col_channel_index(objects.col_channel[obj])].blending;
            if (!blending && objects.transition_applied[obj] == FADE_NONE) opacity = 255;
            break;
        case 207:
        case 208:
        case 209:
        case 210:
        case 212:
        case 213:
        case 693:
        case 694:
        case 331:
        case 333:
            blending = channels[get_col_channel_index(objects.detail_col_channel[obj])].blending;
            if (!blending && objects.transition_applied[obj] == FADE_NONE) opacity = 255;
            break;
    }

    return opacity;
}

int get_obj_opacity(int obj, float x) {
#ifdef __PSP__
    if (objects.obj_flags && (objects.obj_flags[obj] & OBJ_FLAG_DONT_FADE)) return 255;
#endif
    return get_obj_opacity_from_fade(obj, obj_edge_fade(x, SCREEN_WIDTH / SCALE));
}

// Handle complex fading transitions
void handle_special_fading(int obj, float calc_x, float calc_y) {
    switch (current_fading_effect) {
        case FADE_INWARDS:
            if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                objects.transition_applied[obj] = FADE_UP;
            } else {
                objects.transition_applied[obj] = FADE_DOWN;
            }
            break;
        case FADE_OUTWARDS:
            if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                objects.transition_applied[obj] = FADE_DOWN;
            } else {
                objects.transition_applied[obj] = FADE_UP;
            }
            break;
        case FADE_CIRCLE_LEFT:
            if (calc_x > (SCREEN_WIDTH / SCALE / 2)) {
                if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                    objects.transition_applied[obj] = FADE_UP_STATIONARY;
                } else {
                    objects.transition_applied[obj] = FADE_DOWN_STATIONARY;
                }
            } else {
                if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                    objects.transition_applied[obj] = FADE_UP_SLOW_LEFT;
                } else {
                    objects.transition_applied[obj] = FADE_DOWN_SLOW_LEFT;
                }
            }
            break;
        case FADE_CIRCLE_RIGHT:
            if (calc_x > (SCREEN_WIDTH / SCALE / 2)) {
                if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                    objects.transition_applied[obj] = FADE_UP_SLOW_RIGHT;
                } else {
                    objects.transition_applied[obj] = FADE_DOWN_SLOW_RIGHT;
                }
            } else {
                if (calc_y > (SCREEN_HEIGHT / SCALE / 2)) {
                    objects.transition_applied[obj] = FADE_UP_STATIONARY;
                } else {
                    objects.transition_applied[obj] = FADE_DOWN_STATIONARY;
                }
            }
            break;
        default:
            objects.transition_applied[obj] = current_fading_effect;  
    }   
}

void get_fade_vars(int obj, float x, int *fade_x, int *fade_y, float *fade_scale) {
#ifdef __PSP__
    if (objects.obj_flags && (objects.obj_flags[obj] & OBJ_FLAG_DONT_ENTER)) return;
#endif
    switch (objects.transition_applied[obj]) {
        case FADE_NONE:
            break;
        case FADE_UP:
            *fade_y = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_DOWN:
            *fade_y = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_RIGHT:
            *fade_x = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_LEFT:
            *fade_x = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_SCALE_IN:
            *fade_scale = get_in_scale_fade(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_SCALE_OUT:
            *fade_scale = get_out_scale_fade(x, SCREEN_WIDTH / SCALE);
            break;
        case FADE_UP_SLOW_LEFT:
            *fade_x = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            *fade_y = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
        case FADE_UP_SLOW_RIGHT:
            *fade_x = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            *fade_y = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
        case FADE_UP_STATIONARY:
            *fade_y = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
        case FADE_DOWN_SLOW_LEFT:
            *fade_x = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            *fade_y = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
        case FADE_DOWN_SLOW_RIGHT:
            *fade_x = get_xy_fade_offset(x, SCREEN_WIDTH / SCALE);
            *fade_y = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
        case FADE_DOWN_STATIONARY:
            *fade_y = -get_xy_fade_offset(x, SCREEN_WIDTH / SCALE) / 3;
            break;
    }
}

void get_special_fading_vars(int obj, float fade_val, float *calc_x) {
#ifdef __PSP__
    if (objects.obj_flags && (objects.obj_flags[obj] & OBJ_FLAG_DONT_ENTER)) return;
#endif
    if (objects.transition_applied[obj] == FADE_DOWN_STATIONARY || objects.transition_applied[obj] == FADE_UP_STATIONARY) {
        if (fade_val < 255) {
            if (*calc_x > (SCREEN_WIDTH / SCALE) / 2) {
                *calc_x = SCREEN_WIDTH / SCALE - FADE_WIDTH_RIGHT;
            } else {
                *calc_x = FADE_WIDTH_LEFT;
            }
        }
    }
}

void change_blending(bool blending) {
    // If changing blending to the same state, do nothing a state change its not worth it
    if (blending == blending_state) return;

    if (blending) {
        C2D_Flush();
        C3D_AlphaBlend(
            GPU_BLEND_ADD, GPU_BLEND_ADD,
            GPU_SRC_ALPHA, GPU_ONE,
            GPU_ONE, GPU_ZERO
        );

        C2D_Prepare();
        C3D_TexEnv *env = C3D_GetTexEnv(4);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, 0);
        C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
    } else {
        C2D_Flush();
        C3D_AlphaBlend(
            GPU_BLEND_ADD, GPU_BLEND_ADD, 
            GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, 
            GPU_ONE, GPU_ZERO);
        
        C2D_Prepare();
        C3D_TexEnv *env = C3D_GetTexEnv(4);
        C3D_TexEnvInit(env);
    }

    blending_state = blending;
}

#ifdef __PSP__
// Only the background on screen is in memory (256 KB; all seven were 1.75 MB
// of a PSP-1000's RAM): each is its own sheet, bg_one_NN, loaded when the
// background changes. The previous one goes (the free waits for the GE)
static C2D_SpriteSheet bg_one;
static int bg_one_id = -1;

static C2D_SpriteSheet background_sheet(int id) {
    if (id != bg_one_id) {
        char path[48];
        C2D_SpriteSheetFree(bg_one);
        snprintf(path, sizeof(path), "romfs:/gfx/bg_one_%02d.t3x", id + 1);
        bg_one = C2D_SpriteSheetLoad(path);
        bg_one_id = id;
    }
    return bg_one;
}

void background_sheet_free(void) {
    if (bg_one) {
        C2D_SpriteSheetFree(bg_one);
        bg_one = NULL;
    }
    bg_one_id = -1;
}
#endif

void draw_background(float x, float y) {
#ifdef __PSP__
    // one merged screen: the top screen's background is the only one
    if (psp_merged_bottom_now()) return;
#endif
    C2D_ImageTint tint = { 0 };

    Color col = channels[get_col_channel_index(CHANNEL_BG)].color;

    // If flash is happening, use lbg
    if (state.flash_data.use_lbg) col = channels[get_col_channel_index(CHANNEL_LBG_NOLERP)].color;

    C2D_PlainImageTint(&tint, C2D_Color32(col.r, col.g, col.b, 255), 1.f);

    float offset = 512 * BACKGROUND_SCALE;

    float calc_x = positive_fmodf(x, offset);
    float draw_y = -y;

    int bg_id = level_info.background_id;

    for (int i = 0; i < 2; i++) {
        C2D_Sprite bg = { 0 };
        // Calculate position for each tile
        float draw_x = -calc_x + i * offset;

        
#ifdef __PSP__
        C2D_SpriteSheet sheet = background_sheet(bg_id);
        if (!sheet) return;
        C2D_SpriteFromSheet(&bg, sheet, 0);
#else
        C2D_SpriteFromSheet(&bg, bg_id < 4 ? bgSheet : bg2Sheet, bg_id & 0b11);
#endif
        C3D_TexSetFilter(bg.image.tex, GPU_LINEAR, GPU_LINEAR);
        C2D_SpriteSetPos(&bg, (int)draw_x, (int)draw_y);
        C2D_SpriteSetScale(&bg, BACKGROUND_SCALE, BACKGROUND_SCALE);
        C2D_DrawSpriteTinted(&bg, &tint);
    }
}

// a ground's sprites in grounds.t3s: the 2.0 ones take two (the fill after it)
const int ground_indexes[G_COUNT] = { 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26 };

void draw_ground(float cam_x, float cam_y, float y, bool is_ceiling, int screen_width) {
#ifdef __PSP__
    // the pause menu merged over the level: the touch screen's ground stays out
    if (psp_merged_bottom_now() && game_state == STATE_GAME) return;
#endif
    change_blending(false);
    int mult = (is_ceiling ? -1 : 1);
    
    C2D_ImageTint tint = { 0 };
    Color col = channels[get_col_channel_index(CHANNEL_GROUND)].color;
    C2D_PlainImageTint(&tint, C2D_Color32(col.r, col.g, col.b, 255), 1.f);

    int sheet_id = ground_indexes[level_info.ground_id];
    // the 2.0 grounds (8-11) are two layers: the strip at the line and the
    // fill under it, each with its own color channel
    bool has_l2 = level_info.ground_id >= 7;

    C2D_Sprite ground = { 0 };
    C2D_SpriteFromSheet(&ground, groundSheet, sheet_id);
    C3D_TexSetFilter(ground.image.tex, GPU_LINEAR, GPU_LINEAR);

    if (is_ceiling) y += GROUND_SIZE;

    // the strip's bottom sits at the ground line: its top does not, so it
    // is shifted down by what it is shorter than a whole ground
    float g_y = y;
    if (has_l2) {
        if (!is_ceiling) {
            g_y -= GROUND_SIZE - ground.image.subtex->height - 1;
        } else {
            g_y -= 1;
        }
    }

    // First draw the ground
    float calc_x = 0 - positive_fmodf(cam_x, GROUND_SIZE);
    float calc_y = SCREEN_HEIGHT - ((y - cam_y));
    float ground_calc_y = SCREEN_HEIGHT - ((g_y - cam_y));

    for (float i = -GROUND_SIZE; i < (screen_width / SCALE) + GROUND_SIZE; i += GROUND_SIZE) {
        C2D_SpriteSetPos(&ground, calc_x + i, ground_calc_y);
        C2D_SpriteSetScale(&ground, 1.f, mult);
        C2D_DrawSpriteTinted(&ground, &tint);
    }

    if (has_l2) {
        col = channels[get_col_channel_index(CHANNEL_GROUND_2)].color;
        C2D_PlainImageTint(&tint, C2D_Color32(col.r, col.g, col.b, 255), 1.f);

        C2D_Sprite ground2 = { 0 };
        C2D_SpriteFromSheet(&ground2, groundSheet, sheet_id + 1);
        C3D_TexSetFilter(ground2.image.tex, GPU_LINEAR, GPU_LINEAR);

        float g2_y = y;
        if (is_ceiling) g2_y -= GROUND_SIZE - ground2.image.subtex->height;

        ground_calc_y = SCREEN_HEIGHT - ((g2_y - cam_y));

        for (float i = -GROUND_SIZE; i < (screen_width / SCALE) + GROUND_SIZE; i += GROUND_SIZE) {
            C2D_SpriteSetPos(&ground2, calc_x + i, ground_calc_y);
            C2D_SpriteSetScale(&ground2, 1.f, mult);
            C2D_DrawSpriteTinted(&ground2, &tint);
        }
    }

    C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, 100), 1.f);
    C2D_Sprite ground_shadow = { 0 };

    C2D_SpriteFromSheet(&ground_shadow, ui_sheet, 361);
    C3D_TexSetFilter(ground_shadow.image.tex, GPU_LINEAR, GPU_LINEAR);

    // Left shadow
    C2D_SpriteSetPos(&ground_shadow, 0, calc_y);
    C2D_SpriteSetScale(&ground_shadow, 1.f, 1.f);
    C2D_DrawSpriteTinted(&ground_shadow, &tint);

    // Right shadow
    C2D_SpriteSetPos(&ground_shadow, screen_width / SCALE, calc_y);
    C2D_SpriteSetCenter(&ground_shadow, 1.f, 0.f);
    C2D_SpriteSetScale(&ground_shadow, -1.f, 1.f);
    C2D_DrawSpriteTinted(&ground_shadow, &tint);

    int line_chan = get_col_channel_index(CHANNEL_LINE);
    // Then draw the line
    if (channels[line_chan].blending) {
        change_blending(true);
    }

    col = channels[line_chan].color;
    C2D_PlainImageTint(&tint, C2D_Color32(col.r, col.g, col.b, 255), 1.f);

    float line_offset = -((GROUND_SIZE / 2) - (LINE_HEIGHT / 2)) * mult;
    // the level's line (kA17): 1.9's is 0, the two 2.0 added are 1 and 2
    static const int line_indexes[GROUND_LINES] = { 28, 0, 29 };
    int line_id = level_info.ground_line_id;
    if (line_id < 0 || line_id >= GROUND_LINES) line_id = 0;

    C2D_Sprite line = { 0 };
    C2D_SpriteFromSheet(&line, groundSheet, line_indexes[line_id]);
    C3D_TexSetFilter(line.image.tex, GPU_LINEAR, GPU_LINEAR);
    C2D_SpriteSetCenter(&line, 0.5f, 0.5f);
    // GD draws it as wide as its screen: stretched to this one's width, or
    // its faded ends would show in the middle of it
    float line_w = (screen_width / SCALE) / (float) line.image.subtex->width;
    C2D_SpriteSetScale(&line, line_w, 1.f);
    C2D_SpriteSetPos(&line, screen_width / SCALE / 2, (GROUND_SIZE / 2) + calc_y + line_offset);
    C2D_DrawSpriteTinted(&line, &tint);

    if (channels[line_chan].blending) {
        change_blending(false);
    }
}

float complete_text_elapsed = 0;
void draw_end_wall(float delta) {  
    float calc_x = ((level_info.wall_x - state.camera_x));
    float calc_y =  positive_fmodf(state.camera_y, 30) + 15;  
    if (level_info.wall_y > 0) {
        // Draw each wall block
        for (float i = -30; i < SCREEN_HEIGHT_AREA + 30; i += 30) {
            C2D_Sprite block = { 0 };
            C2D_SpriteFromSheet(&block, spriteSheet, game_objects[2].texture);
            C3D_TexSetFilter(block.image.tex, GPU_LINEAR, GPU_LINEAR);
            C2D_SpriteSetCenter(&block, 0.5f, 0.5f);
            C2D_SpriteSetPos(&block, get_mirror_x(calc_x, state.mirror_factor), calc_y + i);
            C2D_SpriteSetRotationDegrees(&block, adjust_angle(270, 0, state.mirror_mult < 0));
            C2D_DrawSprite(&block);
        }

        change_blending(true);

        C2D_ImageTint tint = { 0 };
        Color col = get_p2_if_black(p1_color);
        C2D_PlainImageTint(&tint, C2D_Color32(col.r, col.g, col.b, 255), 1.f);

        // Draw glow
        for (float i = -30; i < SCREEN_HEIGHT_AREA + 30; i += 30) {
            C2D_Sprite glow = { 0 };
            C2D_SpriteFromSheet(&glow, spriteSheet, game_objects[503].texture);
            C3D_TexSetFilter(glow.image.tex, GPU_LINEAR, GPU_LINEAR);
            C2D_SpriteSetCenter(&glow, 0.5f, 0.5f);
            C2D_SpriteSetPos(&glow, get_mirror_x(calc_x - 25, state.mirror_factor), calc_y + i);
            C2D_SpriteSetRotationDegrees(&glow, adjust_angle(270, 0, state.mirror_mult < 0));
            C2D_DrawSpriteTinted(&glow, &tint);
        }
    }   
    change_blending(false);
}

void draw_attempt_text() {
    int attempts = state.current_data.attempts;

    float calc_x = (state.attempt_text_pos.x - state.camera_x);
    float calc_y = SCREEN_HEIGHT - ((state.attempt_text_pos.y - state.camera_y));  

    if (calc_x > -200) {
        const Charset *font = level_font ? level_font : &bigFont_fontCharset;
        C2D_SpriteSheet *sheet = (loaded_level_font > 0 && level_font_sheet) ? &level_font_sheet : &bigFont_sheet;
        draw_text(font, sheet, get_mirror_x(calc_x, state.mirror_factor), calc_y, 1, (settingsState.doNot ? -1 : 1), 0.5f, true, "Attempt %d", attempts);
    }
}

float object_creating_time = 0;
float object_sorting_time = 0;
float object_drawing_time = 0;


static bool has_key_on_screen = false;

void create_objects() {
#ifdef __PSP__
    if (!particle_emit_lut_ready) init_particle_emit_lut();
    for (int c = 0; c < COL_CHANNEL_NUM; c++)
        chan_blending_lut[c] = channels[c].blending ? 1 : 0;
#endif
    has_key_on_screen = false;
    sprite_count = 0;

    // Player sprite
    // Only needs one as its only for sorting purposes
    SpriteObject *vo = &viewable_objects[sprite_count];

    C2D_Sprite spr = { 0 };
    vo->spr = spr;
    vo->obj = -1;
    vo->layer = 0;
    vo->col_type = 0;
    vo->opacity = 1.f;
    vo->col_channel = 0;
    viewable_objects_ptr[sprite_count] = vo;
    sprite_count++;

    int width = ceilf((SCREEN_WIDTH_AREA) / SECTION_SIZE);
    int height = ceilf((SCREEN_HEIGHT_AREA) / SECTION_SIZE);
    int cam_sx = (int)((state.camera_x) / SECTION_SIZE);
    int cam_sy = (int)((state.camera_y - LEVEL_Y_OFFSET) / SECTION_SIZE);
    const float screen_w = SCREEN_WIDTH / SCALE;
    const float screen_h = SCREEN_HEIGHT / SCALE;
    const bool mirror_neg = (state.mirror_mult < 0);
    const float cam_x = state.camera_x;
    const float cam_y = state.camera_y;
    const int obj_count = objects.count;
    const float * __restrict ox = objects.x;
    const float * __restrict oy = objects.y;
    const u16 * __restrict oids = objects.id;
    const bool * __restrict otoggled = objects.toggled;
    const bool no_fade_fx = (current_fading_effect == FADE_NONE);
    u64 start = svcGetSystemTick();
    // Create sprites (2-section margin so large scaled deco/bossfight pieces aren't clipped early)
#ifdef __PSP__
    for (int x = -2; x <= width + 1; x++) {
        for (int y = -2; y <= height + 1; y++) {
#else
    for (int x = -1; x <= width; x++) {
        for (int y = -1; y <= height; y++) {
#endif
            int sx = cam_sx + x;
            int sy = cam_sy + y;
            if (sx < 0) continue;
            if (sy < 0) continue;

            Section *sec = get_section(sx, sy);
            if (!sec || !sec->objects) continue;
            const int * __restrict sec_objs = sec->objects;
            const int sec_n = sec->object_count;
            for (int i = 0; i < sec_n; i++) {
                int obj = sec_objs[i];
                if ((unsigned)obj >= (unsigned)obj_count) continue;
                if (otoggled[obj]) continue;
                int id = oids[obj];
                if (!is_valid_object(id)) continue;
#ifdef __PSP__
                {
                    const GameObject *go = &game_objects[id];
                    if (go->texture < 0 && go->child_count == 0 && go->glow_frame < 0 && id != 914 && id != 1615)
                        continue;
                }
#endif
                
                float calc_x = (ox[obj] - cam_x);
                float calc_y = SCREEN_HEIGHT - ((oy[obj] - cam_y));  
#ifdef __PSP__
                float obj_scale = OBJ_SCALE(obj);
                // as far off the screen as the object's own sprites reach
                // (the animated 2.0 ones are worked out over all their frames
                // at load, so they need no flat margin either; a fade moving
                // the objects around still does)
                float cull_r = object_cull_radius[id];
                float reach = cull_r * obj_scale * 1.3f + 8.f;
                if (reach < CULL_MARGIN && cull_r <= 0.f)
                    reach = CULL_MARGIN;
                if (!no_fade_fx) reach = CULL_MARGIN;
#else
                const float reach = 60.f;
#endif
                if (calc_x < -reach || calc_x >= screen_w + reach) continue;
                if (calc_y < -reach || calc_y >= screen_h + reach) continue;

#ifdef __PSP__
                // an alpha trigger has faded every group it is in to nothing:
                // it draws nothing, and each sprite costs its picking, its
                // sort and its vertices (the trigger brings it back)
                if (trig2_object_hidden(obj)) continue;
#endif

                int fade_val = obj_edge_fade(calc_x, screen_w);
                bool fade_edge = (fade_val == 255 || fade_val == 0);

                if (fade_edge) handle_special_fading(obj, calc_x, calc_y);
#ifdef __PSP__
                if (fade_val == 0 && get_obj_opacity_from_fade(obj, 0) == 0) {
                    objects.opacity[obj] = 0.f;
                    continue;
                }
#endif
                int fade_x = 0;
                int fade_y = 0;

                float fade_scale = 1.f;

                if (current_fading_effect != FADE_NONE || fade_val != 255) {
                    get_fade_vars(obj, calc_x, &fade_x, &fade_y, &fade_scale);
                }

                // Handle saw rotation (custom key 97/98 overrides default random direction)
                float spin_speed = 0.f;
#ifdef __PSP__
                if (trig2_rot_override(obj, &spin_speed)) {
                    if (spin_speed != 0.f)
                        objects.rotation[obj] += spin_speed * delta;
                } else
#endif
                {
                    spin_speed = get_rotation_speed(id);
                    if (spin_speed != 0.f)
                        objects.rotation[obj] += ((objects.random[obj] & 1) ? -spin_speed : spin_speed) * delta;
                }
                
                // Handle special fade types
                if (current_fading_effect != FADE_NONE || fade_val != 255) {
                    get_special_fading_vars(obj, fade_val, &calc_x);
                }

                if (id == KEY_OBJ) has_key_on_screen = true;

                spawn_object_at_fade(
                    obj,
                    id,
                    get_mirror_x(calc_x + fade_x, state.mirror_factor),
                    calc_y + fade_y,
                    objects.rotation[obj],
                    objects.flippedH[obj] ^ mirror_neg,
                    objects.flippedV[obj],
#ifdef __PSP__
                    fade_scale * obj_scale,
#else
                    fade_scale,
#endif
                    fade_val
                );

#ifdef __PSP__
                if (particle_emit_lut[id]) {
                    spawn_object_particles(obj);
                }
#else
                spawn_object_particles(obj);
#endif
            }
        }
    }
    
    u64 end = svcGetSystemTick();
    u64 ticks = end - start;
    object_creating_time = ticks / CPU_TICKS_PER_MSEC;
    
    start = svcGetSystemTick();
    // Sort
#ifdef __PSP__
    {
        // the most sprites a frame has had, in the log (to size MAX_SPRITES)
        static int peak;
        if (sprite_count > peak + peak / 8) {
            peak = sprite_count;
            psp_log("peak: %d sprites\n", peak);
        }
    }
#endif
    sort_viewable_objects(viewable_objects_ptr, sprite_count);
    end = svcGetSystemTick();
    ticks = end - start;
    object_sorting_time = ticks / CPU_TICKS_PER_MSEC;
}


// Spider dash effect (ported from gd3ds-2.1)
#define MAX_SPIDER_DASH_FX 4
#define SPIDER_DASH_FRAME_TIME 0.04f
#define SPIDER_DASH_FRAME_COUNT 8
#define SPIDER_DASH_LIFETIME (SPIDER_DASH_FRAME_TIME * SPIDER_DASH_FRAME_COUNT)
#define SPIDER_DASH_WIDTH 221.f

typedef struct {
    bool active;
    float x, y;
    float rotation;
    float scaleX;
    float elapsed;
    u32 color;
    unsigned int startFrame;
} SpiderDashEffect;

static SpiderDashEffect spider_dash_effects[MAX_SPIDER_DASH_FX];
static const signed char spider_dash_off_x[SPIDER_DASH_FRAME_COUNT] = { 2, -4, -31, -47, -55, -72, -79, -98 };
static const signed char spider_dash_off_y[SPIDER_DASH_FRAME_COUNT] = { 0, 0, 0, 1, 1, 1, 1, 2 };

void add_spider_dash_effect(float x, float from_y, float to_y, bool upside_down, u32 color) {
    SpiderDashEffect *fx = NULL;
    for (int i = 0; i < MAX_SPIDER_DASH_FX; i++) {
        if (!spider_dash_effects[i].active) { fx = &spider_dash_effects[i]; break; }
    }
    if (!fx) return;
    fx->active = true;
    fx->x = x;
    fx->y = from_y + (to_y - from_y) * 0.5f;
    fx->rotation = upside_down ? 90.f : -90.f;
    fx->scaleX = (fabsf(from_y - to_y) + 30.f) / SPIDER_DASH_WIDTH;
    fx->elapsed = 0.f;
    fx->color = color;
    fx->startFrame = frame_counter;
}


void draw_spider_dash_effects(float delta) {
    if (!player_effects_sheet) return;
    for (int i = 0; i < MAX_SPIDER_DASH_FX; i++) {
        SpiderDashEffect *fx = &spider_dash_effects[i];
        if (!fx->active) continue;
        fx->elapsed += delta;
        if (fx->elapsed >= SPIDER_DASH_LIFETIME) { fx->active = false; continue; }

        float x = get_mirror_x(fx->x - state.camera_x, state.mirror_factor);
        float y = SCREEN_HEIGHT - (fx->y - state.camera_y);
        int frame = (int)(fx->elapsed / SPIDER_DASH_FRAME_TIME);
        if (frame >= SPIDER_DASH_FRAME_COUNT) frame = SPIDER_DASH_FRAME_COUNT - 1;

        float offx = spider_dash_off_x[frame] * fx->scaleX;
        float offy = (float)spider_dash_off_y[frame];
        float rad = C3D_AngleFromDegrees(fx->rotation);
        float cr = cosf(rad), sr = sinf(rad);
        float px = x + offx * cr - offy * sr;
        float py = y + offx * sr + offy * cr;

        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, fx->color, 1.f);
        C2D_Sprite spr = { 0 };
        C2D_SpriteFromSheet(&spr, player_effects_sheet, PLAYER_EFFECTS_SPIDER_START + frame);
        C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
        C2D_SpriteSetPos(&spr, (int)px, (int)py);
        C2D_SpriteSetScale(&spr, fx->scaleX, 1.f);
        C2D_SpriteSetRotationDegrees(&spr, fx->rotation);
        C2D_DrawSpriteTinted(&spr, &tint);
    }
}
void draw_player_effects() {
    change_blending(true);
#ifdef __PSP__
    bool hidden = (game_state == STATE_GAME && trig2_player_hidden());
#else
    bool hidden = false;
#endif
    for (int i = 0; i < 2; i++) {
        if (!hidden) {
            drawParticleSystem(&drag_particles[i], 0, 0, 1.f);
            drawParticleSystem(&ship_fire_particles[i], 0, 0, 1.f);
            drawParticleSystem(&robot_fire_particles[i], 0, 0, 1.f);
            drawParticleSystem(&ship_secondary_particles[i], 0, 0, 1.f);
            drawParticleSystem(&secondary_particles[i], 0, 0, 1.f);
            drawParticleSystem(&burst_particles[i], 0, 0, 1.f);
            drawParticleSystem(&land_particles[i], 0, 0, 1.f);
        }
        drawParticleSystem(&explosion_particles[i], 0, 0, 1.f);
    }
    drawParticleSystem(&brick_destroy_particles, 0, 0, 1.f);
    drawParticleSystem(&coin_pickup_particles, 0, 0, 1.f);
    drawParticleSystem(&glitter_particles, 0, 0, 1.f);
    if (!hidden) {
        if (!settingsState.lowDetailMode) draw_p1_trail(&state.player, 0);
        if (!settingsState.noPlayerTrail && !settingsState.lowDetailMode) MotionTrail_Draw(&trail_p1);
#ifdef __PSP__
        {
            u64 t0 = svcGetSystemTick();
            MotionTrail_DrawWaveTrail(&wave_trail_p1);
            psp_wave_draw_us += (u32)((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC * 1000);
        }
#else
        MotionTrail_DrawWaveTrail(&wave_trail_p1);
#endif
    }
}

void draw_post_player_effects() {
#ifdef __PSP__
    if (game_state == STATE_GAME && trig2_player_hidden()) return;
#endif
    change_blending(true);
    for (int i = 0; i < 2; i++) {
        drawParticleSystem(&drag_particles_2[i], 0, 0, 1.f);
    }
    change_blending(false);
}

void draw_player_graphics() {
    change_blending(false);
    
    draw_collect_effect();
    draw_key_effect();

    change_blending(true);
    draw_use_effects(get_use_effect_array_ptr(GFX_TOP));
    if (level_info.wall_y > 0) {
        drawParticleSystem(&end_wall_particles, 0, 0, 1);
        // Render rays
        draw_rays(delta);
    }
    draw_object_particles();
    draw_player_effects();
    draw_spider_dash_effects(delta);

#ifdef __PSP__
    if (!(game_state == STATE_GAME && trig2_player_hidden()))
#endif
    {
        if (!settingsState.lowDetailMode) draw_p1_trail(&state.player2, 1);
        
        if (!settingsState.noPlayerTrail && !settingsState.lowDetailMode) MotionTrail_Draw(&trail_p2);
#ifdef __PSP__
        {
            u64 t0 = svcGetSystemTick();
            MotionTrail_DrawWaveTrail(&wave_trail_p2);
            psp_wave_draw_us += (u32)((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC * 1000);
        }
#else
        MotionTrail_DrawWaveTrail(&wave_trail_p2);
#endif
    }
    change_blending(false);
    state.current_player = 0;
    draw_checkpoints();
    draw_player(&state.player);
    
    if (state.dual) {
        state.current_player = 1;
        draw_player(&state.player2);
    }  

    draw_post_player_effects();
}

void draw_objects() {
    u64 start = svcGetSystemTick();
#ifdef __PSP__
    const float screen_w = SCREEN_WIDTH / SCALE;
    const float screen_h = SCREEN_HEIGHT / SCALE;
#endif

    // Draw
    for (size_t s = 0; s < sprite_count; s++) {
        SpriteObject *obj = viewable_objects_ptr[s];

        if (obj->obj != -1) {
#ifdef __PSP__
            // off the screen: the GE would clip it, after its four vertices
            // had been built (a sprite turned any way fits in this circle)
            {
                const C2D_DrawParams *p = &obj->spr.params;
                float rr = (fabsf(p->pos.w) + fabsf(p->pos.h)) * 0.5f;
                if (p->pos.x + rr <= 0.f || p->pos.x - rr >= screen_w ||
                    p->pos.y + rr <= 0.f || p->pos.y - rr >= screen_h) continue;
            }

            change_blending(obj->blend);

#else
            int col_channel = obj->col_channel;
            
            ColorChannel col;

            if (col_channel < 0) {
                col.color.r = 255;
                col.color.g = 255;
                col.color.b = 255;
                col.blending = false;
            } else {
                col = channels[get_col_channel_index(col_channel)];
            }

            // Cull invisible objects (before the blending: a state change
            // flushes what is drawn, and one for nothing costs a stall)
            if ((col.color.r | col.color.g | col.color.b) == 0 && col.blending) continue;

            change_blending(col.blending);
#endif

            if (has_key_on_screen && objects.id[obj->obj] == KEY_OBJ) {
                // the key bobs (new sprite: the cached one stays put)
                C2D_Sprite spr = obj->spr;
                C2D_SpriteMove(&spr, 0.0f, key_float_offset(obj->obj));
#ifdef __PSP__
                PSP_DrawSpritePlain(&spr, obj->color);
#else
                C2D_DrawSpriteTinted(&spr, &obj->tint);
#endif
            } else {
#ifdef __PSP__
                PSP_DrawSpritePlain(&obj->spr, obj->color);
#else
                C2D_DrawSpriteTinted(&obj->spr, &obj->tint);
#endif
            }
        } else {
#ifdef __PSP__
            // the texts at the player's layer: over what is behind it
            draw_text_objects(false);
#endif
            draw_player_graphics();
        }
    }

#ifdef __PSP__
    // the texts in front of the player, over the objects already drawn
    change_blending(false);
    draw_text_objects(true);
#endif

    change_blending(true);
    drawParticleSystem(&slow_speed_particles, 0, 0, 1.f);
    drawParticleSystem(&normal_speed_particles, 0, 0, 1.f);
    drawParticleSystem(&fast_speed_particles, 0, 0, 1.f);
    drawParticleSystem(&faster_speed_particles, 0, 0, 1.f);
    drawParticleSystem(&fastest_speed_particles, 0, 0, 1.f);
    change_blending(false);

    if (state.hitbox_display) {
        for (size_t s = 0; s < sprite_count; s++) {
            SpriteObject *obj = viewable_objects_ptr[s];
            if (obj->obj != -1)     
                draw_hitbox(obj->obj);
            else {
                draw_player_hitbox(&state.player);
                if (state.hitbox_display == 2) draw_hitbox_trail(0);
                
                if (state.dual) {
                    draw_player_hitbox(&state.player2);
                    if (state.hitbox_display == 2) draw_hitbox_trail(1);
                }
            }
        }
    }

    u64 end = svcGetSystemTick();
    u64 ticks = end - start;
    object_drawing_time = ticks / CPU_TICKS_PER_MSEC;
}

void update_touch_effect(float delta) {
    touchPosition pos;
    hidTouchRead(&pos);

    u32 kDown = hidKeysDown();
    u32 kHeld = hidKeysHeld();

    touch_drag_particles.emitting = false;

    if ((settingsState.touchEffectEverywhere || (game_state == STATE_GAME && !game_paused)) && (kHeld & KEY_TOUCH) && !get_fade_status()) {
        // Flipped for particles
        float flipped_y = SCREEN_HEIGHT - pos.py;

        // Use effect
        if (kDown & KEY_TOUCH) {
            UseEffect *effect = add_use_effect(pos.px, pos.py, USE_EFFECT_OBJ_NOTHING, &tap_effect, get_use_effect_array_ptr(GFX_BOTTOM));    
            touch_explosion_particles.emitterX = pos.px;
            touch_explosion_particles.emitterY = flipped_y;
            spawnMultipleParticles(&touch_explosion_particles, 50);
            if (effect) {
                Color p1_not_white = get_white_if_black(p1_color);

                effect->def.colorR = p1_not_white.r / 255.f;
                effect->def.colorG = p1_not_white.g / 255.f;
                effect->def.colorB = p1_not_white.b / 255.f;
            }
            touch_effect_drag_timer = 0.08f;
        }

        touch_drag_particles.emitterX = pos.px;
        touch_drag_particles.emitterY = flipped_y;
        touch_drag_particles.emitting = (touch_effect_drag_timer <= 0);
        if (touch_effect_drag_timer > 0) {
            touch_effect_drag_timer -= delta;
        }

        
    }
    update_use_effects(delta, get_use_effect_array_ptr(GFX_BOTTOM));
    updateParticleSystem(&touch_explosion_particles, delta);
    updateParticleSystem(&touch_drag_particles, delta);
}

void draw_touch_effect() {
    draw_use_effects(get_use_effect_array_ptr(GFX_BOTTOM));
    drawParticleSystem(&touch_drag_particles, 0, 0, 1.f);
    drawParticleSystem(&touch_explosion_particles, 0, 0, 1.f);
}

void draw_bottom_particles() {
#ifdef __PSP__
    // the pause menu merged over the level: the touch screen's scenery stays out
    if (psp_merged_bottom_now()) return;
#endif
    drawParticleSystem(&glitter_particles_bottom, 0, 0, 1.f);
    drawParticleSystem(&slow_speed_particles_bottom, 0, 0, 1.f);
    drawParticleSystem(&normal_speed_particles_bottom, 0, 0, 1.f);
    drawParticleSystem(&fast_speed_particles_bottom, 0, 0, 1.f);
    drawParticleSystem(&faster_speed_particles_bottom, 0, 0, 1.f);
    drawParticleSystem(&fastest_speed_particles_bottom, 0, 0, 1.f);
}

void update_bottom_particles(float delta) {
#ifdef __PSP__
    // the touch screen's scenery isn't shown (one screen, or the top one
    // alone): nothing to move either
    if (psp_view == PSP_VIEW_MERGED || psp_view == PSP_VIEW_TOP) return;
#endif
    glitter_particles_bottom.emitting = false;

    bool flying_gamemode = (state.player.gamemode == GAMEMODE_SHIP || state.player.gamemode == GAMEMODE_BIRD || state.player.gamemode == GAMEMODE_DART);
    if (state.dual) flying_gamemode = flying_gamemode || (state.player2.gamemode == GAMEMODE_SHIP || state.player2.gamemode == GAMEMODE_BIRD || state.player2.gamemode == GAMEMODE_DART);

    // If in game and not paused and not fading, update the particles spawning
    if (((game_state == STATE_GAME && !game_paused)) && !get_fade_status()) {
        if (flying_gamemode) {
            glitter_particles_bottom.emitterX = state.camera_x_middle;
            glitter_particles_bottom.emitterY = 240/2;
            glitter_particles_bottom.emitting = true;
        }
        slow_speed_particles_bottom.emitting = slow_speed_particles_timer > 0;
        slow_speed_particles_bottom.emitterX = 320/SCALE;
        slow_speed_particles_bottom.emitterY = 240/2;

        normal_speed_particles_bottom.emitting = normal_speed_particles_timer > 0;
        normal_speed_particles_bottom.emitterX = 320/SCALE;
        normal_speed_particles_bottom.emitterY = 240/2;

        fast_speed_particles_bottom.emitting = fast_speed_particles_timer > 0;
        fast_speed_particles_bottom.emitterX = 320/SCALE;
        fast_speed_particles_bottom.emitterY = 240/2;
        
        faster_speed_particles_bottom.emitting = faster_speed_particles_timer > 0;
        faster_speed_particles_bottom.emitterX = 320/SCALE;
        faster_speed_particles_bottom.emitterY = 240/2;

        fastest_speed_particles_bottom.emitting = fastest_speed_particles_timer > 0;
        fastest_speed_particles_bottom.emitterX = 320/SCALE;
        fastest_speed_particles_bottom.emitterY = 240/2;
    }

    updateParticleSystem(&glitter_particles_bottom, delta);
    updateParticleSystem(&slow_speed_particles_bottom, delta);
    updateParticleSystem(&normal_speed_particles_bottom, delta);
    updateParticleSystem(&fast_speed_particles_bottom, delta);
    updateParticleSystem(&faster_speed_particles_bottom, delta);
    updateParticleSystem(&fastest_speed_particles_bottom, delta);
}

void spawn_icon_at(
    int gamemode,
    int id,
    bool glow,
    float x,
    float y,
    float deg,
    unsigned char flip_x,
    unsigned char flip_y,
    float scale,
    u32 p1_color,
    u32 p2_color,
    u32 glow_color
) {
    const Icon icon = icons[gamemode][id];
    const IconPart *parts = icon.parts;

    float rad = C3D_AngleFromDegrees(deg);
    float cos_r = cosf(rad);
    float sin_r = sinf(rad);

    int flip_x_mult = (flip_x ? -1 : 1);
    int flip_y_mult = (flip_y ? -1 : 1);

    float m00 = cos_r;
    float m01 = sin_r;
    float m10 = sin_r;
    float m11 = -cos_r;

    float sx = scale * flip_x_mult;
    float sy = scale * flip_y_mult;

    C2D_Sprite spr = { 0 };

    C2D_ImageTint tints[icon.part_count];

    for (size_t i = 0; i < icon.part_count; i++) {
        C2D_PlainImageTint(&tints[i], C2D_Color32(255, 255, 255, 255), 1.0f);
    }

    int count = icon.part_count;

    if (!glow) count--;

    C2D_PlainImageTint(&tints[0], p1_color, 1.0f);
    C2D_PlainImageTint(&tints[1], p2_color, 1.0f);
    C2D_PlainImageTint(&tints[icon.part_count - 1], glow_color, 1.0f);

    for (size_t i = 0; i < count; i++) {
        size_t real_index = i;
        // Swap p1 and p2 layers
        if (i==0) real_index = 1;
        else if (i==1) real_index = 0;

        if (gamemode == GAMEMODE_BIRD) {
            if (i==2) real_index = 0;
            else if (i < 2) real_index++;
        }
        
        const IconPart *part = &parts[real_index];

        if (part->texture >= 0) {

            float local_x = part->x * flip_x_mult;
            float local_y = part->y * flip_y_mult;

            float rot_x = local_x * m00 + local_y * m01;
            float rot_y = local_x * m10 + local_y * m11;

            float p_x = x + rot_x * scale;
            float p_y = y + rot_y * scale;

            C2D_SpriteFromSheet(&spr, iconSheet, part->texture);
            C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
            C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);

            C2D_SpriteSetPos(&spr, p_x, p_y);
            C2D_SpriteSetScale(&spr, sx, sy);
            C2D_SpriteSetRotation(&spr, rad);

            C2D_DrawSpriteTinted(&spr, &tints[real_index]);
        }
    }
}

#ifdef __PSP__
// GD 2.0's objects (and the robot), made from the player's own copy of GD:
// in memory only while a level that has them is (512 KB on a PSP-1000).
// Without the sheet those objects just don't show
void v2_sheet_need(bool need) {
    robots_sheet_need(need);
    if (need == (spriteSheetV2 != NULL)) return;
    if (need) {
        spriteSheetV2 = C2D_SpriteSheetLoad("romfs:/gfx/sprites_v2.t3x");
    } else {
        C2D_SpriteSheetFree(spriteSheetV2);
        spriteSheetV2 = NULL;
    }
    // the objects' sprites point into it
    free_cached_sprites();
    cache_all_sprites();
}

static bool level_uses_2p1_objects(void) {
    for (int i = 0; i < objects.count; i++) {
        int id = objects.id[i];
        if (id >= 914) return true; // 2.1 object ids start here
    }
    return false;
}

void p21_sheet_need(bool need) {
    bool have = (spriteSheet2p1 != NULL) && (spriteSheetAnim != NULL);
    if (need == have) return;
    if (need) {
        if (!spriteSheet2p1) spriteSheet2p1 = C2D_SpriteSheetLoad("romfs:/gfx/sprites_2p1.t3x");
        if (!spriteSheetAnim) spriteSheetAnim = C2D_SpriteSheetLoad("romfs:/gfx/animated.t3x");
        if (!player_effects_sheet) player_effects_sheet = C2D_SpriteSheetLoad("romfs:/gfx/playerEffects.t3x");
    } else {
        if (spriteSheet2p1) { C2D_SpriteSheetFree(spriteSheet2p1); spriteSheet2p1 = NULL; }
        if (spriteSheetAnim) { C2D_SpriteSheetFree(spriteSheetAnim); spriteSheetAnim = NULL; }
        if (player_effects_sheet) { C2D_SpriteSheetFree(player_effects_sheet); player_effects_sheet = NULL; }
    }
    free_cached_sprites();
    cache_all_sprites();
}

typedef struct {
    int obj;
    float scale_x, scale_y;
    char *text;
    int counter_item; // >=0: a GD 2.1 counter label, shows this item's count
} TextObject;

static TextObject *text_objs;
static int text_obj_count, text_obj_cap;

void text_objects_clear(void) {
    for (int i = 0; i < text_obj_count; i++) free(text_objs[i].text);
    free(text_objs);
    text_objs = NULL;
    text_obj_count = text_obj_cap = 0;
}

void text_object_add(int obj, const char *b64, float scale_x, float scale_y) {
    // GD's base64 is the URL one, and may come without its padding
    size_t n = strlen(b64);
    char *in = malloc(n + 4);
    unsigned char *out = malloc(n + 4);
    if (!in || !out) {
        free(in);
        free(out);
        return;
    }
    memcpy(in, b64, n + 1);
    while (n % 4) in[n++] = '=';
    in[n] = 0;
    fix_base64_url(in);
    int len = base64_decode(in, out);
    free(in);
    if (len <= 0) {
        free(out);
        return;
    }
    out[len] = 0;

    if (text_obj_count == text_obj_cap) {
        int cap = text_obj_cap ? text_obj_cap * 2 : 16;
        TextObject *grown = realloc(text_objs, cap * sizeof(TextObject));
        if (!grown) {
            free(out);
            return;
        }
        text_objs = grown;
        text_obj_cap = cap;
    }
    text_objs[text_obj_count++] = (TextObject){ obj, scale_x > 0 ? scale_x : 1.f, scale_y > 0 ? scale_y : 1.f, (char *)out, -1 };
}

// GD 2.1's counter label (1615): a text that shows an item's count, updated
// as the count changes (the count itself lives in triggers_v2.c)
void text_object_add_counter(int obj, int item_id, float scale_x, float scale_y) {
    if (text_obj_count == text_obj_cap) {
        int cap = text_obj_cap ? text_obj_cap * 2 : 16;
        TextObject *grown = realloc(text_objs, cap * sizeof(TextObject));
        if (!grown) return;
        text_objs = grown;
        text_obj_cap = cap;
    }
    text_objs[text_obj_count++] = (TextObject){ obj, scale_x > 0 ? scale_x : 1.f, scale_y > 0 ? scale_y : 1.f, NULL, item_id };
}

// drawn with the level's font (kA18), in their channel (white if none), with
// their groups' alpha and moves and the fade at the screen's edges
#ifdef __PSP__
int psp_counter_probe = 0;
#endif

void draw_text_objects(bool front) {
    const Charset *font = level_font ? level_font : &bigFont_fontCharset;
    C2D_SpriteSheet *sheet = (loaded_level_font > 0 && level_font_sheet) ? &level_font_sheet : &bigFont_sheet;

    for (int i = 0; i < text_obj_count; i++) {
        int obj = text_objs[i].obj;
        if (objects.toggled[obj]) continue;
        // in front of the player (a counter's zlayer is 5) or behind it: the
        // only call used to be at the player's layer, so a counter placed
        // behind blocks was drawn under them and never showed
        if ((objects.zlayer[obj] >= 5) != front) continue;

        float calc_x = objects.x[obj] - state.camera_x;
        float calc_y = SCREEN_HEIGHT - (objects.y[obj] - state.camera_y);
        // (wider than an object: a text is long)
        if (calc_x < -300 || calc_x >= (SCREEN_WIDTH / SCALE) + 300) continue;
        if (calc_y < -100 || calc_y >= (SCREEN_HEIGHT / SCALE) + 100) continue;

        int ch = objects.col_channel[obj] ? v2_channel(objects.col_channel[obj]) : CHANNEL_V2_WHITE;
        ColorChannel col = channels[get_col_channel_index(ch)];
        float opacity = col.alpha * (1.f / 255.f);
        trig2_object_color(obj, COLOR_TYPE_BASE, &col.color, &opacity);
        int alpha = get_obj_opacity(obj, calc_x) * opacity;
#ifdef __PSP__
        if (text_objs[i].counter_item >= 0) {
            extern int psp_counter_probe;
            // only while it is actually on screen, and a handful of frames
            if (psp_counter_probe > 0 && calc_x > -40 && calc_x < (SCREEN_WIDTH / SCALE) + 40) {
                psp_counter_probe--;
                // psp_log("CTRLBL ...") disabled: spammy per-frame log can stall
            }
        }
#endif
        if (alpha <= 0) continue;

        change_blending(col.blending);
        draw_text_tint = C2D_Color32(col.color.r, col.color.g, col.color.b, alpha);
        // turned about its center, as GD's objects (clockwise)
        C3D_Mtx view;
        C2D_ViewSave(&view);
        C2D_ViewTranslate(get_mirror_x(calc_x, state.mirror_factor), calc_y);
        if (objects.rotation[obj] != 0) C2D_ViewRotateDegrees(objects.rotation[obj]);
        draw_text(font, sheet, 0, 0,
                  text_objs[i].scale_x, text_objs[i].scale_y, 0.5f, false, "%s",
                  text_objs[i].counter_item >= 0 ? item_count_text(text_objs[i].counter_item) : text_objs[i].text);
        C2D_ViewRestore(&view);
    }
    draw_text_tint = C2D_Color32(255, 255, 255, 255);
    change_blending(false);
}

static C2D_SpriteSheet robotSheet;

void robots_sheet_need(bool need) {
    if (need == (robotSheet != NULL)) return;
    if (need) {
        robotSheet = C2D_SpriteSheetLoad("romfs:/gfx/robots.t3x");
    } else {
        C2D_SpriteSheetFree(robotSheet);
        robotSheet = NULL;
    }
}

// robots.psheet (psp/tools/mkrobots.py): 12 sprites a robot, 3 a part (main
// color, second color, uncolored extra). The poses' parts are these (the
// order of robot_part_tex in objects_v2_anim.inc)
#define ROBOT_SHEET_SPRITES 16
static const unsigned char robot_slot_part[ROBOT_PARTS] = { 3, 2, 4, 1, 3, 2, 4 };

void spawn_robot_at(float x, float y, float deg, unsigned char flip_x, unsigned char flip_y,
                    float scale, u32 p1_color, u32 p2_color, u32 glow_color, bool glow,
                    u8 *anim, float t, float robot_fire_scale) {
    spawn_robot_id_at(selected_robot, x, y, deg, flip_x, flip_y, scale, p1_color, p2_color,
                      glow_color, glow, anim, t, robot_fire_scale);
}

// the robot posed: its parts' second color, the main one over it and the
// extra over both
void spawn_robot_id_at(int id, float x, float y, float deg, unsigned char flip_x, unsigned char flip_y,
                       float scale, u32 p1_color, u32 p2_color, u32 glow_color, bool glow,
                       u8 *anim, float t, float robot_fire_scale) {
    // without the robots' sheet, the first one (from the 2.0 objects' sheet)
    bool own = robotSheet && id >= 1 && id <= ROBOT_COUNT;
    if (!own && !spriteSheetV2) return;

    // as wiidash: 30 frames a second; a start goes on to its loop two frames
    // before its end
    int a = *anim < sizeof(robot_anims) / sizeof(robot_anims[0]) ? *anim : ROBOT_ANIM_RUN;
    float ft = t * 30.f;
    int f = (int)ft % robot_anims[a].frames;
    if (f == robot_anims[a].frames - 2 && (a == ROBOT_ANIM_JUMP_START || a == ROBOT_ANIM_FALL_START)) {
        *anim = a + 1;
    }
    int g = (f + 1) % robot_anims[a].frames;
    float k = ft - (int)ft;

    float rad = C3D_AngleFromDegrees(deg);
    float cos_r, sin_r;
    psp_sincosf(rad, &sin_r, &cos_r);
    int fx = flip_x ? -1 : 1;
    int fy = flip_y ? -1 : 1;
    bool turned = (fx * fy) < 0;
    u32 colors[2] = { p1_color, p2_color };
    // with glow, every part's glow behind the whole robot first (a ghost copy,
    // no second color, has none)
    bool glow_pass = glow && own && p2_color;

  for (int pass = glow_pass ? 0 : 1; pass < 2; pass++) {
    for (int i = 0; i < ROBOT_PARTS; i++) {
        const AnimPose *p = &robot_anims[a].poses[f * ROBOT_PARTS + i];
        const AnimPose *q = &robot_anims[a].poses[g * ROBOT_PARTS + i];
        float px = (p->x + (q->x - p->x) * k) * fx;
        float py = (p->y + (q->y - p->y) * k) * fy;
        float psx = p->sx + (q->sx - p->sx) * k;
        float psy = p->sy + (q->sy - p->sy) * k;
        float d = q->rot - p->rot;
        if (d > 180.f) d -= 360.f;
        if (d < -180.f) d += 360.f;
        float prot = p->rot + d * k;

        // y up in the plist, down on screen; turned like the whole robot
        float sx_ = x + (px * cos_r + py * sin_r) * scale;
        float sy_ = y + (px * sin_r - py * cos_r) * scale;

        if (pass == 0) {
            C2D_Sprite spr = { 0 };
            C2D_ImageTint tint;
            C2D_SpriteFromSheet(&spr, robotSheet,
                                (id - 1) * ROBOT_SHEET_SPRITES + (robot_slot_part[i] - 1) * 4 + 3);
            C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
            C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
            C2D_SpriteSetPos(&spr, sx_, sy_);
            C2D_SpriteSetScale(&spr, scale * psx * fx, scale * psy * fy);
            C2D_SpriteSetRotation(&spr, rad + C3D_AngleFromDegrees(turned ? -prot : prot));
            C2D_PlainImageTint(&tint, (glow_color & 0x00FFFFFF) | (p1_color & 0xFF000000), 1.0f);
            C2D_DrawSpriteTinted(&spr, &tint);
            continue;
        }

        // the second color under the main one (a ghost copy: p2_color 0, only the main)
        int first = p2_color ? 1 : 0, last = (own && p2_color) ? -1 : 0;
        for (int layer = first; layer >= last; layer--) {
#ifdef __PSP__
            // 2.1: fire boost anchored to animation part 6, main layer, before drawing part
            if (i == 6 && layer == 0 && robot_fire_scale > 0.05f && player_effects_sheet) {
                C2D_Sprite fspr = { 0 };
                C2D_SpriteFromSheet(&fspr, player_effects_sheet, PLAYER_EFFECTS_FIRE_BOOST);
                C2D_SpriteSetCenter(&fspr, 0.5f, 0.0f);
                C2D_SpriteSetPos(&fspr, sx_, sy_);
                C2D_SpriteSetScale(&fspr, scale * psx * fx * robot_fire_scale, scale * psy * fy * robot_fire_scale);
                C2D_SpriteSetRotation(&fspr, rad + C3D_AngleFromDegrees(turned ? -prot : prot) + C3D_AngleFromDegrees(flip_y ? 180.0f : 0.0f));
                C2D_ImageTint ftint;
                C2D_PlainImageTint(&ftint, C2D_Color32(255,255,255,255), 1.f);
                C2D_DrawSpriteTinted(&fspr, &ftint);
            }
#endif
            int rel;
            C2D_SpriteSheet *sheet;
            if (own) {
                // the extra (layer -1 here, 2 in the sheet), last and uncolored
                int sheet_layer = layer < 0 ? 2 : layer;
                rel = (id - 1) * ROBOT_SHEET_SPRITES + (robot_slot_part[i] - 1) * 4 + sheet_layer;
                sheet = &robotSheet;
            } else {
                sheet = get_sprite_sheet(robot_part_tex[i][layer], &rel);
            }
            C2D_Sprite spr = { 0 };
            C2D_ImageTint tint;
            C2D_SpriteFromSheet(&spr, *sheet, rel);
            C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
            C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
            C2D_SpriteSetPos(&spr, sx_, sy_);
            C2D_SpriteSetScale(&spr, scale * psx * fx, scale * psy * fy);
            C2D_SpriteSetRotation(&spr, rad + C3D_AngleFromDegrees(turned ? -prot : prot));
            C2D_PlainImageTint(&tint, layer < 0 ? (0x00FFFFFF | (p1_color & 0xFF000000)) : colors[layer], 1.0f);
            C2D_DrawSpriteTinted(&spr, &tint);
        }
    }
  }
}

// spiders.psheet (psp/tools/mkspiders.py): 16 sprites a spider, 4 a part (main,
// second color, uncolored extra, glow). The poses' parts are 0..3 (the order
// of the reference's spiderN icon parts: part 1..4 = these).
#include "player/spider_anim.inc"
#include "player/spider_part_offsets.inc"
static C2D_SpriteSheet spiderSheet;

void spiders_sheet_need(bool need) {
    if (need == (spiderSheet != NULL)) return;
    if (need) {
        spiderSheet = C2D_SpriteSheetLoad("romfs:/gfx/spiders.t3x");
    } else {
        C2D_SpriteSheetFree(spiderSheet);
        spiderSheet = NULL;
    }
}

void spawn_spider_at(float x, float y, float deg, unsigned char flip_x, unsigned char flip_y,
                     float scale, u32 p1_color, u32 p2_color, u32 glow_color, bool glow, u8 *anim, float t) {
    spawn_spider_id_at(selected_spider, x, y, deg, flip_x, flip_y, scale, p1_color, p2_color, glow_color, glow, anim, t);
}

// the spider posed: each part's layers bottom to top (main, second color over
// it, the uncolored extra, the glow). Parts with no sprite are skipped.
void spawn_spider_id_at(int id, float x, float y, float deg, unsigned char flip_x, unsigned char flip_y,
                        float scale, u32 p1_color, u32 p2_color, u32 glow_color, bool glow, u8 *anim, float t) {
    if (!spiderSheet || id < 1 || id > SPIDER_COUNT) return;

    int a = *anim < sizeof(spider_anims) / sizeof(spider_anims[0]) ? *anim : SPIDER_ANIM_RUN;
    float ft = t * 30.f;
    int frames = spider_anims[a].frame_count;
    int f = (int)ft % frames;
    int g = (f + 1) % frames;
    float k = ft - (int)ft;

    float rad = C3D_AngleFromDegrees(deg);
    float cos_r, sin_r;
    psp_sincosf(rad, &sin_r, &cos_r);
    int fx = flip_x ? -1 : 1;
    int fy = flip_y ? -1 : 1;
    bool turned = (fx * fy) < 0;

    // tint per layer: 0 main (p1), 1 second (p2), 2 extra (uncolored), 3 glow
    u32 layer_color[4] = { p1_color, p2_color, 0xFFFFFFFFu, glow_color };

    const SpiderFrame *frame = &spider_anims[a].frames[f];
    const SpiderFrame *nframe = &spider_anims[a].frames[g];

    // two passes, as wiidash draws it: every part's glow behind the whole
    // spider first, or a front part's glow painted over the legs behind it
    for (int pass = glow ? 0 : 1; pass < 2; pass++)
    for (int i = 0; i < frame->part_count; i++) {
        const SpiderPose *p = &frame->parts[i];
        const SpiderPose *q = &nframe->parts[i];
        if (pass == 0) {
            // the glow pass: one sprite a part, no second color, no extra
            const SpiderPose *gp = p;
            float gpx = (gp->px + (q->px - gp->px) * k) * 2.f * fx;
            float gpy = (gp->py + (q->py - gp->py) * k) * 2.f * fy;
            float gpsx = gp->sx + (q->sx - gp->sx) * k;
            float gpsy = gp->sy + (q->sy - gp->sy) * k;
            float gd = q->rot - gp->rot;
            if (gd > 180.f) gd -= 360.f;
            if (gd < -180.f) gd += 360.f;
            float gprot = gp->rot + gd * k;
            int gpart = gp->tex_part;
            if (gpart < 0 || gpart > 3) continue;
            float gx_ = x + (gpx * cos_r + gpy * sin_r) * scale;
            float gy_ = y + (gpx * sin_r - gpy * cos_r) * scale;
            C2D_Sprite spr = { 0 };
            C2D_ImageTint tint;
            C2D_SpriteFromSheet(&spr, spiderSheet, (id - 1) * 16 + gpart * 4 + 3);
            C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
            C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
            float offx = spider_part_off[id - 1][gpart][3][0] * fx;
            float offy = spider_part_off[id - 1][gpart][3][1] * fy;
            float partRad = rad + C3D_AngleFromDegrees(turned ? -gprot : gprot);
            float pr_c = cosf(partRad), pr_s = sinf(partRad);
            C2D_SpriteSetPos(&spr, gx_ + (offx * pr_c + offy * pr_s) * scale,
                                  gy_ + (offx * pr_s - offy * pr_c) * scale);
            C2D_SpriteSetScale(&spr, (gpsx < 0 ? -1.f : 1.f) * scale * fx,
                                     (gpsy < 0 ? -1.f : 1.f) * scale * fy);
            C2D_SpriteSetRotation(&spr, partRad);
            C2D_PlainImageTint(&tint, (glow_color & 0x00FFFFFF) | (p1_color & 0xFF000000), 1.0f);
            C2D_DrawSpriteTinted(&spr, &tint);
            continue;
        }
        // the spider's poses are the 2.1 data at its half scale (the port's robot
        // poses are the same data doubled), so the position is doubled here too
        float px = (p->px + (q->px - p->px) * k) * 2.f * fx;
        float py = (p->py + (q->py - p->py) * k) * 2.f * fy;
        float psx = p->sx + (q->sx - p->sx) * k;
        float psy = p->sy + (q->sy - p->sy) * k;
        float d = q->rot - p->rot;
        if (d > 180.f) d -= 360.f;
        if (d < -180.f) d += 360.f;
        float prot = p->rot + d * k;

        // y up in the data, down on screen; turned like the whole spider
        float sx_ = x + (px * cos_r + py * sin_r) * scale;
        float sy_ = y + (px * sin_r - py * cos_r) * scale;

        int part = p->tex_part; // 0..3
        // gd3ds-2.1 draws a part's second color layer (j1) first and its main (j0)
        // over it (the realIndex 0<->1 swap): the same order here
        static const int layer_order[4] = { 1, 0, 2, 3 };
        for (int li = 0; li < 3; li++) {
            int layer = layer_order[li];
            int rel = (id - 1) * 16 + part * 4 + layer;
            C2D_Sprite spr = { 0 };
            C2D_ImageTint tint;
            C2D_SpriteFromSheet(&spr, spiderSheet, rel);
            C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
            C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);

            // 2.1: part.x/y is the layer's own offset within the icon (the eye/extra
            // sits at a different spot than the head). Apply it in the part's local
            // space, then rotate by the pose like 2.1 does.
            float offx = spider_part_off[id - 1][part][layer][0] * fx;
            float offy = spider_part_off[id - 1][part][layer][1] * fy;
            float partRad = rad + C3D_AngleFromDegrees(turned ? -prot : prot);
            float pr_c = cosf(partRad), pr_s = sinf(partRad);
            float rotOffX = offx * pr_c + offy * pr_s;
            float rotOffY = offx * pr_s - offy * pr_c;
            C2D_SpriteSetPos(&spr, sx_ + rotOffX * scale, sy_ + rotOffY * scale);
            // as gd3ds-2.1's spider: the sprite is always at the icon scale, the
            // pose's own scale only picks its mirror (a -sx / -sy flips it)
            C2D_SpriteSetScale(&spr, (psx < 0 ? -1.f : 1.f) * scale * fx,
                                     (psy < 0 ? -1.f : 1.f) * scale * fy);
            C2D_SpriteSetRotation(&spr, partRad);
            C2D_PlainImageTint(&tint, layer_color[layer], 1.0f);
            C2D_DrawSpriteTinted(&spr, &tint);
        }
    }
}
#endif

void spawn_p1_layer_at(
    int gamemode,
    int id,
    float x,
    float y,
    float deg,
    unsigned char flip_x,
    unsigned char flip_y,
    float scale,
    u32 p1_color
) {
    const Icon icon = icons[gamemode][id];
    const IconPart *parts = icon.parts;

    float rad = C3D_AngleFromDegrees(deg);
    float cos_r = cosf(rad);
    float sin_r = sinf(rad);

    int flip_x_mult = (flip_x ? -1 : 1);
    int flip_y_mult = (flip_y ? -1 : 1);

    float m00 = cos_r;
    float m01 = sin_r;
    float m10 = sin_r;
    float m11 = -cos_r;

    float sx = scale * flip_x_mult;
    float sy = scale * flip_y_mult;

    C2D_Sprite spr = { 0 };

    C2D_ImageTint tint;

    C2D_PlainImageTint(&tint, p1_color, 1.0f);
        
    const IconPart *part = &parts[0];

    if (part->texture >= 0) {
        float local_x = part->x * flip_x_mult;
        float local_y = part->y * flip_y_mult;

        float rot_x = local_x * m00 + local_y * m01;
        float rot_y = local_x * m10 + local_y * m11;

        float p_x = x + rot_x * scale;
        float p_y = y + rot_y * scale;

        C2D_SpriteFromSheet(&spr, iconSheet, part->texture);
        C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
        C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);

        C2D_SpriteSetPos(&spr, p_x, p_y);
        C2D_SpriteSetScale(&spr, sx, sy);
        C2D_SpriteSetRotation(&spr, rad);

        C2D_DrawSpriteTinted(&spr, &tint);
    }
}

void spawn_glow_layer_at(
    int gamemode,
    int id,
    float x,
    float y,
    float deg,
    unsigned char flip_x,
    unsigned char flip_y,
    float scale,
    u32 glow_color
) {
    const Icon icon = icons[gamemode][id];
    const IconPart *parts = icon.parts;

    float rad = C3D_AngleFromDegrees(deg);
    float cos_r = cosf(rad);
    float sin_r = sinf(rad);

    int flip_x_mult = (flip_x ? -1 : 1);
    int flip_y_mult = (flip_y ? -1 : 1);

    float m00 = cos_r;
    float m01 = sin_r;
    float m10 = sin_r;
    float m11 = -cos_r;

    float sx = scale * flip_x_mult;
    float sy = scale * flip_y_mult;

    C2D_Sprite spr = { 0 };

    C2D_ImageTint tint;

    C2D_PlainImageTint(&tint, glow_color, 1.0f);
        
    const IconPart *part = &parts[icon.part_count - 1];

    if (part->texture >= 0) {
        float local_x = part->x * flip_x_mult;
        float local_y = part->y * flip_y_mult;

        float rot_x = local_x * m00 + local_y * m01;
        float rot_y = local_x * m10 + local_y * m11;

        float p_x = x + rot_x * scale;
        float p_y = y + rot_y * scale;

        C2D_SpriteFromSheet(&spr, iconSheet, part->texture);
        C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
        C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);

        C2D_SpriteSetPos(&spr, p_x, p_y);
        C2D_SpriteSetScale(&spr, sx, sy);
        C2D_SpriteSetRotation(&spr, rad);

        C2D_DrawSpriteTinted(&spr, &tint);
    }
}

float approachf(float current, float target, float speed, float smoothing) {
    float diff = target - current;
    float step = diff * smoothing; // smoothing in [0,1], e.g. 0.1 for gentle, 0.5 for fast
    if (fabsf(diff) < speed)
        return target;
    return current + step + (diff > 0 ? speed : -speed);
}


void handle_mirror_transition() {
    if (state.mirroring) {
        // Do the easing
        state.mirror_factor = easeValue(EASE_IN_OUT, state.original_mirror_factor, state.intended_mirror_factor, state.mirror_timer, MIRROR_DURATION, 1.2);

        state.mirror_speed_factor = 1 - 2*state.mirror_factor;
        if (state.mirror_factor >= 0.5f) {
            state.mirror_mult = -1;
        } else {
            state.mirror_mult = 1;
        }
    }
}