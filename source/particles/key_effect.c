#include "key_effect.h"

#include <math.h>
#include "math_helpers.h"
#include "main.h"
#include "state.h"
#include "graphics.h"
#include "triggers_v2.h"
#include "objects.h"
#include "utils/gfx.h"
#include "easing.h"

typedef struct {
    float x, y;
    float vel_x, vel_y;
    float gravity;
    float elapsed;
    float opacity;
    float scale_x, scale_y;
    float detail_x, detail_y;

    int base_tex;
    int detail_tex;
    int main_channel;
    int detail_channel;
    int src_obj;   // the collectable it came from (-1: the key's own)

    bool active;
} KeyCollectEffect;

static KeyCollectEffect key_effects[KEY_EFFECT_POOL_SIZE] = { 0 };

float key_float_time = 0.0f;

#define KEY_DEG_TO_RAD (3.14159265358979f / 180.0f)

static int key_effect_spawn_slot(float x, float y, int base_tex, int detail_tex,
                      int main_channel, int detail_channel,
                      float scale_x, float scale_y,
                      unsigned char flip_x, unsigned char flip_y) {
    for (int i = 0; i < KEY_EFFECT_POOL_SIZE; i++) {
        KeyCollectEffect *e = &key_effects[i];
        if (e->active) continue;

        e->x = x;
        e->y = y;

        float angle = (KEY_EFFECT_ANGLE + KEY_EFFECT_ANGLE_VAR * random_float(-1.0f, 1.0f)) * KEY_DEG_TO_RAD;
        float speed = KEY_EFFECT_SPEED + KEY_EFFECT_SPEED_VAR * random_float(-1.0f, 1.0f);
        e->vel_x = cosf(angle) * speed;
        e->vel_y = sinf(angle) * speed;
        e->gravity = KEY_EFFECT_GRAVITY_Y;

        e->elapsed = 0.0f;
        e->opacity = 1.0f;
        e->scale_x = scale_x * (flip_x ? -1.0f : 1.0f);
        e->scale_y = scale_y * (flip_y ? -1.0f : 1.0f);
        e->detail_x = 0.f;
        e->detail_y = KEY_DETAIL_UP_PX_WORLD;
        e->base_tex = base_tex;
        e->detail_tex = detail_tex;
        e->main_channel = main_channel;
        e->detail_channel = detail_channel;
        e->src_obj = -1;
        e->active = true;
        return i;
    }
    return -1;
}

void key_effect_spawn(float x, float y, int base_tex, int detail_tex,
                      int main_channel, int detail_channel,
                      float scale_x, float scale_y,
                      unsigned char flip_x, unsigned char flip_y) {
    key_effect_spawn_slot(x, y, base_tex, detail_tex, main_channel, detail_channel,
                          scale_x, scale_y, flip_x, flip_y);
}

void update_key_effect(float delta) {
    key_float_time += delta;

    for (int i = 0; i < KEY_EFFECT_POOL_SIZE; i++) {
        KeyCollectEffect *e = &key_effects[i];
        if (!e->active) continue;

        e->vel_y += e->gravity * delta;
        e->x += e->vel_x * delta;
        e->y += e->vel_y * delta;

        e->elapsed += delta;
        e->opacity = easeValue(EASE_OUT, 1.0f, 0.0f, e->elapsed, KEY_EFFECT_LIFE, 2.0f);

        if (e->elapsed >= KEY_EFFECT_LIFE) e->active = false;
    }
}

static void draw_key_layer(int tex, float px, float py, int channel, float opacity, float scale_x, float scale_y) {
    if (tex < 0) return;

#ifdef __PSP__
    // 2.0 objects' channels are GD's numbering, not this game's
    channel = v2_channel(channel);
#endif

    ColorChannel *c = &channels[get_col_channel_index(channel)];
    // the collected key stays a solid color (no channel alpha / no fade)
    u8 alpha = (u8)(opacity * 255.0f);
    u32 tint = C2D_Color32(c->color.r, c->color.g, c->color.b, alpha);

    C2D_ImageTint itint = { 0 };
    C2D_PlainImageTint(&itint, tint, 1.0f);

    C2D_Sprite spr;
    if (!get_sprite_from_texture(tex, &spr)) return;
    C2D_SpriteSetPos(&spr, px, py);
    C2D_SpriteSetScale(&spr, scale_x * state.mirror_mult, scale_y);
    C2D_DrawSpriteTinted(&spr, &itint);
}

void draw_key_effect() {
    for (int i = 0; i < KEY_EFFECT_POOL_SIZE; i++) {
        KeyCollectEffect *e = &key_effects[i];
        if (!e->active) continue;

        float calc_x = e->x - state.camera_x;
        float calc_y = SCREEN_HEIGHT - (e->y - state.camera_y);

        float px = get_mirror_x(calc_x, state.mirror_factor) + KEY_EFFECT_DRAW_OFFSET;
        float py = calc_y + KEY_EFFECT_DRAW_OFFSET;
        float dpx = px + e->detail_x * e->scale_x * state.mirror_mult;
        float dpy = py - e->detail_y * e->scale_y;

        // the collectable's group can fade the object out (Fingerdash's counter
        // hides the coins): the burst it left behind must go with it
        float opacity = e->opacity;
        if (e->src_obj >= 0 && e->src_obj < objects.count) {
            int so = e->src_obj;
            // (not objects.toggled: a coin is marked toggled the instant it is
            // picked up, so that would hide the burst itself)
            if (trig2_object_hidden(so)) continue;
        }

        draw_key_layer(e->base_tex, px, py, e->main_channel, opacity, e->scale_x, e->scale_y);
        draw_key_layer(e->detail_tex, dpx, dpy, e->detail_channel, opacity, e->scale_x, e->scale_y);
    }
}

// GD 2.1's collectable pickup (small coins, hearts, potions, skulls): the same
// burst as the key, but the detail part sits where the object puts it
void collectable_effect_spawn(float x, float y, int base_tex, int detail_tex,
                              int main_channel, int detail_channel,
                              float detail_x, float detail_y,
                              float scale_x, float scale_y,
                              unsigned char flip_x, unsigned char flip_y, int src_obj) {
    int slot = key_effect_spawn_slot(x, y, base_tex, detail_tex, main_channel, detail_channel,
                                     scale_x, scale_y, flip_x, flip_y);
    if (slot < 0) return;
    // the slot it took, not "the last one that looks like it": two coins of
    // the same kind in the air are the same texture, and the wrong one was
    // stamped with the object (so it outlived the group's fade)
    KeyCollectEffect *e = &key_effects[slot];
    e->detail_x = detail_x;
    e->detail_y = detail_y;
    e->src_obj = src_obj;
}
