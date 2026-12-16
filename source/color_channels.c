#include <citro2d.h>
#include <string.h>
#include <stdint.h>
#include "color_channels.h"
#include "color.h"
#include "math_helpers.h"
#include <math.h>
#include "level_loading.h"
#include "main.h"
#include "graphics.h"
#include "player/collision.h"

#include <stdlib.h>

#include "state.h"
#include "triggers_v2.h"

Color p1_color;
Color p2_color;
Color glow_color;

ColorChannel channels[COL_CHANNEL_NUM];

ColTriggerBuffer col_trigger_buffer[COL_CHANNEL_NUM];

#ifndef __PSP__
// Convert channel id to buffer index
int get_col_channel_index(int channel) {
    if (channel >= CHANNEL_SPECIAL_START) {
        return (channel - CHANNEL_SPECIAL_START) + CHANNEL_NORMAL_END;
    } else if (channel < 0 || channel >= CHANNEL_NORMAL_END) {
        return 0;
    }

    return channel;
}
#endif

// Convert from buffer index to channel id
int get_col_channel_from_index(int index) {
    if (index >= CHANNEL_NORMAL_END) {
        return (index - CHANNEL_NORMAL_END) + CHANNEL_SPECIAL_START;
    } else if (index < 0 || index >= COL_CHANNEL_NUM) {
        return 0;
    }

    return index;
}

int convert_one_point_nine_channel(int channel) {
    switch (channel) {
        case 1: return CHANNEL_P1;
        case 2: return CHANNEL_P2;
        case 3: return COL_1;
        case 4: return COL_2;
        case 5: return CHANNEL_LBG;
        case 6: return COL_3;
        case 7: return COL_4;
        case 8: return CHANNEL_3DL;
    }

    return channel;
}

void init_col_channels() {
    memset(col_trigger_buffer, 0, sizeof(col_trigger_buffer));

    channels[0].color.r = 0;
    channels[0].color.g = 0;
    channels[0].color.b = 0;
    channels[0].blending = false;

    for (size_t chan = 1; chan < COL_CHANNEL_NUM; chan++) {
        channels[chan].color.r = 255;
        channels[chan].color.g = 255;
        channels[chan].color.b = 255;
        channels[chan].blending = false;
        col_trigger_buffer[chan].active = false;
    }

#ifdef __PSP__
    for (size_t chan = 0; chan < COL_CHANNEL_NUM; chan++) {
        channels[chan].alpha = 255;
        col_trigger_buffer[chan].new_alpha = 255;
    }
    copy_link_count = 0;
#endif

    int bg = get_col_channel_index(CHANNEL_BG);
    channels[bg].color.r = 0;
    channels[bg].color.g = 5;
    channels[bg].color.b = 100;
    
    int ground = get_col_channel_index(CHANNEL_GROUND);
    channels[ground].color.r = 40;
    channels[ground].color.g = 125;
    channels[ground].color.b = 255;

    // until a level or a trigger says otherwise, it follows the ground
    int ground2 = get_col_channel_index(CHANNEL_GROUND_2);
    channels[ground2].color = channels[ground].color;
       
    int line = get_col_channel_index(CHANNEL_LINE);
    channels[line].color.r = 255;
    channels[line].color.g = 255;
    channels[line].color.b = 255;
    channels[line].blending = true;
    
    int obj = get_col_channel_index(CHANNEL_OBJ);
    channels[obj].color.r = 255;
    channels[obj].color.g = 255;
    channels[obj].color.b = 255;
    
    int obj_blend = get_col_channel_index(CHANNEL_OBJ_BLENDING);
    channels[obj_blend].color.r = 255;
    channels[obj_blend].color.g = 255;
    channels[obj_blend].color.b = 255;
    channels[obj_blend].blending = true;
    
    int threedl = get_col_channel_index(CHANNEL_3DL);
    channels[threedl].color.r = 255;
    channels[threedl].color.g = 255;
    channels[threedl].color.b = 255;
    
    int chn_p1 = get_col_channel_index(CHANNEL_P1);
    channels[chn_p1].color = get_p2_if_black(p1_color);
    channels[chn_p1].blending = true;
        
    int chn_p2 = get_col_channel_index(CHANNEL_P2);
    channels[chn_p2].color = get_p1_if_black(p2_color);
    channels[chn_p2].blending = true;
    
    int lbg = get_col_channel_index(CHANNEL_LBG);
    channels[lbg].color.r = 255;
    channels[lbg].color.g = 255;
    channels[lbg].color.b = 255;
    channels[lbg].blending = true;

    int blue_glow = get_col_channel_index(CHANNEL_BLUE_GLOW);
    channels[blue_glow].color.r = 0;
    channels[blue_glow].color.g = 255;
    channels[blue_glow].color.b = 255;
    channels[blue_glow].blending = true;

    int yellow_glow = get_col_channel_index(CHANNEL_YELLOW_GLOW);
    channels[yellow_glow].color.r = 255;
    channels[yellow_glow].color.g = 255;
    channels[yellow_glow].color.b = 0;
    channels[yellow_glow].blending = true;

    int pink_glow = get_col_channel_index(CHANNEL_PINK_GLOW);
    channels[pink_glow].color.r = 255;
    channels[pink_glow].color.g = 0;
    channels[pink_glow].color.b = 255;
    channels[pink_glow].blending = true;

    int white_chn = get_col_channel_index(CHANNEL_WHITE);
    channels[white_chn].color.r = 255;
    channels[white_chn].color.g = 255;
    channels[white_chn].color.b = 255;
    channels[white_chn].blending = true;
    
    int invis_glow = get_col_channel_index(CHANNEL_INVISIBLE_GLOW);
    channels[invis_glow].color.r = 255;
    channels[invis_glow].color.g = 255;
    channels[invis_glow].color.b = 255;
    channels[invis_glow].blending = true;

#ifdef __PSP__
    // white is already white, lighter is worked out per object (graphics.c)
    int v2_black = get_col_channel_index(CHANNEL_V2_BLACK);
    channels[v2_black].color.r = 0;
    channels[v2_black].color.g = 0;
    channels[v2_black].color.b = 0;
#endif
}

