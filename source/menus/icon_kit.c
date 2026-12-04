#include <3ds.h>
#include <citro2d.h>
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "math_helpers.h"
#include "menus/components/ui_list.h"
#include "menus/components/ui_window.h"
#include "menus/components/ui_textbox.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_button.h"
#include "menus/components/ui_icon.h"
#include "menus/components/ui_label.h"
#include "save/saving.h"
#include "fonts/bigFont.h"
#include "main.h"
#include "easing.h"
#include "color_channels.h"
#include "mp3_player.h"
#include "graphics.h"
#include "icon_kit.h"
#include "level/main_levels.h"

#include "palette_kit.h"

#include "save/config.h"

#ifdef __PSP__
#include "../../psp/src/psp_port.h"
#endif

static UIImage *bg_gradient = NULL;
static UIImage *bg_gradient_top = NULL;

static UIWindow *bg_window = NULL;

static bool exit_flag = false;

static int gamemode_page = 0;

// Page handling 

static int current_cube_page = 0;
static int current_ship_page = 0;
static int current_ball_page = 0;
static int current_ufo_page  = 0;
static int current_wave_page = 0;
static int current_trail_page = 0;
#ifdef __PSP__
static int current_robot_page = 0;
static int current_spider_page = 0;
#endif

static int last_displayed_gamemode = 0;

int selected_cube = 1;
int selected_ship = 1;
int selected_ball = 1;
int selected_ufo  = 1;
int selected_wave = 1;
int selected_trail = 1;
#ifdef __PSP__
int selected_robot = 1;
int selected_spider = 1;
#endif

int selected_p1 = 0;
int selected_p2 = 0;
int selected_glow = 0;

bool player_glow_enabled = false;

static const int gamemode_icon_count[ICON_KIT_PAGES] = {
    ICON_COUNT_PLAYER,
    ICON_COUNT_SHIP,
    ICON_COUNT_PLAYER_BALL,
    ICON_COUNT_BIRD,
    ICON_COUNT_DART,
    TRAIL_COUNT,
#ifdef __PSP__
    ICON_COUNT_ROBOT,
    ICON_COUNT_SPIDER,
#endif
};

static int *current_pages[ICON_KIT_PAGES] = {
    &current_cube_page,
    &current_ship_page,
    &current_ball_page,
    &current_ufo_page,
    &current_wave_page,
    &current_trail_page,
#ifdef __PSP__
    &current_robot_page,
    &current_spider_page,
#endif
};

static UIButton *gamemode_btns[ICON_KIT_PAGES];

// the pages' buttons left to right (L and R go along them)
#ifdef __PSP__
static const int page_order[ICON_KIT_PAGES] = { 0, 1, 2, 3, 4, ROBOT, SPIDER, TRAIL };
#else
static const int page_order[ICON_KIT_PAGES] = { 0, 1, 2, 3, 4, TRAIL };
#endif

int *current_icons[ICON_KIT_PAGES] = {
    &selected_cube,
    &selected_ship,
    &selected_ball,
    &selected_ufo,
    &selected_wave,
    &selected_trail,
#ifdef __PSP__
    &selected_robot,
    &selected_spider,
#endif
};

int *current_colors[3] = {
    &selected_p1,
    &selected_p2,
    &selected_glow
};


static const int button_images[ICON_KIT_PAGES] = {
    341, // cube
    351, // ship
    325, // ball
    327, // ufo
    329, // wave
    355, // trail (kept as-is)
#ifdef __PSP__
    349, // robot (kept as-is)
    353, // spider (gj_spiderBtn_off; 355 was gj_streakBtn, the trail's)
#endif
};
static int icon_counter = 1;

static bool in_palette_kit = false;

static void set_icon_index(UIElement *e) {
    int new_index = (*current_pages[gamemode_page] * ICONS_PER_PAGE) + icon_counter;
    if (new_index < gamemode_icon_count[gamemode_page]) {
        e->enabled = true;
        ui_icon_set_gamemode_index((UIIcon *) e, gamemode_page, new_index);
        icon_counter++;
    } else {
        e->enabled = false;
    }
}

static void set_trail_index(UIElement *e) {
    int new_index = icon_counter;
    if (new_index < gamemode_icon_count[gamemode_page]) {
        e->enabled = true;
        ui_icon_set_gamemode_index((UIIcon *) e, gamemode_page, new_index);
        icon_counter++;
    } else {
        e->enabled = false;
    }
}

static void disable_all_icon_buttons() {
    icon_counter = (gamemode_page == TRAIL ? 0 : 1);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "cube"), button_images[0], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "ship"), button_images[1], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "ball"), button_images[2], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "ufo"),  button_images[3], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "dart"), button_images[4], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "trail"), button_images[TRAIL], 0);
#ifdef __PSP__
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "robot"), button_images[ROBOT], 0);
    ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "spider"), button_images[SPIDER], 0);
#endif
}

