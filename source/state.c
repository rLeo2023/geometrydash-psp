#include "state.h"
#include <string.h>
#include "main.h"
#include "math_helpers.h"
#include "player/slope.h"
#include "mp3_player.h"
#include "player/collision.h"
#include "particles/circles.h"
#include "particles/particles.h"
#include "menus/settings.h"
#include "menus/icon_kit.h"
#include "practice.h"
#include "utils/json_config.h"
#include "level/main_levels.h"
#include "level_loading.h"
#include "menus/level_select.h"
#include "save/saving.h"

#include "new_best.h"
#include "endwall.h"

#define FIRST_ATTEMPT_CAMERA_OFFSET 15

GameState state;

bool level_has_unverified_coins(void) {
    // the port's custom levels are .gmd files: never rated by the servers.
    // The Extras ones are GD's own, and they keep their gold coins and stars;
    // the map packs are GD's own too (a download), so theirs are verified.
    // Online levels with verified coins (key 38 == 1) are also verified.
#ifdef __PSP__
    if (state.verified_coins) return false;
#endif
    return state.custom_level && !state.extras_level && !state.mappack_level;
}

unsigned int noclip_total_steps = 0;
unsigned int noclip_unsafe_steps = 0;
bool noclip_would_die = false;

void run_camera() {
    Player *player = &state.player;
    state.old_camera_x = state.camera_x;
    state.old_camera_y = state.camera_y;

    float playable_height = state.ceiling_y - state.ground_y;
    float calc_height = 0;

    if (player->gamemode != GAMEMODE_PLAYER || state.dual
#ifdef __PSP__
        || player->spider
#endif
    ) {
        calc_height = (SCREEN_HEIGHT_AREA - playable_height) / 2;
    }
    state.ground_y_gfx = ease_out(state.ground_y_gfx, calc_height, 0.02f);

    if (level_info.wall_y == 0) {
        if (state.camera_x + SCREEN_WIDTH_AREA >= level_info.wall_x - (4.5f * 30.f)) {
            level_info.wall_y = MAX(state.camera_y_middle, 60 + ((SCREEN_HEIGHT_AREA / 2) - LEVEL_Y_OFFSET));
        }
    }

    float camera_x_right = state.camera_x + SCREEN_WIDTH_AREA;

    // Cap at camera_x
    if (level_info.wall_y > 0 && (camera_x_right >= level_info.wall_x - CAMERA_X_WALL_OFFSET)) {
        if (state.camera_wall_timer == 0) {
            state.background_wall_initial_x = state.background_x;
            state.ground_wall_initial_x = state.ground_x;
        }
        state.background_x = easeValue(EASE_IN_OUT, state.background_wall_initial_x, state.background_wall_initial_x + CAMERA_X_WALL_OFFSET * state.mirror_speed_factor, state.camera_wall_timer, 1.f, 2.0f);            
        state.ground_x = easeValue(EASE_IN_OUT, state.ground_wall_initial_x, state.ground_wall_initial_x + CAMERA_X_WALL_OFFSET * state.mirror_speed_factor, state.camera_wall_timer, 1.f, 2.0f);            
    }

    if (level_info.wall_y > 0 && (camera_x_right >= level_info.wall_x - CAMERA_X_WALL_OFFSET)) {
        if (state.camera_wall_timer == 0) {
            state.camera_wall_initial_y = state.camera_y;
        }

        float final_camera_x_wall = level_info.wall_x - (SCREEN_WIDTH_AREA);
        float final_camera_y_wall = level_info.wall_y - ((SCREEN_HEIGHT_AREA / 2) - LEVEL_Y_OFFSET);   

        state.camera_x = easeValue(EASE_IN_OUT, final_camera_x_wall - CAMERA_X_WALL_OFFSET, final_camera_x_wall, state.camera_wall_timer, CAMERA_WALL_ANIM_DURATION, 2.0f);
        state.camera_y = easeValue(EASE_IN_OUT, state.camera_wall_initial_y, final_camera_y_wall, state.camera_wall_timer, CAMERA_WALL_ANIM_DURATION, 2.0f);
        state.camera_wall_timer += STEPS_DT;
        state.shake_cam_x = state.camera_x;
        state.shake_cam_y = state.camera_y;
        if (state.completion_shake) {
            state.camera_x = final_camera_x_wall + 3.f * random_float(-1, 1);
            state.camera_y = final_camera_y_wall + 3.f * random_float(-1, 1);
        }
    } else { 
        float cam_y = state.camera_y;

        float target_y = cam_y;

        if (player->gamemode == GAMEMODE_PLAYER && !state.dual
#ifdef __PSP__
            && !player->spider
#endif
        ) {
            float player_y = player->y;

            float upside_down_offset = (player->upside_down ? -30.f : 0);

            if (player_y > cam_y + 140.f + upside_down_offset) { // Top margin
                target_y = player_y - (140.f + upside_down_offset);
            } else if (player_y < cam_y + 30.f + upside_down_offset) { // Bottom margin
                target_y = player_y - (30.f + upside_down_offset);
            }
        } else {
            target_y = state.camera_intended_y;
        }
            
        if (target_y < 0) {
            target_y = 0;
        }
        
        cam_y += (target_y - cam_y) / (10 / 0.25f);
        
        if (cam_y < 0) {
            cam_y = 0;
        }
        
        if (cam_y > MAX_LEVEL_HEIGHT - SCREEN_HEIGHT_AREA) {
            cam_y = MAX_LEVEL_HEIGHT - SCREEN_HEIGHT_AREA;
        }

        state.camera_y = cam_y;

        state.camera_x = player->x - 125.0f/SCALE;
        
        if (state.current_data.attempts == 1) {
            if (state.camera_x < FIRST_ATTEMPT_CAMERA_OFFSET) {
                state.camera_x = FIRST_ATTEMPT_CAMERA_OFFSET;
            }
        }

        if (state.current_data.attempts > 1 || player->x - 125.0f/SCALE >= FIRST_ATTEMPT_CAMERA_OFFSET) {
            state.ground_x += player->vel_x * STEPS_DT * state.mirror_speed_factor;
            state.background_x += player->vel_x * STEPS_DT * state.mirror_speed_factor;
        }
    }
    
    state.camera_x_middle = state.camera_x + (SCREEN_WIDTH_AREA / 2);
    state.camera_y_middle = state.camera_y + (SCREEN_HEIGHT_AREA / 2) - LEVEL_Y_OFFSET;
}