void handle_col_channel(int chan) {
    int channel = get_col_channel_index(chan);

    ColTriggerBuffer *buffer = &col_trigger_buffer[channel];

    if (buffer->active) {
        Color lerped_color;
        Color color_to_lerp = buffer->new_color;

        if (buffer->seconds > 0) {
            float multiplier = buffer->time_run / buffer->seconds;
            lerped_color = color_lerp(buffer->old_color, color_to_lerp, multiplier);
        } else {
            lerped_color = color_to_lerp;
        }

        channels[channel].color = lerped_color;

#ifdef __PSP__
        // the opacity too: the rest of the way, over the time that's left
        float step = game_state == STATE_GAME ? delta : DT;
        float left = buffer->seconds - buffer->time_run;
        int a = channels[channel].alpha;
        a += left > step ? (int)((buffer->new_alpha - a) * step / left) : buffer->new_alpha - a;
        channels[channel].alpha = a;
#endif

#ifdef __PSP__
        // the frame's time while playing (30 fps took twice as long), the
        // menus' fixed step else
        buffer->time_run += game_state == STATE_GAME ? delta : DT;
#else
        buffer->time_run += DT;
#endif

        if (buffer->time_run > buffer->seconds) {
            buffer->active = false;
            channels[channel].color = color_to_lerp;
#ifdef __PSP__
            channels[channel].alpha = buffer->new_alpha;
#endif
        }
    }
}

ColTriggerBuffer *get_buffer(int chan) {
    return &col_trigger_buffer[get_col_channel_index(chan)];
}

void handle_col_triggers() {
    for (int chan = 1; chan < COL_CHANNEL_NUM; chan++) {
        handle_col_channel(get_col_channel_from_index(chan));
    }
}

