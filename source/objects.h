#pragma once

#include <stddef.h>
#include <stdint.h>

#define SPRITESHEET2_START 819

typedef enum {
   COLLISION_NONE = 0,
   COLLISION_BOX,
   COLLISION_CIRCLE,
   COLLISION_SLOPE
} CollisionShape;

typedef enum {
   COLOR_TYPE_BASE = 0,
   COLOR_TYPE_DETAIL,
   COLOR_TYPE_BLACK,
   COLOR_TYPE_WHITE,
   COLOR_TYPE_GLOW,
#ifdef __PSP__
   // GD 2.1: an object whose only colored part is its detail one (a monster's
   // white body with its color in a detail child): draw it with the detail color
   COLOR_TYPE_ONLY_DETAIL,
#endif
} ColorType;

typedef enum {
   HITBOX_SPECIAL = 0,
   HITBOX_SOLID,
   HITBOX_HAZARD
} HitboxType;

typedef struct {
    int texture;
    float x, y;
    float scale_x, scale_y;
    int flip_x, flip_y;
    int z;
    int z_layer_offset;
    float rot;
    int color_type;
    float opacity;
} ChildSprite;

typedef struct {
   int collision_type;
   float x, y;
   float width, height;
   int type;
} ObjectHitbox;

typedef struct {
    int texture;
    int glow_frame;
    float x, y;
    int z_layer;
    int z_order;
    int base_color;
    int color_type;
    int swap_base_detail;
    float opacity;
    int child_count;
    const ChildSprite* children;
    const ObjectHitbox* hitbox;
#ifdef __PSP__
    int detail_color; // the detail's default channel when not 1 (2.0 objects), else 0
#endif
} GameObject;

#define TEXTURE_COUNT 883
#ifdef __PSP__
// and the objects GD 2.0 added (psp/tools/wii2objects.py), their sprites in
// a sheet of their own from texture V2_TEXTURE_START, and GD 2.1's
// (psp/tools/import2p1.py), whose sprites go to SHEET_2P1_START / SHEET_ANIM_START
#include "objects_v2.h"
#include "objects_2p1.h"
#define GAME_OBJECT_COUNT GAME_OBJECT_COUNT_2P1
#else
#define GAME_OBJECT_COUNT 746
#endif

extern const GameObject game_objects[GAME_OBJECT_COUNT];
