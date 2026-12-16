#include <3ds.h>
#include <citro2d.h>
#include "menus/components/ui_window_button.h"
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_list.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_button.h"
#include "menus/components/ui_rectangle.h"
#include "main.h"
#include "mp3_player.h"
#include "graphics.h"
#include "utils/folders.h"
#include "utils/i18n.h"
#include "utils/network.h"
#include "level_loading.h"
#include "utils/json_config.h"
#include "level_loading.h"
#include "fonts/bigFont.h"
#include "text.h"
#include "menus/search_menu.h"
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>


static bool exit_flag = false;

static int new_state;

static UIImage *bg_gradient;
static UIImage *bg_gradient_top;

static UIList *list;

typedef struct SavedLevelsEntries {
    char *name;
    char *creator;
    char *song;
    char *length;
    int downloads;
    int likes;
    int stars;
} SavedLevelsEntries;


static const SavedLevelsEntries saved_levels[] = {
    { "Level 1", "Creator", "<#f982ff>Song", "Long", 111, 123, 10 },
    { "hi i am a longer levelname", "superlongcreator", "<#f982ff>Lalalalalala", "Long", 111, 123, 9 },
    { "revolution", "funnygame", "<#f982ff>Something Something Something", "Long", 111, 123, 2 },
};

UIElement entries1[ARRAY_LEN(saved_levels)];

#ifdef __PSP__
#define MAX_ONLINE_RESULTS 10
static OnlineLevelEntry online_results[MAX_ONLINE_RESULTS];
static UIElement *view_btns[MAX_ONLINE_RESULTS];
static int online_result_count = 0;
OnlineLevelEntry selected_online_level;
#endif

