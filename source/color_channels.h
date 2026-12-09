#pragma once
#include <3ds.h>
#include <stdbool.h>
#include "level_loading.h"

#define TRIGGER_BUFFER_SIZE 2048

enum ColorChannelIDs {
    NONE,
    COL_1,
    COL_2,
    COL_3,
    COL_4,
#ifdef __PSP__
    // every channel up to 999: 2.0 levels use them all
    CHANNEL_NORMAL_END = 1000,
#else
    CHANNEL_NORMAL_END,
#endif
    CHANNEL_SPECIAL_START = 1000,
    CHANNEL_BG = CHANNEL_SPECIAL_START,
    CHANNEL_GROUND,
    CHANNEL_LINE,
    CHANNEL_3DL,
    CHANNEL_OBJ,
    CHANNEL_P1,
    CHANNEL_P2,
    CHANNEL_LBG,
    CHANNEL_LBG_NOLERP,
    // the 2.0 grounds' second layer (the fill under the top strip)
    CHANNEL_GROUND_2,
    CHANNEL_OBJ_BLENDING,
    CHANNEL_YELLOW_GLOW,
    CHANNEL_BLUE_GLOW,
    CHANNEL_PINK_GLOW,
    CHANNEL_WHITE,
    CHANNEL_INVISIBLE_GLOW,
#ifdef __PSP__
    // GD 2.0's 1010 black, 1011 white and 1012 lighter (1010-1012 are taken
    // here by glows: v2_channel() moves them)
    CHANNEL_V2_BLACK,
    CHANNEL_V2_WHITE,
    CHANNEL_V2_LIGHTER,
#endif
    COL_CHANNEL_LAST,
    COL_CHANNEL_NUM = (COL_CHANNEL_LAST - CHANNEL_BG) + CHANNEL_NORMAL_END,
};

typedef struct {
    unsigned char r,g,b;
} Color;

typedef struct {
    Color color;
    bool blending;
#ifdef __PSP__
    u8 alpha;       // 2.0 channel opacity, 0-255
#endif
} ColorChannel;

typedef struct {
    bool active;
    Color old_color;
    Color new_color;
#ifdef __PSP__
    u8 new_alpha;   // (fits in the padding)
#endif
    float seconds;
    float time_run;
} ColTriggerBuffer;

#ifdef __PSP__
// 2.0/2.1 channels that copy another one, with an HSV change, all the time
#define MAX_COPY_LINKS 512
typedef struct {
    u16 ch, src;
    bool s_add, v_add;
    float h, s, v;
} CopyLink;

extern CopyLink copy_links[MAX_COPY_LINKS];
extern int copy_link_count;

void col_set_copy(int ch, int src, float h, float s, float v, bool s_add, bool v_add);
void col_clear_copy(int ch);
void col_apply_copies(void);
Color col_apply_hsv(Color c, float h, float s, float v, bool s_add, bool v_add);

// the channels a level uses (noted while it loads), for checkpoints
void col_reset_used(void);
void col_note_used(int ch);
void *col_snapshot_save(void *old);   // reuses old's memory
void col_snapshot_restore(const void *snap);
#endif

extern ColorChannel channels[COL_CHANNEL_NUM];
extern ColTriggerBuffer col_trigger_buffer[COL_CHANNEL_NUM];

extern Color p1_color;
extern Color p2_color;
extern Color glow_color;

#define BG_TRIGGER 29
#define GROUND_TRIGGER 30
#define LINE_TRIGGER 104
#define V2_0_LINE_TRIGGER 915
#define OBJ_TRIGGER 105
#define OBJ_2_TRIGGER 221
#define COL2_TRIGGER 717
#define COL3_TRIGGER 718
#define COL4_TRIGGER 743
#define THREEDL_TRIGGER 744
#define COL_TRIGGER 899

#define TRIGGER_FADE_NONE 22
#define TRIGGER_FADE_UP 23
#define TRIGGER_FADE_DOWN 24
#define TRIGGER_FADE_RIGHT 26
#define TRIGGER_FADE_LEFT 25
#define TRIGGER_FADE_SCALE_IN 27
#define TRIGGER_FADE_SCALE_OUT 28
#define TRIGGER_FADE_INWARDS 58
#define TRIGGER_FADE_OUTWARDS 59 
#define TRIGGER_FADE_LEFT_SEMICIRCLE 56
#define TRIGGER_FADE_RIGHT_SEMICIRCLE 57

#define GET_R(color) (color & 0xff)
#define GET_G(color) ((color >> 8) & 0xff)
#define GET_B(color) ((color >> 16) & 0xff)

#ifdef __PSP__
// a channel id as GD 2.0 numbers them -> this game's
#define v2_channel(c) ( \
    (c) == 1009 ? CHANNEL_GROUND_2 :  /* the 2.0 grounds' fill */ \
    (c) == 1010 ? CHANNEL_V2_BLACK : \
    (c) == 1011 ? CHANNEL_V2_WHITE : \
    (c) == 1012 ? CHANNEL_V2_LIGHTER : (c))
#endif

void calculate_lbg();
#ifdef __PSP__
static inline int get_col_channel_index(int channel) {
    if (channel >= CHANNEL_SPECIAL_START) {
        return (channel - CHANNEL_SPECIAL_START) + CHANNEL_NORMAL_END;
    } else if (channel < 0 || channel >= CHANNEL_NORMAL_END) {
        return 0;
    }
    return channel;
}
#else
int get_col_channel_index(int channel);
#endif
int get_col_channel_from_index(int index);
void init_col_channels();
void handle_col_channel(int chan);
void handle_col_triggers();
void handle_triggers();
#ifdef __PSP__
// Full-frame swept player bounds across all 240Hz substeps for touch triggers
extern float frame_p1_minx, frame_p1_maxx, frame_p1_miny, frame_p1_maxy;
extern float frame_p2_minx, frame_p2_maxx, frame_p2_miny, frame_p2_maxy;
extern bool frame_p1_swept, frame_p2_swept;
#endif
void upload_color_to_buffer(int channel, u32 color, float seconds);
void upload_to_buffer(int obj, int channel);
int convert_one_point_nine_channel(int channel);
ColTriggerBuffer *get_buffer(int chan);