void set_hitbox_size(Player *player, int gamemode) {
    float scale = (player->mini) ? 0.6f : 1.f;
#ifdef __PSP__
    // the 2.1 spider is a 27-unit hitbox (its own gamemode in gd3ds-2.1), not
    // the cube's 30: it is the cube here, so this is keyed off player->spider
    if (player->spider && gamemode == GAMEMODE_PLAYER) {
        player->height = 27 * scale;
        player->width = 27 * scale;
        player->internal_hitbox.width = 9;
        player->internal_hitbox.height = 9;
        return;
    }
#endif
    if (gamemode != GAMEMODE_DART) {
        player->height = 30 * scale;
        player->width = 30 * scale;
        
        player->internal_hitbox.width = 9;
        player->internal_hitbox.height = 9;
    } else {
        player->height = 10 * scale;
        player->width = 10 * scale;

        player->internal_hitbox.width = 3;
        player->internal_hitbox.height = 3;
    }
}

void set_intended_ceiling() {
    float mid_point = (state.ground_y + state.ceiling_y) / 2;
    state.camera_intended_y = mid_point - ((SCREEN_HEIGHT_AREA / 2) - LEVEL_Y_OFFSET);
}

void set_gamemode(Player *player, int gamemode) {
    player->gamemode = gamemode;
#ifdef __PSP__
    player->robot = false; // the robot/spider portal sets it again after this
    player->spider = false;
    player->robot_fire_visible = false;
    player->robot_fire_out = false;
    player->robot_fire_timer = 0.f;
    player->robot_fire_scale = 0.f;
    player->robot_fire_exit_scale = 0.f;
#endif
    set_hitbox_size(player, gamemode);
}

void set_mini(Player *player, bool mini) {
    player->mini = mini;
    set_hitbox_size(player, player->gamemode);
}

void update_attempt_text_pos() {
    // Set attempt text positions
    if (state.current_data.attempts == 1) {
        state.attempt_text_pos.x = SCREEN_WIDTH_AREA / 2;
    } else {
        state.attempt_text_pos.x = state.player.x + (5 * 30);
    }

    state.attempt_text_pos.y = state.camera_y + (5 * 30);
}

