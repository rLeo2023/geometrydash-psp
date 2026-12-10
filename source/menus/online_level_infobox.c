#include <3ds.h>
#include <citro2d.h>
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_label.h"
#include "menus/search_menu.h"
#include "utils/i18n.h"
#include "save/saving.h"
#include <stdio.h>

static bool yes_exit = false;

static UIScreen screen = {
    .isBottom = true
};
static UIScreen screen_top = {
};

void exit_online_level_infobox(UIElement* e) {
    yes_exit = true;
}

static UIAction actions[] = {
    { "exit", exit_online_level_infobox },
};

void online_level_infobox_init() {
    ui_load_screen(&screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/online_level_info_pop_up.txt");
    ui_screen_open(&screen, ANIM_ZOOM);

    ui_load_screen(&screen_top, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/online_level_info_pop_up_top.txt");
    ui_screen_open(&screen_top, ANIM_ZOOM);

#ifdef __PSP__
    if (selected_online_level.id > 0) {
        char save_name[64], buf[128];
        LevelData ld;
        snprintf(save_name, sizeof(save_name), "%d.gmd", selected_online_level.id);
        peek_level_progress(save_name, &ld);

        UILabel *l;
        l = (UILabel *) ui_get_element_by_tag(&screen, "totalattempts");
        if (l) {
            snprintf(buf, sizeof(buf), "<#40e348>%s</>: %d", tr("Total Attempts"), ld.attempts);
            ui_label_set_text(l, buf);
        }
        l = (UILabel *) ui_get_element_by_tag(&screen, "totaljumps");
        if (l) {
            snprintf(buf, sizeof(buf), "<#60abef>%s</>: %d", tr("Total Jumps"), ld.jumps);
            ui_label_set_text(l, buf);
        }
        l = (UILabel *) ui_get_element_by_tag(&screen, "normalprogressvalue");
        if (l) {
            snprintf(buf, sizeof(buf), "<#ff00ff>%s</>: %d%%", tr("Normal"), ld.normal_progress);
            ui_label_set_text(l, buf);
        }
        l = (UILabel *) ui_get_element_by_tag(&screen, "practiceprogressvalue");
        if (l) {
            snprintf(buf, sizeof(buf), "<#ffa54b>%s</>: %d%%", tr("Practice"), ld.practice_progress);
            ui_label_set_text(l, buf);
        }
    }
#endif

    yes_exit = false;
}

int online_level_infobox_loop() {
    if (yes_exit) {
        ui_unload_screen(&screen);
        ui_unload_screen(&screen_top);
        return true;
    }

    UIInput touch;
    touchPosition touchPos;
    hidTouchRead(&touchPos);
    touch.touchPosition = touchPos;
    touch.did_something = false;
    touch.interacted = false;
    ui_screen_update(&screen, &touch);
    ui_screen_update(&screen_top, &touch);

    return false;
}

void online_level_infobox_draw_top() {
    ui_screen_draw(&screen_top);
}

void online_level_infobox_draw_bot() {
    ui_screen_draw(&screen);
}