void upload_to_buffer(int obj, int channel) {
    if (channel == 0) channel = 1;
    int buffer_channel = get_col_channel_index(channel);

    ColTriggerBuffer *buffer = &col_trigger_buffer[buffer_channel];
    buffer->old_color = channels[buffer_channel].color;
    if (objects.p1_color[obj]) {
        buffer->new_color = get_p2_if_black(p1_color);
    } else if (objects.p2_color[obj]) {
        buffer->new_color = get_p1_if_black(p2_color);
    } else {
        buffer->new_color.r = objects.trig_colorR[obj];
        buffer->new_color.g = objects.trig_colorG[obj];
        buffer->new_color.b = objects.trig_colorB[obj];
    }

    if (channel < CHANNEL_BG) {
        channels[buffer_channel].blending = objects.blending[obj];
    }

#ifdef __PSP__
    // 2.0: the opacity, and copying another channel
    float t_opacity, t_h, t_s, t_v;
    int t_copied;
    bool t_s_add, t_v_add;
    buffer->new_alpha = 255;
    col_clear_copy(channel);
    if (trig2_color_info(obj, &t_opacity, &t_copied, &t_h, &t_s, &t_v, &t_s_add, &t_v_add)) {
        buffer->new_alpha = (u8)(CLAMP(t_opacity, 0.f, 1.f) * 255);
        if (t_copied > 0) {
            int src = v2_channel(t_copied);
            buffer->new_color = col_apply_hsv(channels[get_col_channel_index(src)].color, t_h, t_s, t_v, t_s_add, t_v_add);
            col_set_copy(channel, src, t_h, t_s, t_v, t_s_add, t_v_add);
        }
    }
#endif

    if (objects.trig_duration[obj] == 0) {
        Color color_to_lerp = buffer->new_color;

        buffer->active = false;
        channels[buffer_channel].color = color_to_lerp;
#ifdef __PSP__
        channels[buffer_channel].alpha = buffer->new_alpha;
#endif
        return;
    }
    
    buffer->seconds = objects.trig_duration[obj];
    buffer->time_run = 0;
    buffer->active = true;
}

void upload_color_to_buffer(int channel, u32 color, float seconds) {
    int buffer_channel = get_col_channel_index(channel);

    ColTriggerBuffer *buffer = &col_trigger_buffer[buffer_channel];
    buffer->old_color = channels[buffer_channel].color;
    buffer->new_color.r = GET_R(color);
    buffer->new_color.g = GET_G(color);
    buffer->new_color.b = GET_B(color);
    buffer->seconds = seconds;
    buffer->time_run = 0;
    buffer->active = true;
}

