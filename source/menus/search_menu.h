#pragma once
#include <stdbool.h>

typedef struct {
    int id;
    char name[64];
    char creator[32];
    char song_name[64];
    char song_artist[48];
    int song_id;
    char song_size[16];
    char song_url[256];
    char length[16];
    int downloads;
    int likes;
    int stars;
    int diff_sprite;
    int verified_coins;
    int featured;
    int epic;
    int game_version;
    int demon_diff;
    int copied_id;
    int object_count;
    int coins;
    int has_ldm;
} OnlineLevelEntry;

extern bool online_search_mode;
extern bool online_search_dirty;
extern int online_search_type;
extern char online_search_query[64];
extern int online_search_page;
extern char online_search_diff[16];
extern int online_search_demon_filter;
extern OnlineLevelEntry selected_online_level;

void search_menu_loop();
