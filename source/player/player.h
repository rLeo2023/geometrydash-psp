#pragma once

#include <stdbool.h>
#include "level_loading.h"
#include "icons.h"
#include "particles/particles.h"

#include "trail.h"

extern int frame_skipped;

#define STEPS_HZ 240
#define STEPS_DT ((1.f + frame_skipped) / STEPS_HZ) // 1/240 seconds per physics step
#define STEPS_DT_UNMOD (1.f / STEPS_HZ) // 1/240 seconds per physics step

#ifdef __PSP__
// a copy every 1/40 s that lives 0.35 s: fourteen copies, a bit shorter than
// GD's (0.45 s looked long on the PSP screen); it was 0.16 s before
#define P1_TRAIL_LENGTH 20
#define P1_TRAIL_DURATION 0.35f
#else
#define P1_TRAIL_LENGTH 10
#define P1_TRAIL_DURATION 0.45f
#endif
#define P1_TRAIL_END_SCALE 0.8f

#define BURST_PARTICLES_DURATION 0.10f

#define DRAG_PARTICLES_FLOOR_DURATION 0.1f

#define BALL_SLOW_ROTATION 0.7f

#define MAX_ACTIONS 64

#define END_ANIMATION_TIME 1.f
#define END_ANIMATION_X_START (10.f * 30.f)

typedef struct {
    int slope_id;
    float elapsed;
    bool snapDown;
} SlopeData;

typedef struct {
    int object_id;
    int player_frame;
    float player_snap_diff;
    int snapped_obj;
} SnapData;

typedef struct {
    float width;
    float height;
} InternalHitbox;

typedef struct {
    int gamemode;
    float x;
    float y;
    float rot;

    float scale;
    float delta_scale;

    float opacity;

    float life;

    bool upside_down;
    bool active;
#ifdef __PSP__
    bool robot;         // a copy of the robot, posed as it was
    u8 robot_anim;
    float robot_anim_t;
    bool spider;        // 2.1 spider cube-variant, posed as it was
    u8 spider_anim;
    float spider_anim_t;
#endif
} P1Trail;

typedef struct {
    int cube;
    int ship;
    int ball;
    int ufo;
    int wave;

    Color p1_color;
    Color p2_color;
    Color glow_color;

    bool glow;
} IconsDrawing;

typedef struct {
    float x;
    float y;
    
    float vel_x;
    float vel_y;

    float new_vel_y;

    float delta_y;
    
    float gravity;

    float rotation;
    float cube_target_rotation;

    int consecutive_jumps;
    
    float width;
    float height;

    InternalHitbox internal_hitbox;

    int gamemode;

#ifdef __PSP__
    // 2.0 robot / 2.1 spider: cube (GAMEMODE_PLAYER) variants
    bool robot;
    float robot_boost; // seconds of held jump left
    u8 robot_anim;     // ROBOT_ANIM_*, drawn by spawn_robot_at
    float robot_anim_t;
    bool robot_fire_visible;
    bool robot_fire_out;
    float robot_fire_timer;
    float robot_fire_scale;
    float robot_fire_exit_scale;
    bool spider;
    u8 spider_anim;    // SPIDER_ANIM_*, drawn by spawn_spider_at
    float spider_anim_t;
    bool spider_scale_active; // brief scale-up on teleport (2.1)
    float spider_scale_timer;
    // white flash over the icon (2.1's playerFlash): spider dashes, dash orbs
    bool flash_active;
    float flash_timer;
    float flash_duration;
    float flash_delay;
    // 2.1 dash orbs (green/orange/gravity): the player travels along a fixed
    // angle until the jump is released or it lands
    bool dashing;
    float dash_angle;
    float dash_slope;
    float dash_fire_timer;
    int last_orb_pressed;
    // the 2.1 modifier blocks (invisible)
    bool allow_dart_slide;   // D_MODIFIERBLOCK: the wave can rest on blocks
    bool allow_head_hit;     // H_MODIFIERBLOCK: the cube can hit its head
    float touch_d, touch_h;  // seconds left (survives object check ordering, wiiu-style)
    bool holding_jump_cancelled; // J/S: a held jump stops working this frame
    bool velocity_uncapped;  // GD 2.1: red/black orbs & red pads bypass ship/ufo vel cap
    float platform_velocity;
    float last_platform_velocity;
    int collided_block;
    float carry_vy;          // Wii U: upward speed of moving block carrying the player
#endif

    int rotation_direction;

    bool on_ground;
    bool on_ceiling;
    bool mini;
    bool upside_down;
    bool touching_slope;
    bool inverse_rotation;
    bool snap_rotation;
    
    int potentialSlope_id;

    bool left_ground;

    float ball_rotation_speed;

    float cutscene_timer;

    int buffering_state;

    float time_since_ground;

    float ceiling_inv_time;

    float timeElapsed;

    int gravObj_id;

    float burst_particle_timer;

    float cutscene_initial_player_x;
    float cutscene_initial_player_y;

    int slope_slide_coyote_time;

    int frame;

    SlopeData coyote_slope;
    SlopeData slope_data;

    SnapData snap_data;

    bool velocity_override;

    bool jumped;
    bool landed_from_jump;

    float coyote_frames;

    IconsDrawing player_icons;
} Player;