static void action_exit(UIElement *e) {
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

void action_open_level_menu(UIElement* e) {
#ifdef __PSP__
    for (int i = 0; i < online_result_count && i < MAX_ONLINE_RESULTS; i++) {
        if (view_btns[i] == e) {
            selected_online_level = online_results[i];
            break;
        }
    }
#endif
    new_state = STATE_ONLINE_LEVEL;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_prev_page(UIElement *e) {
    if (online_search_page > 0) {
        online_search_page--;
        online_search_dirty = true;
        new_state = STATE_SAVED_LEVELS;
        set_fade_status(FADE_STATUS_OUT);
    }
}

static void action_next_page(UIElement *e) {
    if (online_result_count >= MAX_ONLINE_RESULTS) {
        online_search_page++;
        online_search_dirty = true;
        new_state = STATE_SAVED_LEVELS;
        set_fade_status(FADE_STATUS_OUT);
    }
}

static void format_count(int n, char *out, size_t sz) {
    if (n >= 1000000) snprintf(out, sz, "%.1fM", n / 1000000.f);
    else if (n >= 10000) snprintf(out, sz, "%dK", n / 1000);
    else snprintf(out, sz, "%d", n);
}

static UIAction actions[] = {
    {"exit", action_exit },
    {"open_level_menu", action_open_level_menu },
    {"prev_page", action_prev_page },
    {"next_page", action_next_page },
};

#ifdef __PSP__
static const char *official_song_name(int idx) {
    static const char *names[] = {
        "Stereo Madness", "Back On Track", "Polargeist", "Dry Out",
        "Base After Base", "Can't Let Go", "Jumper", "Time Machine",
        "Cycles", "xStep", "Clutterfunk", "Theory of Everything",
        "Electroman Adventures", "Clubstep", "Electrodynamix", "Hexagon Force",
        "Blast Processing", "Theory of Everything 2", "Geometrical Dominator",
        "Deadlocked", "Fingerdash"
    };
    if (idx >= 0 && idx < (int)(sizeof(names) / sizeof(names[0]))) return names[idx];
    return "Official Song";
}

static const char *length_str(int len) {
    switch (len) {
        case 0: return "Tiny";
        case 1: return "Short";
        case 2: return "Medium";
        case 3: return "Long";
        case 4: return "XL";
        default: return "NA";
    }
}

static int diff_to_sprite(int diff_num, int is_demon, int is_auto, int demon_diff) {
    if (is_auto) return 267;
    if (is_demon) {
        switch (demon_diff) {
            case 3: return 260; // Easy Demon
            case 4: return 262; // Medium Demon
            case 5: return 264; // Insane Demon
            case 6: return 266; // Extreme Demon
            default: return 258; // Hard Demon (0)
        }
    }
    switch (diff_num) {
        case 10: return 252; // Easy
        case 20: return 253; // Normal
        case 30: return 254; // Hard
        case 40: return 255; // Harder
        case 50: return 256; // Insane
        default: return 251; // NA
    }
}

static void find_song_info(const char *songs_sec, int song_id,
                           char *name_out, size_t name_sz,
                           char *artist_out, size_t artist_sz,
                           char *size_out, size_t size_sz,
                           char *url_out, size_t url_sz) {
    if (!songs_sec || song_id <= 0) return;
    char needle[24];
    snprintf(needle, sizeof(needle), "1~|~%d~|~", song_id);
    const char *p = strstr(songs_sec, needle);
    if (!p) return;
    const char *end = strchr(p, ':');
    size_t slen = end ? (size_t)(end - p) : strlen(p);
    char *buf = malloc(slen + 1);
    if (!buf) return;
    memcpy(buf, p, slen);
    buf[slen] = '\0';

    // Tokens separated by "~|~"
    char *cur = buf;
    while (cur && *cur) {
        char *sep1 = strstr(cur, "~|~");
        if (!sep1) break;
        *sep1 = '\0';
        int key = atoi(cur);
        char *val = sep1 + 3;
        char *sep2 = strstr(val, "~|~");
        if (sep2) *sep2 = '\0';
        if (key == 2 && val[0]) snprintf(name_out, name_sz, "%s", val);
        else if (key == 4 && val[0]) snprintf(artist_out, artist_sz, "%s", val);
        else if (key == 5 && val[0]) snprintf(size_out, size_sz, "%sMB", val);
        else if (key == 10 && val[0]) snprintf(url_out, url_sz, "%s", val);
        cur = sep2 ? (sep2 + 3) : NULL;
    }
    free(buf);
}

static void find_creator_name(const char *creators_sec, int user_id, char *out, size_t out_sz) {
    snprintf(out, out_sz, "Player");
    if (!creators_sec || user_id <= 0) return;
    char needle[24];
    snprintf(needle, sizeof(needle), "%d:", user_id);
    size_t nlen = strlen(needle);
    const char *p = creators_sec;
    while (*p) {
        if (strncmp(p, needle, nlen) == 0) {
            const char *ns = p + nlen;
            const char *ne = strchr(ns, ':');
            if (ne) {
                size_t l = (size_t)(ne - ns);
                if (l >= out_sz) l = out_sz - 1;
                memcpy(out, ns, l);
                out[l] = '\0';
                return;
            }
        }
        const char *pipe = strchr(p, '|');
        if (!pipe) break;
        p = pipe + 1;
    }
}

static void parse_online_search_results(const char *raw) {
    online_result_count = 0;
    if (!raw || raw[0] == '\0' || strcmp(raw, "-1") == 0) return;

    const char *hash1 = strchr(raw, '#');
    const char *creators_sec = hash1 ? hash1 + 1 : NULL;
    const char *hash2 = creators_sec ? strchr(creators_sec, '#') : NULL;
    const char *songs_sec = hash2 ? hash2 + 1 : NULL;
    size_t levels_len = hash1 ? (size_t)(hash1 - raw) : strlen(raw);
    char *levels_buf = malloc(levels_len + 1);
    if (!levels_buf) return;
    memcpy(levels_buf, raw, levels_len);
    levels_buf[levels_len] = '\0';

    char *save_lvl = NULL;
    char *lvl = strtok_r(levels_buf, "|", &save_lvl);
    while (lvl && online_result_count < MAX_ONLINE_RESULTS) {
        OnlineLevelEntry *e = &online_results[online_result_count];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "Unknown");
        snprintf(e->creator, sizeof(e->creator), "Player");
        snprintf(e->song_name, sizeof(e->song_name), "Official Song");
        snprintf(e->song_artist, sizeof(e->song_artist), "RobTop");
        snprintf(e->song_size, sizeof(e->song_size), "0.00MB");
        snprintf(e->length, sizeof(e->length), "NA");
        e->diff_sprite = 251;
        int user_id = 0, diff_num = 0, is_demon = 0, is_auto = 0, official_song = 0;

        // Parse key:val pairs preserving empty values (::) — strtok_r skips "::"
        // which shifted keys and made non-demon levels look like demons!
        char *p = lvl;
        while (p && *p) {
            char *c1 = strchr(p, ':');
            if (!c1) break;
            *c1 = '\0';
            int key = atoi(p);
            char *v = c1 + 1;
            char *c2 = strchr(v, ':');
            if (c2) *c2 = '\0';
            switch (key) {
                case 1: e->id = atoi(v); break;
                case 2: strncpy(e->name, v, sizeof(e->name) - 1); break;
                case 6: user_id = atoi(v); break;
                case 9: diff_num = atoi(v); break;
                case 10: e->downloads = atoi(v); break;
                case 12: official_song = atoi(v); break;
                case 13: e->game_version = atoi(v); break;
                case 14: e->likes = atoi(v); break;
                case 15: snprintf(e->length, sizeof(e->length), "%s", length_str(atoi(v))); break;
                case 17: is_demon = (v[0] == '1') ? 1 : 0; break;
                case 18: e->stars = atoi(v); break;
                case 19: e->featured = atoi(v); break;
                case 25: is_auto = (v[0] == '1') ? 1 : 0; break;
                case 30: e->copied_id = atoi(v); break;
                case 35: e->song_id = atoi(v); break;
                case 37: e->coins = atoi(v); break;
                case 38: e->verified_coins = (v[0] == '1') ? 1 : 0; break;
                case 40: e->has_ldm = (v[0] == '1') ? 1 : 0; break;
                case 42: e->epic = atoi(v); break;
                case 43: e->demon_diff = atoi(v); break;
                case 45: e->object_count = atoi(v); break;
            }
            p = c2 ? (c2 + 1) : NULL;
        }
        if (e->id > 0) {
            e->diff_sprite = diff_to_sprite(diff_num, is_demon, is_auto, e->demon_diff);
            find_creator_name(creators_sec, user_id, e->creator, sizeof(e->creator));
            if (e->song_id > 0) {
                snprintf(e->song_name, sizeof(e->song_name), "Song #%d", e->song_id);
                find_song_info(songs_sec, e->song_id,
                               e->song_name, sizeof(e->song_name),
                               e->song_artist, sizeof(e->song_artist),
                               e->song_size, sizeof(e->song_size),
                               e->song_url, sizeof(e->song_url));
            } else {
                snprintf(e->song_name, sizeof(e->song_name), "%s", official_song_name(official_song));
            }
            online_result_count++;
        }
        lvl = strtok_r(NULL, "|", &save_lvl);
    }
    free(levels_buf);
}
static bool saved_has_more = false;
typedef struct {
    char name[128];
    time_t mtime;
} SavedFileInfo;

static int cmp_saved_file_desc(const void *a, const void *b) {
    const SavedFileInfo *fa = (const SavedFileInfo *)a;
    const SavedFileInfo *fb = (const SavedFileInfo *)b;
    if (fb->mtime > fa->mtime) return 1;
    if (fb->mtime < fa->mtime) return -1;
    return strcmp(fb->name, fa->name);
}

static void load_local_saved_levels(void) {
    online_result_count = 0;
    saved_has_more = false;
    mkdir(SAVED_LEVELS_DIR, 0777);
    DIR *d = opendir(SAVED_LEVELS_DIR);
    if (!d) return;

    int cap = 32, nfiles = 0;
    SavedFileInfo *files = malloc(cap * sizeof(SavedFileInfo));
    if (!files) { closedir(d); return; }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *ext = strrchr(ent->d_name, '.');
        if (!ext || strcasecmp(ext, ".gmd") != 0) continue;
        if (nfiles >= cap) {
            cap *= 2;
            SavedFileInfo *nf = realloc(files, cap * sizeof(SavedFileInfo));
            if (!nf) break;
            files = nf;
        }
        snprintf(files[nfiles].name, sizeof(files[nfiles].name), "%s", ent->d_name);
        char full[256];
        snprintf(full, sizeof(full), "%s/%s", SAVED_LEVELS_DIR, ent->d_name);
        struct stat st;
        files[nfiles].mtime = (stat(full, &st) == 0) ? st.st_mtime : 0;
        nfiles++;
    }
    closedir(d);

    if (nfiles > 1) qsort(files, nfiles, sizeof(SavedFileInfo), cmp_saved_file_desc);

    int skip = online_search_page * MAX_ONLINE_RESULTS;
    if (skip + MAX_ONLINE_RESULTS < nfiles) saved_has_more = true;

    for (int fi = skip; fi < nfiles && online_result_count < MAX_ONLINE_RESULTS; fi++) {
        char full[256];
        snprintf(full, sizeof(full), "%s/%s", SAVED_LEVELS_DIR, files[fi].name);
        // Fast metadata read: only read first 2 KB + last 2 KB of the .gmd instead of
        // the entire multi-hundred-KB level payload (huge speedup on PSP Memory Stick).
        FILE *fp = fopen(full, "rb");
        if (!fp) continue;
        fseek(fp, 0, SEEK_END);
        long fsz = ftell(fp);
        if (fsz <= 0) { fclose(fp); continue; }
        size_t sz = (size_t)fsz;
        char *buf;
        if (sz <= 4096) {
            buf = malloc(sz + 1);
            if (!buf) { fclose(fp); continue; }
            fseek(fp, 0, SEEK_SET);
            size_t nr = fread(buf, 1, sz, fp);
            buf[nr] = '\0';
        } else {
            buf = malloc(4098);
            if (!buf) { fclose(fp); continue; }
            fseek(fp, 0, SEEK_SET);
            size_t n1 = fread(buf, 1, 2048, fp);
            buf[n1] = '\n';
            fseek(fp, -2048, SEEK_END);
            size_t n2 = fread(buf + n1 + 1, 1, 2048, fp);
            buf[n1 + 1 + n2] = '\0';
        }
        fclose(fp);

        OnlineLevelEntry *e = &online_results[online_result_count];
        memset(e, 0, sizeof(*e));
        e->id = atoi(files[fi].name);
        snprintf(e->name, sizeof(e->name), "%s", files[fi].name);
        snprintf(e->creator, sizeof(e->creator), "Saved");
        snprintf(e->song_name, sizeof(e->song_name), "Saved Level");
        snprintf(e->song_artist, sizeof(e->song_artist), "");
        snprintf(e->song_size, sizeof(e->song_size), "0.00MB");
        snprintf(e->length, sizeof(e->length), "Saved");
        e->diff_sprite = 251;

        char *k2 = extract_gmd_key(buf, "k2", "s");
        if (k2) { snprintf(e->name, sizeof(e->name), "%s", k2); free(k2); }
        char *k5 = extract_gmd_key(buf, "k5", "s");
        if (k5) { snprintf(e->creator, sizeof(e->creator), "%s", k5); free(k5); }
        char *k45 = extract_gmd_key(buf, "k45", "i");
        if (k45) { e->song_id = atoi(k45); snprintf(e->song_name, sizeof(e->song_name), "Song #%d", e->song_id); free(k45); }
        char *v;
        if ((v = extract_gmd_key(buf, "psp_diff", "i"))) { e->diff_sprite = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_dl", "i")))   { e->downloads = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_lk", "i")))   { e->likes = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "k26", "i")))      { e->stars = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_len", "s")))  { snprintf(e->length, sizeof(e->length), "%s", v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_sn", "s")))   { snprintf(e->song_name, sizeof(e->song_name), "%s", v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_sa", "s")))   { snprintf(e->song_artist, sizeof(e->song_artist), "%s", v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_ss", "s")))   { snprintf(e->song_size, sizeof(e->song_size), "%s", v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_vc", "i")))   { e->verified_coins = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_cn", "i")))   { e->coins = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_ldm", "i")))  { e->has_ldm = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_obj", "i")))  { e->object_count = atoi(v); free(v); }
        if (e->object_count == 0 && sz > 60000) e->object_count = 40000;
        if ((v = extract_gmd_key(buf, "psp_ft", "i")))   { e->featured = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_ep", "i")))   { e->epic = atoi(v); free(v); }
        if ((v = extract_gmd_key(buf, "psp_gv", "i")))   { e->game_version = atoi(v); free(v); }
        free(buf);

        online_result_count++;
    }
    free(files);
}
#endif

