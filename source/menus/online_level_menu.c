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
#include "menus/components/ui_progress_bar.h"
#include "main.h"
#include "mp3_player.h"
#include "graphics.h"
#include "utils/folders.h"
#include "menus/external_level_infobox.h"
#include "menus/online_level_comments.h"
#include "menus/online_level_infobox.h"
#include "menus/refresh_online_level.h"
#include "menus/delete_online_level.h"
#include "menus/search_menu.h"
#include "utils/network.h"
#include "utils/json_config.h"
#include "level_loading.h"
#include "save/saving.h"
#include "menus/settings.h"
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int new_state = 0;
static bool exit_flag = false;
static bool in_info_box = false;
static bool in_comments = false;
static bool in_refresh = false;
static bool in_delete = false;

static UIImage *bg_gradient;
static UIImage *bg_gradient_top;

static void action_exit(UIElement *e) {
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_open_info(UIElement *e) {
    in_info_box = true;
    online_level_infobox_init();
}

static void action_open_comments(UIElement *e) {
    in_comments = true;
    online_comments_init();
}

static void action_refresh_level(UIElement *e) {
    in_refresh = true;
    refresh_level_init();
}

static void action_delete_level(UIElement *e) {
    in_delete = true;
    delete_level_init();
}

void delete_level(){
#ifdef __PSP__
    if (selected_online_level.id > 0) {
        char path[256];
        snprintf(path, sizeof(path), "%s/%d.gmd", SAVED_LEVELS_DIR, selected_online_level.id);
        remove(path);
    }
#endif
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

#ifdef __PSP__
static char *extract_kv_field(const char *raw, int want_key) {
    if (!raw) return NULL;
    const char *hash = strchr(raw, '#');
    size_t len = hash ? (size_t)(hash - raw) : strlen(raw);
    char *buf = malloc(len + 1);
    if (!buf) return NULL;
    memcpy(buf, raw, len);
    buf[len] = '\0';

    char *res = NULL;
    char *save = NULL;
    char *k = strtok_r(buf, ":", &save);
    while (k) {
        char *v = strtok_r(NULL, ":", &save);
        if (!v) break;
        if (atoi(k) == want_key) {
            res = strdup(v);
            break;
        }
        k = strtok_r(NULL, ":", &save);
    }
    free(buf);
    return res;
}

static void action_play(UIElement *e) {
    if (selected_online_level.id <= 0) return;
    stop_mp3();
    playing_menu_loop = false;
    play_sfx(&play_sound, 1);

    mkdir(SAVED_LEVELS_DIR, 0777);
    char out_path[256];
    snprintf(out_path, sizeof(out_path), "%s/%d.gmd", SAVED_LEVELS_DIR, selected_online_level.id);

    FILE *cached = fopen(out_path, "rb");
    if (cached) {
        fclose(cached);
        char save_name[64];
        snprintf(save_name, sizeof(save_name), "%d.gmd", selected_online_level.id);
        load_level_progress(save_name);
        level_data.ldm_set = settingsState.lowDetailMode ? 1 : -1;
        strncpy(state.custom_level_path, out_path, sizeof(state.custom_level_path) - 1);
        state.custom_level_path[sizeof(state.custom_level_path) - 1] = '\0';
        level_data.stars = selected_online_level.stars;
        state.custom_level = true;
        state.extras_level = false;
        state.mappack_level = false;
        state.online_level = true;
        state.verified_coins = (selected_online_level.verified_coins != 0);
        new_state = STATE_GAME;
        set_fade_status(FADE_STATUS_OUT);
        return;
    }

    char *raw = NULL;
    int rlen = get_level_from_id(&raw, selected_online_level.id);
    if (rlen <= 0 || !raw || strcmp(raw, "-1") == 0) {
        free(raw);
        return;
    }

    char *k4 = extract_kv_field(raw, 4);
    char *k8 = extract_kv_field(raw, 12); // official song id
    free(raw);
    if (!k4) {
        free(k8);
        return;
    }

    FILE *f = fopen(out_path, "wb");
    if (f) {
        fprintf(f,
            "<d><k>kCEK</k><i>4</i>"
            "<k>k2</k><s>%s</s>"
            "<k>k5</k><s>%s</s>"
            "<k>k4</k><s>%s</s>"
            "<k>k26</k><i>%d</i>"
            "<k>psp_diff</k><i>%d</i>"
            "<k>psp_dl</k><i>%d</i>"
            "<k>psp_lk</k><i>%d</i>"
            "<k>psp_len</k><s>%s</s>"
            "<k>psp_sn</k><s>%s</s>"
            "<k>psp_sa</k><s>%s</s>"
            "<k>psp_ss</k><s>%s</s>"
            "<k>psp_vc</k><i>%d</i>"
            "<k>psp_cn</k><i>%d</i>"
            "<k>psp_ldm</k><i>%d</i>"
            "<k>psp_obj</k><i>%d</i>"
            "<k>psp_ft</k><i>%d</i>"
            "<k>psp_ep</k><i>%d</i>"
            "<k>psp_gv</k><i>%d</i>",
            selected_online_level.name,
            selected_online_level.creator,
            k4,
            selected_online_level.stars,
            selected_online_level.diff_sprite,
            selected_online_level.downloads,
            selected_online_level.likes,
            selected_online_level.length,
            selected_online_level.song_name,
            selected_online_level.song_artist,
            selected_online_level.song_size,
            selected_online_level.verified_coins,
            selected_online_level.coins,
            selected_online_level.has_ldm,
            selected_online_level.object_count,
            selected_online_level.featured,
            selected_online_level.epic,
            selected_online_level.game_version);
        if (selected_online_level.verified_coins)
            fprintf(f, "<k>k65</k><t/>");
        if (selected_online_level.song_id > 0)
            fprintf(f, "<k>k45</k><i>%d</i>", selected_online_level.song_id);
        else if (k8)
            fprintf(f, "<k>k8</k><i>%s</i>", k8);
        fprintf(f, "</d>");
        fclose(f);

        char save_name[64];
        snprintf(save_name, sizeof(save_name), "%d.gmd", selected_online_level.id);
        load_level_progress(save_name);
        level_data.ldm_set = settingsState.lowDetailMode ? 1 : -1;
        strncpy(state.custom_level_path, out_path, sizeof(state.custom_level_path) - 1);
        state.custom_level_path[sizeof(state.custom_level_path) - 1] = '\0';
        level_data.stars = selected_online_level.stars;
        state.custom_level = true;
        state.extras_level = false;
        state.mappack_level = false;
        state.online_level = true;
        state.verified_coins = (selected_online_level.verified_coins != 0);
        stop_mp3();
        playing_menu_loop = false;
        new_state = STATE_GAME;
        set_fade_status(FADE_STATUS_OUT);
    }
    free(k4);
    free(k8);
}
static u64 song_dl_start_tick = 0;

static void song_dl_progress(int downloaded, int total, void *ud) {
    (void)ud;
    hidScanInput();
    int pct = (total > 0) ? (int)((long long)downloaded * 100 / total) : 0;
    if (pct > 100) pct = 100;
    u64 elapsed_ms = (svcGetSystemTick() - song_dl_start_tick) / CPU_TICKS_PER_MSEC;
    int kbps = (elapsed_ms > 50) ? (int)(((long long)downloaded * 1000 / (long long)elapsed_ms) / 1024) : 0;
    UIProgressBar *pb = (UIProgressBar *) ui_get_element_by_tag(&default_screen, "songprogress");
    UILabel *l = (UILabel *) ui_get_element_by_tag(&default_screen, "songsize");
    if (pb) {
        pb->base.enabled = true;
        pb->value = (float)pct;
        ui_progress_bar_set_tint(pb, C2D_Color32(0, 220, 255, 255));
    }
    if (l) {
        char buf[40];
        if (total > 0) snprintf(buf, sizeof(buf), "%d%% (%d KB/s)", pct, kbps);
        else snprintf(buf, sizeof(buf), "%d KB (%d KB/s)", downloaded / 1024, kbps);
        ui_label_set_text(l, buf);
    }
    C3D_FrameBegin(0);
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(bot);
    ui_screen_draw(&default_screen);
    for (int eye = 0; begin_top_eye(eye); eye++) {
        begin_eye_layer(DEPTH_UI);
        ui_screen_draw(&default_screen_top);
        end_eye_layer();
    }
    C2D_ViewReset();
    C3D_FrameEnd(0);
}

extern void psp_log(const char *fmt, ...);

static void action_download_song(UIElement *e) {
    if (selected_online_level.song_id <= 0) return;
    if (check_song(selected_online_level.song_id)) return;

    char url[256];
    url[0] = '\0';
    if (strstr(selected_online_level.song_url, "http")) {
        strncpy(url, selected_online_level.song_url, sizeof(url) - 1);
        url[sizeof(url) - 1] = '\0';
    } else {
        char *raw = NULL;
        if (net_get_song_info(&raw, selected_online_level.song_id) > 0 && raw) {
            const char *u = strstr(raw, "~|~10~|~");
            if (u) {
                u += 8;
                const char *ue = strstr(u, "~|~");
                size_t l = ue ? (size_t)(ue - u) : strlen(u);
                if (l >= sizeof(url)) l = sizeof(url) - 1;
                memcpy(url, u, l);
                url[l] = '\0';
            }
            free(raw);
        }
    }
    if (!url[0] || !strstr(url, "http")) {
        psp_log("song: not available id=%d url=%.60s\n", selected_online_level.song_id, url);
        UILabel *l = (UILabel *) ui_get_element_by_tag(&default_screen, "songsize");
        if (l) ui_label_set_text(l, "Song not available");
        return;
    }

    mkdir(USER_SONGS_DIR, 0777);
    char dest[256];
    snprintf(dest, sizeof(dest), "%s/%d.mp3", USER_SONGS_DIR, selected_online_level.song_id);
    song_dl_start_tick = svcGetSystemTick();
    int res = net_download_file_cb(url, dest, song_dl_progress, NULL);
    psp_log("song: dl id=%d res=%d\n", selected_online_level.song_id, res);
    UIProgressBar *pb = (UIProgressBar *) ui_get_element_by_tag(&default_screen, "songprogress");
    if (pb) pb->base.enabled = false;
    UILabel *l = (UILabel *) ui_get_element_by_tag(&default_screen, "songsize");
    if (res > 0) {
        if (l) ui_label_set_text(l, "Downloaded");
        UIElement *btn = ui_get_element_by_tag(&default_screen, "downloadbtn");
        if (btn) btn->enabled = false;
    } else {
        if (l) ui_label_set_text(l, "Download failed");
    }
}
static void action_level_options(UIElement *e) {
    settingsState.lowDetailMode = !settingsState.lowDetailMode;
    if (e) e->opacity = settingsState.lowDetailMode ? 1.0f : 0.55f;
}
#endif

static UIAction actions[] = {
    {"exit", action_exit },
#ifdef __PSP__
    {"play", action_play },
    {"download", action_download_song },
    {"leveloptions", action_level_options },
#endif
    {"info", action_open_info },
    {"comments", action_open_comments },
    {"reload", action_refresh_level },
    {"deletelevel", action_delete_level },
};

void online_menu_loop() {
    new_state = 0;
    exit_flag = false;
    in_comments = false;
    in_delete = false;
    in_refresh = false;
    in_info_box = false;

    ui_load_screen(&default_screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/online_level_menu.txt");
    ui_load_screen(&default_screen_top, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/online_level_menu_top.txt");

    bg_gradient = (UIImage *) ui_get_element_by_tag(&default_screen, "gradient");
    bg_gradient_top = (UIImage *) ui_get_element_by_tag(&default_screen_top, "gradient_top");

    ui_image_set_tint(bg_gradient, C2D_Color32(50, 110, 255, 255));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(50, 110, 255, 255));

#ifdef __PSP__
    if (selected_online_level.id > 0) {
        UILabel *l;
        char buf[96];
        l = (UILabel *) ui_get_element_by_tag(&default_screen_top, "levelname");
        if (l) ui_label_set_text(l, selected_online_level.name);
        l = (UILabel *) ui_get_element_by_tag(&default_screen_top, "creatorname");
        if (l) {
            snprintf(buf, sizeof(buf), "By %s%s%s",
                selected_online_level.creator,
                selected_online_level.copied_id > 0 ? " <#80ff80>[C]</>" : "",
                selected_online_level.object_count > 40000 ? " <#ff5555>[+]</>" : "");
            ui_label_set_text(l, buf);
        }

        UIImage *glow = (UIImage *) ui_get_element_by_tag(&default_screen, "glow");
        if (glow) {
            int ds = selected_online_level.diff_sprite;
            bool is_demon = (ds == 258 || ds == 260 || ds == 262 || ds == 264 || ds == 266);
            if (selected_online_level.epic > 0)
                glow->base.y = is_demon ? 71.0f : 73.0f;
            else
                glow->base.y = is_demon ? 73.5f : 73.0f;
            if (selected_online_level.epic == 3) {
                ui_image_set_image(glow, 68, 0); // Mythic
                glow->base.enabled = true;
            } else if (selected_online_level.epic == 2) {
                ui_image_set_image(glow, 69, 0); // Legendary
                glow->base.enabled = true;
            } else if (selected_online_level.epic == 1) {
                ui_image_set_image(glow, 70, 0); // Epic
                glow->base.enabled = true;
            } else if (selected_online_level.featured > 0) {
                ui_image_set_image(glow, 72, 0); // Featured
                glow->base.enabled = true;
            } else {
                glow->base.enabled = false;
            }
        }
        UIImage *df = (UIImage *) ui_get_element_by_tag(&default_screen, "difficultyface");
        if (df) ui_image_set_image(df, selected_online_level.diff_sprite, 0);

        l = (UILabel *) ui_get_element_by_tag(&default_screen, "demontype");
        if (l) {
            const char *dt = "";
            switch (selected_online_level.diff_sprite) {
                case 260: dt = "Easy Demon"; break;
                case 262: dt = "Medium Demon"; break;
                case 258: dt = "Hard Demon"; break;
                case 264: dt = "Insane Demon"; break;
                case 266: dt = "Extreme Demon"; break;
                default: break;
            }
            ui_label_set_text(l, dt);
        }

        UIElement *ldm_btn = ui_get_element_by_tag(&default_screen, "ldmbtn");
        if (ldm_btn) {
            ldm_btn->enabled = (selected_online_level.has_ldm != 0 || selected_online_level.object_count > 35000);
            ldm_btn->opacity = settingsState.lowDetailMode ? 1.0f : 0.55f;
        }

        l = (UILabel *) ui_get_element_by_tag(&default_screen, "v22warn");
        if (l) {
            if (selected_online_level.game_version > 21)
                ui_label_set_text(l, "<#ff6666>GD 2.2 Level - May not work!</>");
            else
                ui_label_set_text(l, "");
        }
        UIElement *spb = ui_get_element_by_tag(&default_screen, "songprogress");
        if (spb) spb->enabled = false;

        l = (UILabel *) ui_get_element_by_tag(&default_screen, "downloadcount");
        if (l) {
            int n = selected_online_level.downloads;
            if (n >= 1000000) snprintf(buf, sizeof(buf), "%.1fM", n / 1000000.f);
            else if (n >= 10000) snprintf(buf, sizeof(buf), "%dK", n / 1000);
            else snprintf(buf, sizeof(buf), "%d", n);
            ui_label_set_text(l, buf);
        }
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "likecount");
        if (l) {
            int n = selected_online_level.likes;
            if (n >= 1000000) snprintf(buf, sizeof(buf), "%.1fM", n / 1000000.f);
            else if (n >= 10000) snprintf(buf, sizeof(buf), "%dK", n / 1000);
            else snprintf(buf, sizeof(buf), "%d", n);
            ui_label_set_text(l, buf);
        }
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "length");
        if (l) ui_label_set_text(l, selected_online_level.length);
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "levelid");
        if (l) { snprintf(buf, sizeof(buf), "<#78aaf0>ID: %d</>", selected_online_level.id); ui_label_set_text(l, buf); }

        // Load saved progress for this online level
        {
            char save_name[64];
            LevelData ld;
            snprintf(save_name, sizeof(save_name), "%d.gmd", selected_online_level.id);
            peek_level_progress(save_name, &ld);
            UIProgressBar *np = (UIProgressBar *) ui_get_element_by_tag(&default_screen, "normalprogress");
            UILabel *npv = (UILabel *) ui_get_element_by_tag(&default_screen, "normalprogressvalue");
            UIProgressBar *pp = (UIProgressBar *) ui_get_element_by_tag(&default_screen, "practiceprogress");
            UILabel *ppv = (UILabel *) ui_get_element_by_tag(&default_screen, "practiceprogressvalue");
            if (np) { np->value = (float)ld.normal_progress; ui_progress_bar_set_tint(np, C2D_Color32(0, 255, 0, 255)); }
            if (npv) { snprintf(buf, sizeof(buf), "%d%%", ld.normal_progress); ui_label_set_text(npv, buf); }
            if (pp) { pp->value = (float)ld.practice_progress; ui_progress_bar_set_tint(pp, C2D_Color32(0, 255, 255, 255)); }
            if (ppv) { snprintf(buf, sizeof(buf), "%d%%", ld.practice_progress); ui_label_set_text(ppv, buf); }

            // User coin slots under difficulty face
            static const char *ctags[3] = { "usercoin_1", "usercoin_2", "usercoin_3" };
            bool got[3] = { ld.coin1, ld.coin2, ld.coin3 };
            int ncoins = selected_online_level.coins;
            if (ncoins < 0) ncoins = 0; else if (ncoins > 3) ncoins = 3;
            for (int ci = 0; ci < 3; ci++) {
                UIImage *cimg = (UIImage *) ui_get_element_by_tag(&default_screen, ctags[ci]);
                if (!cimg) continue;
                if (ci < ncoins) {
                    cimg->base.enabled = true;
                    if (selected_online_level.verified_coins) {
                        ui_image_set_tint(cimg, got[ci] ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(140, 140, 140, 255));
                    } else {
                        ui_image_set_tint(cimg, got[ci] ? USER_COIN_UNRATED_TINT : USER_COIN_UNRATED_EMPTY_TINT);
                    }
                } else {
                    cimg->base.enabled = false;
                }
            }
        }

        l = (UILabel *) ui_get_element_by_tag(&default_screen, "songname");
        if (l) ui_label_set_text(l, selected_online_level.song_name);
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "songartist");
        if (l) { snprintf(buf, sizeof(buf), "By: %s", selected_online_level.song_artist); ui_label_set_text(l, buf); }
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "songid");
        if (l) { snprintf(buf, sizeof(buf), "ID: %d", selected_online_level.song_id); ui_label_set_text(l, buf); }
        l = (UILabel *) ui_get_element_by_tag(&default_screen, "songsize");
        UIElement *dl_btn = ui_get_element_by_tag(&default_screen, "downloadbtn");
        if (selected_online_level.song_id <= 0 || check_song(selected_online_level.song_id)) {
            if (l) ui_label_set_text(l, selected_online_level.song_id > 0 ? "Downloaded" : "Official");
            if (dl_btn) dl_btn->enabled = false;
        } else {
            if (l) { snprintf(buf, sizeof(buf), "Size: %s", selected_online_level.song_size); ui_label_set_text(l, buf); }
            if (dl_btn) dl_btn->enabled = true;
        }
    }