void run_trigger(int obj) {
    switch (objects.id[obj]) {
        case TRIGGER_FADE_NONE:
            current_fading_effect = FADE_NONE;
            break;
            
        case TRIGGER_FADE_UP:
            current_fading_effect = FADE_UP;
            break;
            
        case TRIGGER_FADE_DOWN:
            current_fading_effect = FADE_DOWN;
            break;
            
        case TRIGGER_FADE_RIGHT:
            current_fading_effect = FADE_RIGHT;
            break;
            
        case TRIGGER_FADE_LEFT:
            current_fading_effect = FADE_LEFT;
            break;
            
        case TRIGGER_FADE_SCALE_IN:
            current_fading_effect = FADE_SCALE_IN;
            break;
            
        case TRIGGER_FADE_SCALE_OUT:
            current_fading_effect = FADE_SCALE_OUT;
            break;
        
        case TRIGGER_FADE_INWARDS:
            current_fading_effect = FADE_INWARDS;
            break;

        case TRIGGER_FADE_OUTWARDS:
            current_fading_effect = FADE_OUTWARDS;
            break;
        
        case TRIGGER_FADE_LEFT_SEMICIRCLE:
            current_fading_effect = FADE_CIRCLE_LEFT;
            break;

        case TRIGGER_FADE_RIGHT_SEMICIRCLE:
            current_fading_effect = FADE_CIRCLE_RIGHT;
            break;

        case BG_TRIGGER:
            upload_to_buffer(obj, CHANNEL_BG);
            if (!objects.tintGround[obj]) break;
        
        case GROUND_TRIGGER:
            upload_to_buffer(obj, CHANNEL_GROUND);
            break;
                    
        case LINE_TRIGGER:
        case V2_0_LINE_TRIGGER: // gd converts 1.4 line trigger to 2.0 one for some reason
            upload_to_buffer(obj, CHANNEL_LINE);
            break;
        
        case OBJ_TRIGGER:
            upload_to_buffer(obj, CHANNEL_OBJ);
            upload_to_buffer(obj, CHANNEL_OBJ_BLENDING);
            break;
        
        case OBJ_2_TRIGGER:
            upload_to_buffer(obj, 1);
            break;
        
        case COL2_TRIGGER: // col 2
            upload_to_buffer(obj, 2);
            break;

        case COL3_TRIGGER: // col 3
            upload_to_buffer(obj, 3);
            break;
            
        case COL4_TRIGGER: // col 4
            upload_to_buffer(obj, 4);
            break;
            
        case THREEDL_TRIGGER: // 3DL
            upload_to_buffer(obj, CHANNEL_3DL);
            break;

        case 900: // the 2.0 grounds' second layer, a color trigger of its own
            upload_to_buffer(obj, CHANNEL_GROUND_2);
            break;

        case ENABLE_TRAIL:
            p1_trail = true;
            break;
        
        case DISABLE_TRAIL:
            p1_trail = false;
            break;

        case COL_TRIGGER: // 2.0 color trigger
#ifdef __PSP__
            upload_to_buffer(obj, v2_channel(objects.target_color_id[obj]));
#else
            upload_to_buffer(obj, objects.target_color_id[obj]);
#endif
            break;
        default:
#ifdef __PSP__
            // move, alpha, toggle, spawn, pulse (triggers_v2.c)
            if (trig2_run(obj)) break;
#endif
            return;
    }
#ifdef __PSP__
    // Level triggers are global (not per-player): using SET_ACTIVATED depended on
    // state.current_player (0 vs 1), so triggers near dual/single portals fired twice!
    objects.activated[obj] = 1;
#else
    SET_ACTIVATED(obj, true);
#endif
}

int compare_triggers(const void *a, const void *b) {
    int ta = *((int*) a);
    int tb = *((int*) b);
    
    float xa = objects.x[ta];
    float xb = objects.x[tb];

    if (xa != xb) {
        return xa - xb;
    }
    
    float ya = objects.y[ta];
    float yb = objects.y[tb];

    return yb - ya;
}

int triggers_buffer[TRIGGER_BUFFER_SIZE];
int trigger_count;

#ifdef __PSP__
float frame_p1_minx, frame_p1_maxx, frame_p1_miny, frame_p1_maxy;
float frame_p2_minx, frame_p2_maxx, frame_p2_miny, frame_p2_maxy;
bool frame_p1_swept, frame_p2_swept;
#endif

// run_trigger() only does something for these: the touch-triggered ones, the
// 2.0 triggers (trig_of), the 1.9 fades and the trail switches. Everything
// else (blocks, spikes, decoration) was buffered, sorted and dispatched every
// frame for nothing: in a dense level that is most of the level, every frame
static inline bool is_trigger_object(int obj) {
    if (objects.touch_triggered[obj]) return true;
#ifdef __PSP__
    if (trig2_is_trigger(obj)) return true;
#endif
    switch (objects.id[obj]) {
        case TRIGGER_FADE_NONE:
        case TRIGGER_FADE_UP:
        case TRIGGER_FADE_DOWN:
        case TRIGGER_FADE_RIGHT:
        case TRIGGER_FADE_LEFT:
        case TRIGGER_FADE_SCALE_IN:
        case TRIGGER_FADE_SCALE_OUT:
        case TRIGGER_FADE_INWARDS:
        case TRIGGER_FADE_OUTWARDS:
        case TRIGGER_FADE_LEFT_SEMICIRCLE:
        case TRIGGER_FADE_RIGHT_SEMICIRCLE:
        case ENABLE_TRAIL:
        case DISABLE_TRAIL:
        // the color triggers (the 2.0 build also marks them with trig_of)
        case BG_TRIGGER:
        case GROUND_TRIGGER:
        case LINE_TRIGGER:
        case V2_0_LINE_TRIGGER:
        case OBJ_TRIGGER:
        case OBJ_2_TRIGGER:
        case COL2_TRIGGER:
        case COL3_TRIGGER:
        case COL4_TRIGGER:
        case THREEDL_TRIGGER:
        case COL_TRIGGER:
        case 900:
            return true;
    }
    return false;
}