void saved_levels_loop() {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_SceneBegin(bot);
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    C2D_Fade(0);
    // Nothing to draw up there, just clear every eye
    for (int eye = 0; begin_top_eye(eye); eye++) { }
    C3D_FrameEnd(0);

    new_state = 0;
    exit_flag = false;

    ui_load_screen(&default_screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/saved_levels.txt");
    bg_gradient = (UIImage *) ui_get_element_by_tag(&default_screen, "gradient");
    ui_load_screen(&default_screen_top, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/saved_levels_top.txt");
    bg_gradient_top = (UIImage *) ui_get_element_by_tag(&default_screen_top, "gradient_top");

    ui_image_set_tint(bg_gradient, C2D_Color32(50, 110, 255, 255));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(50, 110, 255, 255));

    list = (UIList *) ui_get_element_by_tag(&default_screen, "list");

#ifdef __PSP__
    UILabel *title_lbl = (UILabel *) ui_get_element_by_tag(&default_screen, "title");
    UIElement *prev_btn = ui_get_element_by_tag(&default_screen, "prev_btn");
    UIElement *next_btn = ui_get_element_by_tag(&default_screen, "next_btn");
    int count = 0;
    bool net_error = false;
    if (online_search_mode) {
        if (title_lbl) {
            char tbuf[32];
            snprintf(tbuf, sizeof(tbuf), "Online (P.%d)", online_search_page + 1);
            ui_label_set_text(title_lbl, tbuf);
        }

        if (online_search_dirty || online_result_count == 0) {
            char *raw = NULL;
            int rlen = net_search_levels(&raw, online_search_type, online_search_query,
                                         online_search_page, online_search_diff, "-", 0, 0,
                                         online_search_demon_filter);
            if (rlen > 0 && raw) {
                parse_online_search_results(raw);
                free(raw);
            } else {
                online_result_count = 0;
                net_error = true;
            }
            online_search_dirty = false;
        }
        count = online_result_count;
        if (prev_btn) prev_btn->enabled = (online_search_page > 0);
        if (next_btn) next_btn->enabled = (online_result_count >= MAX_ONLINE_RESULTS);
    } else {
        if (title_lbl) {
            char tbuf[32];
            snprintf(tbuf, sizeof(tbuf), "Saved (P.%d)", online_search_page + 1);
            ui_label_set_text(title_lbl, tbuf);
        }
        load_local_saved_levels();
        count = online_result_count;
        if (prev_btn) prev_btn->enabled = (online_search_page > 0);
        if (next_btn) next_btn->enabled = saved_has_more;
    }
#else
    int count = ARRAY_LEN(saved_levels);
#endif

    if (list) {
#ifdef __PSP__
        if (online_search_mode && count == 0) {
            UIElement *card = (UIElement *) ui_create_rectangle(&default_screen.ctx);
            if (card) {
                ui_rectangle_set_color((UIRectangle *) card, C2D_Color32(161, 88, 48, 255));
                ui_element_set_size(card, 0, 120);
                UILabel *msg = ui_create_label(&default_screen.ctx);
                if (msg) {
                    ui_label_set_text(msg, net_error ? tr("No internet connection") : tr("No levels found"));
                    ui_element_set_position((UIElement *) msg, 0, 0);
                    ui_element_set_scale((UIElement *) msg, 0.45f);
                    msg->alignment = 0.5f;
                    ui_element_add_child(card, (UIElement *) msg);
                }
                ui_list_add(list, card);
            }
        }
#endif
        for (int i = 0; i < count; i++) {
            char name[256];
            char creator[256];
            char song[256];
            char length[256];
            int downloads, likes, stars;
#ifdef __PSP__
            strncpy(name, online_results[i].name, sizeof(name) - 1);
            strncpy(creator, online_results[i].creator, sizeof(creator) - 1);
            snprintf(song, sizeof(song), "%s%s",
                     online_results[i].song_id > 0 ? "<#f982ff>" : "<#60abef>",
                     online_results[i].song_name);
            strncpy(length, online_results[i].length, sizeof(length) - 1);
            downloads = online_results[i].downloads;
            likes = online_results[i].likes;
            stars = online_results[i].stars;
#else
            strncpy(name, saved_levels[i].name, sizeof(name) - 1);
            strncpy(creator, saved_levels[i].creator, sizeof(creator) - 1);
            strncpy(song, saved_levels[i].song, sizeof(song) - 1);
            strncpy(length, saved_levels[i].length, sizeof(length) - 1);
            downloads = saved_levels[i].downloads;
            likes = saved_levels[i].likes;
            stars = saved_levels[i].stars;
#endif
            name[sizeof(name) - 1] = '\0';
            creator[sizeof(creator) - 1] = '\0';
            song[sizeof(song) - 1] = '\0';
            length[sizeof(length) - 1] = '\0';

            
            truncate_filename(name, 13);
            truncate_filename(creator, 20);
            truncate_filename(song, 25);

            float list_width = list->base.w * 0.5f;

            UIElement *card = (UIElement *) ui_create_rectangle(&default_screen.ctx);

            if (card) {
                ui_rectangle_set_color((UIRectangle *) card, (i & 1 ? C2D_Color32(194,114,62,255) :  C2D_Color32(161,88,48,255)));
                ui_element_set_size(card, 0, 60);

                // Level name
                UILabel *name_label = ui_create_label(&default_screen.ctx);
                if (name_label) {
                    ui_label_set_text(name_label, name);
                    ui_element_set_position((UIElement *) name_label, -list_width + 50, -17);
                    ui_element_set_scale((UIElement *) name_label, 0.45f);

                    ui_element_add_child(card, (UIElement *) name_label);
                }

                // Level creator
                UILabel *creator_label = ui_create_label(&default_screen.ctx);
                if (creator_label) {
                    ui_label_set_text(creator_label, creator);
                    ui_element_set_position((UIElement *) creator_label, -list_width + 50, -4.5f);
                    ui_element_set_scale((UIElement *) creator_label, 0.45f);

                    creator_label->font = 2;

                    ui_element_add_child(card, (UIElement *) creator_label);
                }

                // Level song
                UILabel *song_label = ui_create_label(&default_screen.ctx);
                if (song_label) {
                    ui_label_set_text(song_label, song);
                    ui_element_set_position((UIElement *) song_label, -list_width + 50, 7);
                    ui_element_set_scale((UIElement *) song_label, 0.35f);

                    ui_element_add_child(card, (UIElement *) song_label);
                }

                // Level song
                UILabel *length_label = ui_create_label(&default_screen.ctx);
                if (length_label) {
                    ui_label_set_text(length_label, length);
                    ui_element_set_position((UIElement *) length_label, -list_width + 62, 19);
                    ui_element_set_scale((UIElement *) length_label, 0.35f);

                    ui_element_add_child(card, (UIElement *) length_label);
                }

                // Downloads
                UILabel *download_value = ui_create_label(&default_screen.ctx);
                if (download_value) {
                    char tmp_value[16];

                    format_count(downloads, tmp_value, sizeof(tmp_value));

                    ui_label_set_text(download_value, tmp_value);
                    ui_element_set_position((UIElement *) download_value, -list_width + 112, 19);
                    ui_element_set_scale((UIElement *) download_value, 0.35f);
                    
                    ui_element_add_child(card, (UIElement *) download_value);
                }

                // Likes
                UILabel *like_value = ui_create_label(&default_screen.ctx);
                if (like_value) {
                    char tmp_value[16];

                    format_count(likes, tmp_value, sizeof(tmp_value));

                    ui_label_set_text(like_value, tmp_value);
                    ui_element_set_position((UIElement *) like_value, -list_width + 175, 19);
                    ui_element_set_scale((UIElement *) like_value, 0.35f);
                    
                    ui_element_add_child(card, (UIElement *) like_value);
                }

                // Stars
                UILabel *star_value = ui_create_label(&default_screen.ctx);
                if (star_value) {
                    char tmp_value[16];

                    snprintf(tmp_value, sizeof(tmp_value), "%d", stars);

                    ui_label_set_text(star_value, tmp_value);
                    ui_element_set_position((UIElement *) star_value, -list_width + 29, 20);
                    ui_element_set_scale((UIElement *) star_value, 0.35f);
                    
                    star_value->alignment = 1.f;
                    
                    ui_element_add_child(card, (UIElement *) star_value);
                }

#ifdef __PSP__
                {
                    int glow_id = 0;
                    if (online_results[i].epic == 3) glow_id = 68;
                    else if (online_results[i].epic == 2) glow_id = 69;
                    else if (online_results[i].epic == 1) glow_id = 70;
                    else if (online_results[i].featured > 0) glow_id = 72;
                    if (glow_id > 0) {
                        int ds = online_results[i].diff_sprite;
                        bool is_demon = (ds == 258 || ds == 260 || ds == 262 || ds == 264 || ds == 266);
                        UIImage *glow = ui_create_image(&default_screen.ctx);
                        if (glow) {
                            float gy = (online_results[i].epic > 0)
                                       ? (is_demon ? -9.5f : -8.5f)
                                       : -8.5f;
                            ui_image_set_image(glow, glow_id, 0);
                            ui_element_set_position((UIElement *) glow, -list_width + 30, gy);
                            ui_element_set_scale((UIElement *) glow, 0.78f);
                            ui_element_add_child(card, (UIElement *) glow);
                        }
                    }
                }
#endif
                UIImage *difficulty_face = ui_create_image(&default_screen.ctx);
                if (difficulty_face) {
#ifdef __PSP__
                    ui_image_set_image(difficulty_face, online_results[i].diff_sprite, 0);
#else
                    ui_image_set_image(difficulty_face, 258, 0);
#endif
                    ui_element_set_position((UIElement *) difficulty_face, -list_width + 30, -4);
                    ui_element_set_scale((UIElement *) difficulty_face, 0.80f);

                    ui_element_add_child(card, (UIElement *) difficulty_face);
                }

                UIImage *star_icon = ui_create_image(&default_screen.ctx);
                if (star_icon) {
                    ui_image_set_image(star_icon, 170, 0);
                    ui_element_set_position((UIElement *) star_icon, -list_width + 36, 20);
                    ui_element_set_scale((UIElement *) star_icon, 0.71f);

                    ui_element_add_child(card, (UIElement *) star_icon);
                }

                UIImage *length_icon = ui_create_image(&default_screen.ctx);
                if (length_icon) {
                    ui_image_set_image(length_icon, 197, 0);
                    ui_element_set_position((UIElement *) length_icon, -list_width + 55, 20);
                    ui_element_set_scale((UIElement *) length_icon, 0.5f);

                    ui_element_add_child(card, (UIElement *) length_icon);
                }

                UIImage *download_icon = ui_create_image(&default_screen.ctx);
                if (download_icon) {
                    ui_image_set_image(download_icon, 163, 0);
                    ui_element_set_position((UIElement *) download_icon, -list_width + 105, 20);
                    ui_element_set_scale((UIElement *) download_icon, 0.7f);

                    ui_element_add_child(card, (UIElement *) download_icon);
                }

                UIImage *like_icon = ui_create_image(&default_screen.ctx);
                if (like_icon) {
                    ui_image_set_image(like_icon, 166, 0);
                    ui_element_set_position((UIElement *) like_icon, -list_width + 168, 19);
                    ui_element_set_scale((UIElement *) like_icon, 0.7f);

                    ui_element_add_child(card, (UIElement *) like_icon);
                }

                UIWindowButton *button = ui_create_window_button(&default_screen.ctx);
                if (button) {
                    ui_window_button_set_style(button, 5);
                    ui_button_set_text((UIButton *) button, tr("View"));

                    button->base.textScale = 0.48f;

                    ui_element_set_position((UIElement *) button, list_width - 32, 0);
                    ui_element_set_size((UIElement *) button, 48, 28);
                    ui_element_set_action((UIElement *) button, action_open_level_menu);
                    ui_element_add_child(card, (UIElement *) button);
#ifdef __PSP__
                    if (i < MAX_ONLINE_RESULTS) view_btns[i] = (UIElement *) button;
#endif
                }

                ui_list_add(list, card);
            }
        }
    }

    set_fade_status(FADE_STATUS_IN);

    if (!playing_menu_loop) {
        play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
        playing_menu_loop = true;
    }

    while (aptMainLoop()) {
        hidScanInput();

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;

        ui_screen_update(&default_screen, &touch);
        
        // Frees a render target, so keep it out of the frame below
        update_stereo_target();

        do {
            update_touch_effect(DT);
            
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            
            // Bottom screen
            C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
            C2D_SceneBegin(bot);
            draw_fade();

            ui_screen_draw(&default_screen);

            change_blending(true);
            draw_touch_effect();
            change_blending(false);

            // Top screen, drawn once per eye when 3D is on
            for (int eye = 0; begin_top_eye(eye); eye++) {
                draw_fade();

                begin_eye_layer(DEPTH_UI);
                ui_screen_draw(&default_screen_top);
                end_eye_layer();
            }
            C2D_ViewReset();
            C3D_FrameEnd(0);
        } while (handle_fading());

        if (new_state) {
            game_state = new_state;
            break;
        }

        if (exit_flag) {
            game_state = online_search_mode ? STATE_SEARCH_MENU : STATE_CREATOR_MENU;
            break;
        }
    }
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    
    ui_unload_screen(&default_screen);
    ui_unload_screen(&default_screen_top);
}