void clear_snap_data(Player *player) {
    player->snap_data.snapped_obj = -1;
    player->snap_data.player_frame = 0;
    player->snap_data.player_snap_diff = 0;
    player->snap_data.object_id = -1;
}

void init_player(Player *player) {
    memset(player, 0, sizeof(Player));
    
    set_gamemode(player, level_info.initial_gamemode);
#ifdef __PSP__
    player->robot = level_info.initial_robot;
    player->spider = level_info.initial_spider;
    player->spider_anim = 0;
    player->spider_anim_t = 0;
    player->spider_scale_active = false;
    player->spider_scale_timer = 0;
    player->flash_active = false;
    player->flash_timer = 0;
    player->flash_duration = 0;
    player->flash_delay = 0;
    player->dashing = false;
    player->dash_angle = 0;
    player->dash_slope = 0;
    player->dash_fire_timer = 0;
    player->last_orb_pressed = -1;
    player->allow_dart_slide = false;
    player->allow_head_hit = false;
    player->holding_jump_cancelled = false;
#endif
    set_mini(player, level_info.initial_mini);

    player->player_icons.cube = selected_cube;
    player->player_icons.ship = selected_ship;
    player->player_icons.ball = selected_ball;
    player->player_icons.ufo  = selected_ufo;
    player->player_icons.wave = selected_wave;
    player->player_icons.glow = player_glow_enabled;

    player->player_icons.p1_color = p1_color;
    player->player_icons.p2_color = p2_color;
    player->player_icons.glow_color = glow_color;
    
    player->cutscene_timer = 0;
    player->x = 0;
    player->y = player->height / 2;
    player->vel_x = player_speeds[state.speed];  
    player->vel_y = 0;
    player->new_vel_y = __FLT_MAX__;
    player->frame = 0;

    player->on_ground = true;
    player->on_ceiling = false;
    player->inverse_rotation = false;
    player->upside_down = level_info.initial_upsidedown;
    player->timeElapsed = 0.f;

    player->internal_hitbox.height = 9;
    player->internal_hitbox.width = 9;

    player->cutscene_initial_player_x = 0;
    player->cutscene_initial_player_y = 0;

    clear_slope_data(player);
    clear_snap_data(player);
}

void init_state() {
    state.current_player = 0;

    state.camera_x = 0;

    state.camera_wall_timer = 0;
    state.camera_wall_initial_y = 0;

    state.mirroring = false;
    state.original_mirror_factor = 0.f;
    state.intended_mirror_factor = 0.f;
    state.mirror_factor = 0.f;
    state.mirror_speed_factor = 1.f;
    state.mirror_mult = 1;

    state.hitbox_enabled_when_dead = false;
    state.death_timer = 0.f;

    state.dual = false;
    state.dead = false;
    state.mirror_mult = 1;
    state.speed = level_info.initial_speed;
    state.ground_y = 0;
    state.ceiling_y = 999999;
    
    level_info.wall_y = 0;

    state.end_wall_anim_playing = false;
    
    state.p1_trail_pos[0] = 0;
    state.p1_trail_pos[1] = 0;

    state.current_data.attempts++;
    state.current_data.coin1 = false;
    state.current_data.coin2 = false;
    state.current_data.coin3 = false;

    in_level_complete = false;

    cheated = false;
    for (int i = 0; i < CHEAT_COUNT; i++) {
        cheats_used[i] = false;
    }

    init_shake();
}

void init_level_bounds() {
    switch (level_info.initial_gamemode) {
        case GAMEMODE_SHIP:
        case GAMEMODE_BIRD:
        case GAMEMODE_DART:
            state.ceiling_y = state.ground_y + 300;
            set_intended_ceiling();
            break;
        case GAMEMODE_PLAYER_BALL:
            state.ceiling_y = state.ground_y + 240;
            set_intended_ceiling();
            break;
        case GAMEMODE_PLAYER:
            state.camera_intended_y = 0;
    }
    
    if (level_info.initial_dual) {
        state.dual = true;
        state.dual_portal_y = 0.f;
        setup_dual();
        set_dual_bounds();
    }
    run_camera();

    // Set camera vertical pos
    state.camera_y = state.camera_intended_y;
    state.camera_y_middle = state.camera_y + ((SCREEN_HEIGHT_AREA / 2) - LEVEL_Y_OFFSET);

    float playable_height = state.ceiling_y - state.ground_y;
    float calc_height = 0;

    if (state.player.gamemode != GAMEMODE_PLAYER || state.dual
#ifdef __PSP__
        || state.player.spider
#endif
    ) {
        calc_height = (SCREEN_HEIGHT_AREA - playable_height) / 2;
    }
    
    state.ground_y_gfx = calc_height; 

    update_attempt_text_pos();
}