#endif

    if (!playing_menu_loop) {
        play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
        playing_menu_loop = true;
    }

    set_fade_status(FADE_STATUS_IN);
    while (aptMainLoop()) {
        hidScanInput();

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;
        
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
            if(in_info_box) online_level_infobox_draw_bot();
            if(in_comments) online_comments_draw();
            if(in_delete) delete_level_draw_bot();
            if(in_refresh) refresh_level_draw_bot();

            change_blending(true);
            draw_touch_effect();
            change_blending(false);
            
            // Top screen, drawn once per eye when 3D is on
            for (int eye = 0; begin_top_eye(eye); eye++) {
                draw_fade();

                begin_eye_layer(DEPTH_UI);
                ui_screen_draw(&default_screen_top);
                end_eye_layer();

                begin_eye_layer(DEPTH_POPUP);
                if(in_info_box) online_level_infobox_draw_top();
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
            game_state = STATE_SAVED_LEVELS;
            break;
        }

        if (!in_info_box && !in_comments && !in_delete && !in_refresh) ui_screen_update(&default_screen, &touch);

        if (in_info_box)
        {
            int returned = online_level_infobox_loop();
            if (returned)
            {
                in_info_box = false;
            }
        }

        if (in_comments)
        {
            int returned = online_comments_loop();
            if (returned)
            {
                in_comments = false;
            }
        }
        if (in_delete)
        {
            int returned = delete_level_loop();
            if (returned)
            {
                in_delete = false;
            }
        }
        if (in_refresh)
        {
            int returned = refresh_level_loop();
            if (returned)
            {
                in_refresh = false;
            }
        }
    }
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    
    ui_unload_screen(&default_screen);
    ui_unload_screen(&default_screen_top);
}