typedef struct {
    void (*func)(Player *);
} PlayerAction;

enum BufferingState {
    BUFFER_NONE,
    BUFFER_READY,
    BUFFER_END
};

enum PlayerSpeeds {
    SPEED_SLOW,
    SPEED_NORMAL,
    SPEED_FAST,
    SPEED_FASTER,
    SPEED_FASTEST,   // GD 2.1's 4x (the speed portal's largest)
    SPEED_COUNT
};

extern PlayerAction player_actions[2][MAX_ACTIONS];
extern int num_actions[2];

extern float collision_time;
extern float player_time;
extern float handle_player_time;

extern MotionTrail *trail;
extern MotionTrail trail_p1;
extern MotionTrail trail_p2;

extern MotionTrail *wave_trail;
extern MotionTrail wave_trail_p1;
extern MotionTrail wave_trail_p2;

extern ParticleSystem drag_particles[2];
extern ParticleSystem drag_particles_2[2];
extern ParticleSystem ship_fire_particles[2];
extern ParticleSystem robot_fire_particles[2];
extern ParticleSystem ship_secondary_particles[2];
extern ParticleSystem secondary_particles[2];
extern ParticleSystem burst_particles[2];
extern ParticleSystem land_particles[2];
extern ParticleSystem explosion_particles[2];
extern ParticleSystem glitter_particles;
extern ParticleSystem slow_speed_particles;
extern ParticleSystem normal_speed_particles;
extern ParticleSystem fast_speed_particles;
extern ParticleSystem faster_speed_particles;
extern ParticleSystem fastest_speed_particles;
extern ParticleSystem coin_pickup_particles;

extern const float player_speeds[SPEED_COUNT];

inline float getTop(Player *player)  { return player->y + player->height / 2; }
inline float getBottom(Player *player)  { return player->y - player->height / 2; }

inline float getGroundTop(Player *player)  { return player->y + (player->height / 2) + ((player->gamemode == GAMEMODE_DART) ? (player->mini ? 3 : 5) : 0); }
inline float getGroundBottom(Player *player)  { return player->y - (player->height / 2) - ((player->gamemode == GAMEMODE_DART) ? (player->mini ? 3 : 5) : 0); }

inline float getRight(Player *player)  { return player->x + player->width / 2; }
inline float getLeft(Player *player)  { return player->x - player->width / 2; }

inline float getInternalTop(Player *player)  { return player->y + player->internal_hitbox.height / 2; }
inline float getInternalBottom(Player *player)  { return player->y - player->internal_hitbox.height / 2; }
inline float getInternalRight(Player *player)  { return player->x + player->internal_hitbox.width / 2; }
inline float getInternalLeft(Player *player)  { return player->x - player->internal_hitbox.width / 2; }

inline float gravBottom(Player *player) { return player->upside_down ? -getTop(player) : getBottom(player); }
inline float gravTop(Player *player) { return player->upside_down ? -getBottom(player) : getTop(player); }

inline float gravInternalBottom(Player *player) { return player->upside_down ? -getInternalTop(player) : getInternalBottom(player); }
inline float gravInternalTop(Player *player) { return player->upside_down ? -getInternalBottom(player) : getInternalTop(player); }

inline float grav(Player *player, float val) { return player->upside_down ? -val : val; }

inline float obj_getTop(int object)  { 
    return objects.y[object] + objects.height[object] / 2; 
}
inline float obj_getBottom(int object)  { 
    return objects.y[object] - objects.height[object] / 2; 
}
inline float obj_getRight(int object)  {  
    return objects.x[object] + objects.width[object] / 2; 
}
inline float obj_getLeft(int object)  { 
    return objects.x[object] - objects.width[object] / 2; 
}
inline float obj_gravBottom(Player *player, int object) { return player->upside_down ? -obj_getTop(object) : obj_getBottom(object); }
inline float obj_gravTop(Player *player, int object) { return player->upside_down ? -obj_getBottom(object) : obj_getTop(object); }

void handle_player(Player *player);
void draw_player(Player *player);
void run_player(Player *player);

void draw_hitbox(int obj);
void draw_player_hitbox(Player *player);
void draw_hitbox_trail(int player);
void add_new_hitbox(Player *player);

void update_p1_trail(Player *player, int player_id);
void draw_p1_trail(Player *player, int player_id);

void update_rotation_direction(Player *player);
#ifdef __PSP__
float dash_orb_angle(int obj);
void stop_dashing(Player *player);
void draw_dash_fire(Player *player);
#endif

void push_player_action(void (*func)(Player *));

float convert_to_closest_rotation(float rotation, float angle);

bool player_gamemode_is_flying(Player *player);
void player_non_flying_landing(Player *player);