void first_load_init_variables() {
    memset(&state.current_data, 0, sizeof(StateLevelData));
    
    level_info.wall_x = roundf(level_info.last_obj_x / 30) * 30;
    level_info.wall_y = 0;

    state.background_x = 0;
    state.ground_x = 0;
    
    state.camera_x = 0;
    state.camera_y = 0;
    current_fading_effect = FADE_NONE;

    slow_speed_particles_timer = 0;
    normal_speed_particles_timer = 0;
    fast_speed_particles_timer = 0;
    faster_speed_particles_timer = 0;
    fastest_speed_particles_timer = 0;

    clear_new_best_popup();
    init_variables();
    
    LevelData *level_data_sel = (state.custom_level ? &level_data : &main_level_data[curr_level_id]);
    state.current_data.time_start = svcGetSystemTick() / (CPU_TICKS_PER_MSEC * 1000);
    state.current_data.max_normal = level_data_sel->normal_progress;
    state.current_data.max_practice = level_data_sel->practice_progress;
}

void init_wave_trails() {
    C2D_Image img = C2D_SpriteSheetGetImage(trailSheet, 0);
    Color used_p1 = (settingsState.switchWaveTrailColor ? p1_color : p2_color);
    Color used_p2 = (settingsState.switchWaveTrailColor ? p2_color : p1_color);
    
    MotionTrail_Init(&wave_trail_p1, 0, 3.f, true, 10.0f, true, (used_p1.r | used_p1.g | used_p1.b && !settingsState.solidWaveTrail), false, used_p1, img);
    MotionTrail_Init(&wave_trail_p2, 1, 3.f, true, 10.0f, true, (used_p2.r | used_p2.g | used_p2.b && !settingsState.solidWaveTrail), false, used_p2, img);
}

void init_trails(int trail) {
    const MotionTrailConfig *config = &trail_properties[trail];

    C2D_Image img = C2D_SpriteSheetGetImage(trailSheet, trail);

    Color used_p1 = (settingsState.switchTrailColor ? p1_color : p2_color);
    Color used_p2 = (settingsState.switchTrailColor ? p2_color : p1_color);

    if (!config->colored) {
        used_p1 = white;
        used_p2 = white;
    }

    C3D_TexSetFilter(img.tex, GPU_LINEAR, GPU_LINEAR);
    MotionTrail_Init(&trail_p1, 0, config->fade, config->always_on, config->width, false, config->blending, config->stationary, used_p1, img);
    MotionTrail_Init(&trail_p2, 1, config->fade, config->always_on, config->width, false, config->blending, config->stationary, used_p2, img);

    MotionTrail_StopStroke(&trail_p1);
    MotionTrail_StopStroke(&trail_p2);
}

void init_variables() {
    level_frame = 0;

    noclip_total_steps = 0;
    noclip_unsafe_steps = 0;
    noclip_would_die = false;

    init_trails(selected_trail);
    init_wave_trails();

    clear_use_effects(get_use_effect_array_ptr(GFX_TOP));

    current_fading_effect = FADE_NONE;
    level_info.completing = false;

    init_player(&state.player);
    init_player(&state.player2);

    init_state();

    init_level_bounds();

    clear_level_complete_popup();

    p1_trail = false;

    clear_bg_flash();
    if (game_state == STATE_GAME && state.current_data.attempts != 1) start_respawn_effect();
}