static void set_cube_page(UIElement *e) {
    gamemode_page = 0;
    last_displayed_gamemode = 0;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[0] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void set_ship_page(UIElement *e) {
    gamemode_page = 1;
    last_displayed_gamemode = 1;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[1] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void set_ball_page(UIElement *e) {
    gamemode_page = 2;
    last_displayed_gamemode = 2;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[2] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void set_ufo_page(UIElement *e) {
    gamemode_page = 3;
    last_displayed_gamemode = 3;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[3] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void set_wave_page(UIElement *e) {
    gamemode_page = 4;
    last_displayed_gamemode = 4;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[4] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

#ifdef __PSP__
static void set_robot_page(UIElement *e) {
    gamemode_page = ROBOT;
    last_displayed_gamemode = ROBOT;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[ROBOT] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index);
}

static void set_spider_page(UIElement *e) {
    gamemode_page = SPIDER;
    last_displayed_gamemode = SPIDER;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[SPIDER] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index);
}
#endif

static void set_trail_page(UIElement *e) {
    gamemode_page = TRAIL;
    disable_all_icon_buttons();
    ui_button_set_image((UIButton *) e, button_images[TRAIL] + 1, 0);
    ui_run_func_on_tag(&default_screen, "icon", set_trail_index); 
}

static void action_exit(UIElement* e) {
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

static void move_index_left(UIElement* e) {
    *current_pages[gamemode_page] -= 1;
    if (*current_pages[gamemode_page] < 0) {
        *current_pages[gamemode_page] = (gamemode_icon_count[gamemode_page] - 2) / ICONS_PER_PAGE;
    }
    icon_counter = (gamemode_page == TRAIL ? 0 : 1);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void move_index_right(UIElement* e) {
    *current_pages[gamemode_page] += 1;
    if ((*current_pages[gamemode_page] * ICONS_PER_PAGE) + 1 >= gamemode_icon_count[gamemode_page]) {
        *current_pages[gamemode_page] = 0;
    }
    icon_counter = (gamemode_page == TRAIL ? 0 : 1);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void action_icon_selected(UIElement *e) {
    *current_icons[((UIIcon *) e)->gamemode] = ((UIIcon *) e)->index;
    icon_counter = (gamemode_page == TRAIL ? 0 : 1);
    ui_run_func_on_tag(&default_screen, "icon", set_icon_index); 
}

static void action_open_palette_kit(UIElement* e) {
    in_palette_kit = true;
    palette_kit_init();
}

static UIAction actions[] = {
    {"exit", action_exit},
    {"action_cube", set_cube_page },
    {"action_ship", set_ship_page },
    {"action_ball", set_ball_page },
    {"action_ufo",  set_ufo_page },
    {"action_dart", set_wave_page },
    {"action_trail", set_trail_page },
#ifdef __PSP__
    {"action_robot", set_robot_page },
    {"action_spider", set_spider_page },
#endif
    {"icons_left", move_index_left },
    {"icons_right", move_index_right },
    {"icon_selected", action_icon_selected },
    {"palette", action_open_palette_kit }
};

static UIAction actions_top[] = {

};

void icon_kit_loop() {
    exit_flag = false;
    ui_load_screen(&default_screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/icon_kit.txt");
    ui_load_screen(&default_screen_top, actions_top, sizeof(actions_top) / sizeof(actions_top[0]), "romfs:/menus/icon_kit_top.txt");
    
    // Set bg color
    bg_gradient = (UIImage *) ui_get_element_by_tag(&default_screen, "gradient");
    bg_window = (UIWindow *) ui_get_element_by_tag(&default_screen, "bg_window");

    bg_gradient_top = (UIImage *) ui_get_element_by_tag(&default_screen_top, "gradient");
    
    ui_image_set_tint(bg_gradient, C2D_Color32(167, 167, 167, 255));
    ui_window_set_tint(bg_window, C2D_Color32(0, 0, 0, 64));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(167, 167, 167, 255));

    set_cube_page(ui_get_element_by_tag(&default_screen, "cube"));

    char stars[32];
    snprintf(stars, sizeof(stars), "%d", total_stars);
    
    char coins[32];
    snprintf(coins, sizeof(coins), "%d", total_coins);

    ui_label_set_text((UILabel *) ui_get_element_by_tag(&default_screen_top, "star_text"), stars);
    ui_label_set_text((UILabel *) ui_get_element_by_tag(&default_screen_top, "secretcoins_text"), coins);

    update_player_colors();
    set_fade_status(FADE_STATUS_IN);
#ifdef __PSP__
    robots_sheet_need(true);
    spiders_sheet_need(true);
#endif

    if (!playing_menu_loop) {
        play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
        playing_menu_loop = true;
    }

    memset(gamemode_btns, 0, sizeof(gamemode_btns));
    gamemode_btns[0] = (UIButton *) ui_get_element_by_tag(&default_screen, "cube");
    gamemode_btns[1] = (UIButton *) ui_get_element_by_tag(&default_screen, "ship");
    gamemode_btns[2] = (UIButton *) ui_get_element_by_tag(&default_screen, "ball");
    gamemode_btns[3] = (UIButton *) ui_get_element_by_tag(&default_screen, "ufo");
    gamemode_btns[4] = (UIButton *) ui_get_element_by_tag(&default_screen, "dart");
    gamemode_btns[5] = (UIButton *) ui_get_element_by_tag(&default_screen, "trail");
#ifdef __PSP__
    gamemode_btns[ROBOT] = (UIButton *) ui_get_element_by_tag(&default_screen, "robot");
    // the spider page's button too: page_order walks all ICON_KIT_PAGES and
    // writes btn->keyBinds, so leaving this one unset wrote through garbage
    gamemode_btns[SPIDER] = (UIButton *) ui_get_element_by_tag(&default_screen, "spider");
#endif

    while (aptMainLoop()) {
        hidScanInput();

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;

        int at = 0;
        for(int i = 0; i < ICON_KIT_PAGES; i++){
            if (page_order[i] == gamemode_page) at = i;
        }
        for(int i = 0; i < ICON_KIT_PAGES; i++){
            int pi = page_order[i];
            // a page whose button the layout doesn't have (or that failed to
            // be found) must not be written through: that was a hard crash
            if (pi < 0 || pi >= ICON_KIT_PAGES) continue;
            UIButton *btn = gamemode_btns[pi];
            if (!btn || btn->base.type != UI_BUTTON) continue;
            btn->keyBinds = 0;
            if(i == at - 1){
                btn->keyBinds |= KEY_L | KEY_ZL;
            } else if(i == at + 1){
                btn->keyBinds |= KEY_R | KEY_ZR;
            }
        }

        if (!in_palette_kit) ui_screen_update(&default_screen, &touch);
        ui_screen_update(&default_screen_top, &touch);
        // Frees a render target, so keep it out of the frame below
        update_stereo_target();

        do {
            update_touch_effect(DT);
            
            bool glow_enabled = (player_glow_enabled || ((p1_color.r | p1_color.g | p1_color.b) == 0));
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            
            // Bottom screen
            C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
            C2D_SceneBegin(bot);
            draw_fade();

            ui_screen_draw(&default_screen);
            if (in_palette_kit) {
                int returned = palette_kit_loop();
                if (returned) {
                    in_palette_kit = false;
                }
            }

            change_blending(true);
            draw_touch_effect();
            change_blending(false);

            // Top screen, drawn once per eye when 3D is on
            for (int eye = 0; begin_top_eye(eye); eye++) {
                begin_eye_layer(DEPTH_UI);
                ui_screen_draw(&default_screen_top);
                end_eye_layer();

                // Let the icon float above everything else
                begin_eye_layer(DEPTH_POPUP);
                float icon_y = 120, icon_scale = 2.f;
#ifdef __PSP__
                // one merged screen: the icon up top, over the gamemode row (phone layout)
                if (psp_menu_merged) { icon_y = 52; icon_scale = 1.4f; }
#endif
#ifdef __PSP__
                if (last_displayed_gamemode == ROBOT) {
                    // running in place
                    static float robot_t;
                    u8 anim = ROBOT_ANIM_RUN;
                    robot_t += DT;
                    spawn_robot_at(200, icon_y, 0, 0, 0, icon_scale,
                        C2D_Color32(p1_color.r, p1_color.g, p1_color.b, 255),
                        C2D_Color32(p2_color.r, p2_color.g, p2_color.b, 255),
                        C2D_Color32(glow_color.r, glow_color.g, glow_color.b, 255),
                        glow_enabled, &anim, robot_t, 0.f);
                } else if (last_displayed_gamemode == SPIDER) {
                    // the spider isn't in icons[] (that's the 5 original
                    // gamemodes): spawn_icon_at read past its end
                    static float spider_t;
                    u8 anim = SPIDER_ANIM_IDLE;
                    spider_t += DT;
                    spawn_spider_at(200, icon_y, 0, 0, 0, icon_scale,
                        C2D_Color32(p1_color.r, p1_color.g, p1_color.b, 255),
                        C2D_Color32(p2_color.r, p2_color.g, p2_color.b, 255),
                        C2D_Color32(glow_color.r, glow_color.g, glow_color.b, 255),
                        glow_enabled, &anim, spider_t);
                } else
#endif
                spawn_icon_at(
                    last_displayed_gamemode, *current_icons[last_displayed_gamemode], glow_enabled, 200, icon_y, 0, 0, 0, icon_scale,
                    C2D_Color32(p1_color.r, p1_color.g, p1_color.b, 255),
                    C2D_Color32(p2_color.r, p2_color.g, p2_color.b, 255),
                    C2D_Color32(glow_color.r, glow_color.g, glow_color.b, 255)
                );
                end_eye_layer();
            }
            C2D_ViewReset();
            C3D_FrameEnd(0);
        } while (handle_fading());

        if (exit_flag) {
            cfg_save();
#ifdef __PSP__
            robots_sheet_need(false);
            spiders_sheet_need(false);
#endif
            game_state = STATE_MAIN_MENU;
            break;
        }
    }
    
    ui_unload_screen(&default_screen);
    ui_unload_screen(&default_screen_top);
    
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
}