void handle_triggers() {
    trigger_count = 0;
    int cam_sx = (int)((state.player.x) / SECTION_SIZE);
    
    for (int sx = -1; sx <= 1; sx++) {
        for (int sy = -(400 / SECTION_SIZE); sy <= MAX_LEVEL_HEIGHT / SECTION_SIZE; sy++) {
            int sec_x = cam_sx + sx;
            int sec_y = sy;
            if (sec_x < 0) continue;

            Section *sec = get_section(sec_x, sec_y);
            for (int i = 0; i < sec->object_count; i++) {
                int obj = sec->objects[i];

                // the cheap test first: most of the level is not a trigger
                if (!is_trigger_object(obj)) continue;

#ifdef __PSP__
                // a group turned off has its triggers off too; some run
                // only when a spawn trigger starts them
                if (objects.toggled[obj] || trig2_spawn_only(obj)) continue;
#endif

#ifdef __PSP__
                if (!objects.activated[obj]) {
                    if (objects.touch_triggered[obj]) {
                        // +2px margin so a 30x30 touch trigger placed inside a solid block
                        // still triggers when the cube lands flush on top (y_bottom == y_top)
                        float tw = 30.f * OBJ_SCALE(obj) + 2.f;
                        float p1_minx = frame_p1_swept ? frame_p1_minx : state.player.x;
                        float p1_maxx = frame_p1_swept ? frame_p1_maxx : state.player.x;
                        float p1_miny = frame_p1_swept ? frame_p1_miny : state.player.y;
                        float p1_maxy = frame_p1_swept ? frame_p1_maxy : state.player.y;
                        float p1_cx = (p1_minx + p1_maxx) * 0.5f;
                        float p1_cy = (p1_miny + p1_maxy) * 0.5f;
                        float p1_w = state.player.width + (p1_maxx - p1_minx);
                        float p1_h = state.player.height + (p1_maxy - p1_miny);
                        bool hit_p1 = intersect(
                            p1_cx, p1_cy, p1_w, p1_h, 0,
                            objects.x[obj], objects.y[obj], tw, tw, objects.rotation[obj]
                        );
                        bool hit_p2 = false;
                        if (!hit_p1 && (state.dual || frame_p2_swept)) {
                            float p2_minx = frame_p2_swept ? frame_p2_minx : state.player2.x;
                            float p2_maxx = frame_p2_swept ? frame_p2_maxx : state.player2.x;
                            float p2_miny = frame_p2_swept ? frame_p2_miny : state.player2.y;
                            float p2_maxy = frame_p2_swept ? frame_p2_maxy : state.player2.y;
                            float p2_cx = (p2_minx + p2_maxx) * 0.5f;
                            float p2_cy = (p2_miny + p2_maxy) * 0.5f;
                            float p2_w = state.player2.width + (p2_maxx - p2_minx);
                            float p2_h = state.player2.height + (p2_maxy - p2_miny);
                            hit_p2 = intersect(
                                p2_cx, p2_cy, p2_w, p2_h, 0,
                                objects.x[obj], objects.y[obj], tw, tw, objects.rotation[obj]
                            );
                        }
                        if (hit_p1 || hit_p2) {
                            run_trigger(obj);
                        }
                    } else if (objects.x[obj] < state.player.x) {
                        if (trigger_count < TRIGGER_BUFFER_SIZE) {
                            triggers_buffer[trigger_count++] = obj;
                        }
                    }
                }
#else
                if (!GET_ACTIVATED(obj)) {
                    if (objects.touch_triggered[obj]) {
                        // Try p1
                        if (intersect(
                            state.player.x, state.player.y, state.player.width, state.player.height, 0, 
                            objects.x[obj], objects.y[obj], 30, 30, objects.rotation[obj]
                        )) {
                            run_trigger(obj);
                        } else
                        // Try now p2
                        if (intersect(
                            state.player2.x, state.player2.y, state.player2.width, state.player2.height, 0, 
                            objects.x[obj], objects.y[obj], 30, 30, objects.rotation[obj]
                        )) {
                            run_trigger(obj);
                        }
                    } else if (objects.x[obj] < state.player.x) {
                        if (trigger_count < TRIGGER_BUFFER_SIZE) {
                            triggers_buffer[trigger_count++] = obj;
                        }
                    }
                }
#endif
            }
        }
    }

    qsort(triggers_buffer, trigger_count, sizeof(int), compare_triggers);

    for (size_t i = 0; i < trigger_count; i++) {
        run_trigger(triggers_buffer[i]);
    }
}