void handle_death(Player *player, bool pause_song) {
    play_sfx(&explode_sound, 1);
    if (song_loaded && pause_song) {
        if (!state.practice_mode) {
            pause_playback_mp3();
            seek_mp3(level_info.song_offset);
        } else if (settingsState.practiceMusicSync) {
            pause_playback_mp3();
        }
    }

    // Spawn death particles
    UseEffect *effect = add_use_effect(player->x, player->y, USE_EFFECT_OBJ_NOTHING, &death_effect, get_use_effect_array_ptr(GFX_TOP));
    if (effect) {
        Color color_not_white = get_white_if_black((state.current_player == 1 ? p2_color : p1_color));

        effect->def.colorR = color_not_white.r / 255.f;
        effect->def.colorG = color_not_white.g / 255.f;
        effect->def.colorB = color_not_white.b / 255.f;

        effect->def.end_rad *= (player->mini ? 0.6 : 1.0f);
        effect->def.start_rad *= (player->mini ? 0.6 : 1.0f);
    }

    explosion_particles[state.current_player].emitterX = player->x;
    explosion_particles[state.current_player].emitterY = player->y;
    explosion_particles[state.current_player].scale = (player->mini ? 0.6 : 1.0f);
    spawnMultipleParticles(&explosion_particles[state.current_player], 90);
    
    if (settingsState.hitboxesOnDeath) {
        state.hitbox_enabled_when_dead = true;
    }
}

// Size portal flashing

void start_bg_flash() {
    BGFlashData *data = &state.flash_data;
    data->flashing = true;
    data->timer = FLASH_TIME_1;
    data->state = FLASH_FIRST_LIGHT;
    data->use_lbg = true;
}

void handle_bg_flash() {
    BGFlashData *data = &state.flash_data;
    if (!data->flashing) return;

    // Run flashing state
    switch (data->state) {
        case FLASH_NONE:
            break;
        
        case FLASH_FIRST_LIGHT:
            data->timer -= STEPS_DT;
            if (data->timer <= 0) {
                data->state = FLASH_UNLIGHTED;
                data->timer = FLASH_TIME_2;
                data->use_lbg = false;
            }
            break;
        case FLASH_UNLIGHTED:
            data->timer -= STEPS_DT;
            if (data->timer <= 0) {
                data->state = FLASH_SECOND_LIGHT;
                data->timer = FLASH_TIME_2;
                data->use_lbg = true;
            }
            break;
        case FLASH_SECOND_LIGHT:
            data->timer -= STEPS_DT;
            if (data->timer <= 0) {
                // End flash
                data->state = FLASH_NONE;
                data->timer = 0;
                data->use_lbg = false;
                data->flashing = false;
            }
            break;
    }
}

void clear_bg_flash() {
    state.flash_data.flashing = false;
    state.flash_data.use_lbg = false;
}

#ifdef __PSP__
// GD's official songs after the main levels' (2.0 and later): the mp3s come
// from the player's own GD (Makefile.psp copies them when it has its files)
// (Geometrical Dominator, 18, and Deadlocked, 19, are main levels now)
static const char *extra_official_songs[] = {
    "romfs:/songs/Fingerdash.mp3",           // 20
    "romfs:/songs/Dash.mp3",                 // 21
};

const char *official_song_name(int id) {
    static const char *names[] = { "Fingerdash", "Dash" };
    if (id >= 0 && id < MAIN_LEVELS_NUM) return main_levels[id].level_name;
    id -= MAIN_LEVELS_NUM;
    if (id >= 0 && id < (int)ARRAY_LEN(names)) return names[id];
    return NULL;
}

// a level's official song by its number; out of range read past the main
// levels' table (a crash), now Stereo Madness's
static char *official_song_path(int id) {
    if (id >= 0 && id < MAIN_LEVELS_NUM) return main_levels[id].song_path;
    id -= MAIN_LEVELS_NUM;
    if (id >= 0 && id < (int)ARRAY_LEN(extra_official_songs)) return (char *)extra_official_songs[id];
    return main_levels[0].song_path;
}
#endif

void play_level_song(float seek) {
#ifdef __PSP__
    if (state.extras_level && state.extras_song_path[0]) {
        song_loaded = play_mp3(state.extras_song_path, false, seek);
        return;
    }
#endif
    if (level_info.custom_song_id > 0) {
        size_t sz = 0;
        void *buf = load_user_song(level_info.custom_song_id, &sz);
        if (buf) {
            song_loaded = play_mp3_buf(buf, sz, false, seek);
        } else {
            song_loaded = false;
        }
    } else {
        if (state.custom_level) {
#ifdef __PSP__
            song_loaded = play_mp3(official_song_path(level_info.song_id), false, seek);
#else
            song_loaded = play_mp3(main_levels[level_info.song_id].song_path, false, seek);
#endif
        } else {
            song_loaded = play_mp3(main_levels[curr_level_id].song_path, false, seek);
        }
    }
}

