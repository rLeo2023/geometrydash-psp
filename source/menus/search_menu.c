#include <3ds.h>
#include <citro2d.h>
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_image.h"
#include "main.h"
#include "graphics.h"

#include "generic_disclaimer.h"
#include "search_menu.h"
// #include "server_switcher.h"
#include "search_filters.h"
#include "clear_search_filters.h"
#include "song_filter.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_textbox.h"
#include "menus/components/ui_button.h"
#include "utils/keyboard.h"
#include "utils/network.h"
#include <stdlib.h>
#include <string.h>

bool online_search_mode = false;
bool online_search_dirty = true;
int online_search_type = 6;
char online_search_query[64] = "";
int online_search_page = 0;
char online_search_diff[16] = "-";
int online_search_demon_filter = 0;

static bool demon_mode = false;
static int selected_diff = 0; // 0=none, -1=NA, 1..5=Easy..Insane, -2=Demon, -3=Auto

static int new_state = 0;
static bool in_disclaimer = false;
static bool in_server_switcher = false;
static bool in_filters = false;
static bool in_clear_search_filters = false;
static bool exit_flag = false;

static UIImage *bg_gradient;
static UIImage *bg_gradient_top;

static void action_exit(UIElement *e) {
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

void action_open_disclaimer(UIElement* e) {
    in_disclaimer = true;
    disclaimer_init();
}

void action_open_server_switcher(UIElement* e) {
#ifdef __PSP__
    net_open_wifi_dialog();
#endif
}

void action_open_filters(UIElement* e) {
    in_filters = true;
    search_filters_init();
}

void action_clear_filters(UIElement* e) {
    in_clear_search_filters = true;
    clear_search_filters_init();
}

static void start_online_search(int type, const char *query) {
    online_search_mode = true;
    online_search_dirty = true;
    online_search_type = type;
    online_search_page = 0;
    if (query) {
        strncpy(online_search_query, query, sizeof(online_search_query) - 1);
        online_search_query[sizeof(online_search_query) - 1] = '\0';
    } else {
        online_search_query[0] = '\0';
    }
    new_state = STATE_SAVED_LEVELS;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_search(UIElement *e) {
    UITextbox *tb = (UITextbox *) ui_get_element_by_tag(&default_screen, "searchbox");
    start_online_search(0, tb ? tb->text : "");
}
static void action_featured(UIElement *e)  { start_online_search(6, ""); }
static void action_downloads(UIElement *e) { start_online_search(1, ""); }
static void action_likes(UIElement *e)     { start_online_search(2, ""); }
static void action_trending(UIElement *e)  { start_online_search(3, ""); }
static void action_recent(UIElement *e)    { start_online_search(4, ""); }
static void action_magic(UIElement *e)     { start_online_search(7, ""); }

static void update_diff_visuals(void) {
    static const char *tags[8] = {
        "diff_na", "diff_1", "diff_2", "diff_3", "diff_4", "diff_5", "diff_demon", "diff_auto"
    };
    static const int vals[8] = { -1, 1, 2, 3, 4, 5, -2, -3 };
    static const int normal_faces[5] = { 252, 253, 254, 255, 256 };
    static const int demon_faces[5]  = { 259, 261, 257, 263, 265 };
    for (int i = 0; i < 8; i++) {
        UIElement *el = ui_get_element_by_tag(&default_screen, tags[i]);
        if (!el) continue;
        if (i >= 1 && i <= 5) {
            ui_button_set_image((UIButton *)el, demon_mode ? demon_faces[i - 1] : normal_faces[i - 1], 0);
        }
        bool active = false;
        if (demon_mode) {
            if (i == 6) active = true;
            else if (i >= 1 && i <= 5) active = (online_search_demon_filter == i);
        } else {
            active = (selected_diff == vals[i]);
        }
        el->opacity = active ? 1.0f : 0.45f;
    }
    if (demon_mode) {
        snprintf(online_search_diff, sizeof(online_search_diff), "-2");
    } else if (selected_diff != 0) {
        snprintf(online_search_diff, sizeof(online_search_diff), "%d", selected_diff);
    } else {
        snprintf(online_search_diff, sizeof(online_search_diff), "-");
    }
}

static void toggle_diff(int v) {
    if (v == -2) {
        demon_mode = !demon_mode;
        if (!demon_mode) { selected_diff = 0; online_search_demon_filter = 0; }
        else { selected_diff = -2; }
    } else if (demon_mode && v >= 1 && v <= 5) {
        online_search_demon_filter = (online_search_demon_filter == v) ? 0 : v;
    } else {
        demon_mode = false;
        online_search_demon_filter = 0;
        selected_diff = (selected_diff == v) ? 0 : v;
    }
    update_diff_visuals();
}

static void action_clear_text(UIElement *e) {
    UITextbox *tb = (UITextbox *) ui_get_element_by_tag(&default_screen, "searchbox");
    if (tb) tb->text[0] = '\0';
}
static void action_diff_na(UIElement *e)    { toggle_diff(-1); }
static void action_diff_1(UIElement *e)     { toggle_diff(1); }
static void action_diff_2(UIElement *e)     { toggle_diff(2); }
static void action_diff_3(UIElement *e)     { toggle_diff(3); }
static void action_diff_4(UIElement *e)     { toggle_diff(4); }
static void action_diff_5(UIElement *e)     { toggle_diff(5); }
static void action_diff_demon(UIElement *e) { toggle_diff(-2); }
static void action_diff_auto(UIElement *e)  { toggle_diff(-3); }

static UIAction actions[] = {
    {"exit", action_exit },
    {"disclaimer", action_open_disclaimer },
    {"serverswitcher", action_open_server_switcher },
    {"openfilters", action_open_filters },
    {"clearfilters", action_clear_filters },
    {"search", action_search },
    {"clear_text", action_clear_text },
    {"featured", action_featured },
    {"downloads", action_downloads },
    {"likes", action_likes },
    {"trending", action_trending },
    {"recent", action_recent },
    {"magic", action_magic },
    {"diff_na", action_diff_na },
    {"diff_1", action_diff_1 },
    {"diff_2", action_diff_2 },
    {"diff_3", action_diff_3 },
    {"diff_4", action_diff_4 },
    {"diff_5", action_diff_5 },
    {"diff_demon", action_diff_demon },
    {"diff_auto", action_diff_auto },
};

void search_menu_loop() {

    exit_flag = false;
    new_state = 0;

    ui_load_screen(&default_screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/search_menu.txt");
    bg_gradient = (UIImage *) ui_get_element_by_tag(&default_screen, "gradient");
    ui_load_screen(&default_screen_top, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/search_menu_top.txt");
    bg_gradient_top = (UIImage *) ui_get_element_by_tag(&default_screen_top, "gradient_top");

    ui_image_set_tint(bg_gradient, C2D_Color32(50, 110, 255, 255));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(50, 110, 255, 255));
    update_diff_visuals();


    set_fade_status(FADE_STATUS_IN);

    while (aptMainLoop()) {
        hidScanInput();

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;

        if (!in_disclaimer && !in_server_switcher && !in_clear_search_filters && !in_filters) {
            ui_screen_update(&default_screen, &touch);
#ifdef __PSP__
            if (hidKeysDown() & KEY_X) { // Triangle opens PSP OSK directly
                UITextbox *tb = (UITextbox *) ui_get_element_by_tag(&default_screen, "searchbox");
                if (tb) read_text(tb->text, tb->title, tb->character_limit);
            }
#endif
        }

        if (in_filters) {
            int returned = search_filters_loop();
            if (returned) {
                in_filters = false;
            }
        }
        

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
            
            if (in_disclaimer) {
                int returned = disclaimer_loop();
                if (returned) {
                    in_disclaimer = false;
                }
            }

            if (in_clear_search_filters) {
                int returned = clear_search_filters_loop();
                if (returned) {
                    in_clear_search_filters = false;
                }
            }
            
            if (in_filters) search_filters_draw();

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
            game_state = STATE_CREATOR_MENU;
            break;
        }
    }
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    
    ui_unload_screen(&default_screen);
    ui_unload_screen(&default_screen_top);
}