// https://github.com/gd-programming/gd.docs/issues/87
void calculate_lbg() {
    ColorChannel channel = channels[get_col_channel_index(CHANNEL_BG)];
    float h,s,v;
    
    convertRGBtoHSV(channel.color.r, channel.color.g, channel.color.b, &h, &s, &v);

    s -= 0.20f;
    s = clampf(s, 0.f, 1.f);
    v += 0.20f;
    v = clampf(v, 0.f, 1.f);

    unsigned char r,g,b;

    convertHSVtoRGB(h, s, v, &r, &g, &b);

    int chan_lbg_nolerp = get_col_channel_index(CHANNEL_LBG_NOLERP);
    channels[chan_lbg_nolerp].color.r = r;
    channels[chan_lbg_nolerp].color.g = g;
    channels[chan_lbg_nolerp].color.b = b;
    channels[chan_lbg_nolerp].blending = true;

    float factor = (channel.color.r + channel.color.g + channel.color.b) / 150.f;

    if (factor < 1.f) {
        Color p1 = get_white_if_black(p1_color);
        r = r * factor + p1.r * (1 - factor);
        g = g * factor + p1.g * (1 - factor);
        b = b * factor + p1.b * (1 - factor);
    }

    // Set here lerped LBG
    int chan_lbg = get_col_channel_index(CHANNEL_LBG);
    channels[chan_lbg].color.r = r;
    channels[chan_lbg].color.g = g;
    channels[chan_lbg].color.b = b;
    channels[chan_lbg].blending = true;
}

#ifdef __PSP__
CopyLink copy_links[MAX_COPY_LINKS];
int copy_link_count;

// the normal channels a level uses are 1 up to this (not included)
static int col_used_end = COL_4 + 1;

void col_reset_used(void) {
    col_used_end = COL_4 + 1;
}

void col_note_used(int ch) {
    if (ch > 0 && ch < CHANNEL_NORMAL_END && ch + 1 > col_used_end) col_used_end = ch + 1;
}

// a checkpoint's channels: the used normal ones and the special ones
typedef struct {
    int n;
    // n normal, then the special ones: channels, then their buffers
} ColSnapHead;

#define COL_SPECIAL_COUNT (COL_CHANNEL_NUM - CHANNEL_NORMAL_END)

void *col_snapshot_save(void *old) {
    int n = col_used_end;
    int total = n + COL_SPECIAL_COUNT;
    ColSnapHead *h = realloc(old, sizeof(ColSnapHead) + total * (sizeof(ColorChannel) + sizeof(ColTriggerBuffer)));
    if (!h) {
        free(old);
        return NULL;
    }
    h->n = n;
    ColorChannel *c = (ColorChannel *)(h + 1);
    ColTriggerBuffer *b = (ColTriggerBuffer *)(c + total);
    memcpy(c, channels, sizeof(ColorChannel) * n);
    memcpy(c + n, channels + CHANNEL_NORMAL_END, sizeof(ColorChannel) * COL_SPECIAL_COUNT);
    memcpy(b, col_trigger_buffer, sizeof(ColTriggerBuffer) * n);
    memcpy(b + n, col_trigger_buffer + CHANNEL_NORMAL_END, sizeof(ColTriggerBuffer) * COL_SPECIAL_COUNT);
    return h;
}