void play_practice_song() {
    play_mp3("romfs:/songs/StayInsideMe.mp3", true, 0);
}

// Respawn effect

void start_respawn_effect() {
    RespawnEffectData *data = &state.respawn_effect_data;
    data->active = true;
    data->timer = RESPAWN_EFFECT_DURATION;
    data->state = RESPAWN_EFFECT_HIDE_PLAYER;
    data->remaining = RESPAWN_EFFECT_REPEAT;
    data->hide_player = true;
}

void handle_respawn_effect() {
    RespawnEffectData *data = &state.respawn_effect_data;
    if (!data->active) return;

    // Run respawn state
    switch (data->state) {
        case RESPAWN_EFFECT_NONE:
            break;
        
        case RESPAWN_EFFECT_HIDE_PLAYER:
            // First frame
            if (data->timer == RESPAWN_EFFECT_DURATION) {
                UseEffect *effect_p1 = add_use_effect(state.player.x, state.player.y, USE_EFFECT_OBJ_P1, &respawn_effect, get_use_effect_array_ptr(GFX_TOP));
                if (effect_p1) {
                    Color color_not_white = get_white_if_black(p1_color);

                    effect_p1->def.colorR = color_not_white.r / 255.f;
                    effect_p1->def.colorG = color_not_white.g / 255.f;
                    effect_p1->def.colorB = color_not_white.b / 255.f;
                }

                if (state.dual) {
                    UseEffect *effect_p2 = add_use_effect(state.player2.x, state.player2.y, USE_EFFECT_OBJ_P2, &respawn_effect, get_use_effect_array_ptr(GFX_TOP));
                    if (effect_p2) {
                        Color color_not_white = get_white_if_black(p2_color);

                        effect_p2->def.colorR = color_not_white.r / 255.f;
                        effect_p2->def.colorG = color_not_white.g / 255.f;
                        effect_p2->def.colorB = color_not_white.b / 255.f;
                    }
                }
            }

            data->timer -= STEPS_DT;
            if (data->timer <= 0) {
                data->state = RESPAWN_EFFECT_SHOW_PLAYER;
                data->timer = RESPAWN_EFFECT_DURATION;
                data->hide_player = false;
            }
            break;
        case RESPAWN_EFFECT_SHOW_PLAYER:
            data->timer -= STEPS_DT;
            if (data->timer <= 0) {
                data->hide_player = true;
                if (--data->remaining == 0) {
                    data->timer = 0;
                    data->state = RESPAWN_EFFECT_NONE;
                    data->active = false;
                    break;
                }
                
                data->timer = RESPAWN_EFFECT_DURATION;
                data->state = RESPAWN_EFFECT_HIDE_PLAYER;
            }
            break;
    }
}

void clear_respawn_effect() {
    state.respawn_effect_data.active = false;
    state.respawn_effect_data.hide_player = false;
}

bool is_coin_collected(int obj) {
    if (objects.id[obj] != SECRET_COIN) return false;

    LevelData *data = state.custom_level ? &level_data : &main_level_data[curr_level_id];

    switch (objects.coin_id[obj]) {
        case 0:
            if (data->coin1)
                return true;
            break;
        case 1:
            if (data->coin2)
                return true;
            break;
        case 2:
            if (data->coin3)
                return true;
            break;
    }

    return false;
}

void kill_player(DeathReason reason) {
    state.dead = true;
    state.death_reason = reason;
}
void init_shake() {
    state.shake_active = false;
    state.shake_timer = 0.f;
    state.shake_strength = 0.f;
    state.shake_cam_x = 0.f;
    state.shake_cam_y = 0.f;
}

void start_shake(float duration, float strength) {
    state.shake_timer = duration;
    state.shake_strength = strength;
    state.shake_active = true;
}

void handle_shake(float delta) {
    if (!state.shake_active) return;
    state.camera_x = state.shake_cam_x + state.shake_strength * random_float(-1.f, 1.f);
    state.camera_y = state.shake_cam_y + state.shake_strength * random_float(-1.f, 1.f);
    state.shake_timer -= delta;
    if (state.shake_timer < 0.f) {
        state.shake_active = false;
        state.camera_x = state.shake_cam_x;
        state.camera_y = state.shake_cam_y;
    }
}
