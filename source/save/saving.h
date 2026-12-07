#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "level/main_levels.h"

uint64_t fnv1a64(const char* str);

#define DATA_ATTEMPTS "attempts"
#define DATA_JUMPS "jumps"
#define DATA_NORMAL "normal"
#define DATA_PRACTICE "practice"
#define DATA_COIN1 "coin1"
#define DATA_COIN2 "coin2"
#define DATA_COIN3 "coin3"
#define DATA_STARS "stars"

typedef struct LevelData {
    int attempts;
    int jumps;
    int normal_progress;
    int practice_progress;
    int stars;
    bool coin1;
    bool coin2;
    bool coin3;
    // the level's LDM choice, gd3ds-2.1 style: 0 never chose (the automatic
    // heuristics decide; zero-init & old saves safe), -1 the player turned it
    // off, 1 the player turned it on (the pause menu's Performance toggle writes it)
    signed char ldm_set;
} LevelData;

extern LevelData level_data;
extern LevelData main_level_data[MAIN_LEVELS_NUM];

extern int total_stars;
extern int total_coins;
extern int total_user_coins;
extern int total_attempts;
extern int total_jumps;
extern int total_demons;
extern int completed_main_levels;
extern int completed_external_levels;
extern int players_destroyed;

void save_level_progress();
void load_level_progress(char *filename);
// reads a level's save without touching the level being played (the selector's
// Extras cards)
void peek_level_progress(const char *filename, LevelData *out);
void free_level_progress();

void load_main_level_progress();
void save_main_level_progress(int level);
void free_main_level_progress();

void calculate_stats();