void col_snapshot_restore(const void *snap) {
    if (!snap) return;
    const ColSnapHead *h = snap;
    int n = h->n;
    int total = n + COL_SPECIAL_COUNT;
    const ColorChannel *c = (const ColorChannel *)(h + 1);
    const ColTriggerBuffer *b = (const ColTriggerBuffer *)(c + total);
    memcpy(channels, c, sizeof(ColorChannel) * n);
    memcpy(channels + CHANNEL_NORMAL_END, c + n, sizeof(ColorChannel) * COL_SPECIAL_COUNT);
    memcpy(col_trigger_buffer, b, sizeof(ColTriggerBuffer) * n);
    memcpy(col_trigger_buffer + CHANNEL_NORMAL_END, b + n, sizeof(ColTriggerBuffer) * COL_SPECIAL_COUNT);
}

// hue in degrees, like GD's
// col_apply_hsv is a pure function and runs for most sprites every frame
// (RGB->HSV->RGB in floats): a small direct-mapped memo of the last results
typedef struct { uint32_t rgb; float h, s, v; uint8_t flags; uint8_t valid; Color out; } HsvMemo;
static HsvMemo hsv_memo[128];

Color col_apply_hsv(Color c, float hue, float sat, float val, bool s_add, bool v_add) {
    uint32_t rgb = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
    uint32_t hb, sb, vb;
    memcpy(&hb, &hue, 4); memcpy(&sb, &sat, 4); memcpy(&vb, &val, 4);
    uint8_t fl = (s_add ? 1 : 0) | (v_add ? 2 : 0);
    uint32_t hash = (rgb * 2654435761u) ^ (hb * 40503u) ^ (sb * 2246822519u) ^ (vb * 3266489917u) ^ fl;
    HsvMemo *m = &hsv_memo[(hash >> 7) & 127];
    if (m->valid && m->rgb == rgb && m->flags == fl && m->h == hue && m->s == sat && m->v == val)
        return m->out;
    float h, s, v;
    convertRGBtoHSV(c.r, c.g, c.b, &h, &s, &v);
    h += hue; // degrees, both
    while (h < 0) h += 360;
    while (h >= 360) h -= 360;
    s = s_add ? s + sat : s * sat;
    v = v_add ? v + val : v * val;
    s = clampf(s, 0.f, 1.f);
    v = clampf(v, 0.f, 1.f);
    Color out;
    convertHSVtoRGB(h, s, v, &out.r, &out.g, &out.b);
    m->rgb = rgb; m->h = hue; m->s = sat; m->v = val; m->flags = fl; m->valid = 1; m->out = out;
    return out;
}

void col_clear_copy(int ch) {
    for (int i = 0; i < copy_link_count; i++) {
        if (copy_links[i].ch == ch) {
            copy_links[i] = copy_links[--copy_link_count];
            return;
        }
    }
}

void col_set_copy(int ch, int src, float h, float s, float v, bool s_add, bool v_add) {
    col_clear_copy(ch);
    col_note_used(ch);
    col_note_used(src);
    if (src == ch || copy_link_count >= MAX_COPY_LINKS) return;
    copy_links[copy_link_count++] = (CopyLink){ ch, src, s_add, v_add, h, s, v };
}

// every frame: copies follow their source (twice, for copies of copies),
// but not while a color trigger is fading the channel
void col_apply_copies(void) {
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < copy_link_count; i++) {
            const CopyLink *l = &copy_links[i];
            int idx = get_col_channel_index(l->ch);
            if (col_trigger_buffer[idx].active) continue;
            Color src = channels[get_col_channel_index(l->src)].color;
            channels[idx].color = col_apply_hsv(src, l->h, l->s, l->v, l->s_add, l->v_add);
        }
    }
}
#endif