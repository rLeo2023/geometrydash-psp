#include "menus/components/ui_button.h"
#include "menus/core/common_setters.h"
#include "menus/core/ui_element.h"
#include <citro2d.h>
#include "ui_icon.h"
#include "menus/core/ui_screen.h"
#include "menus/core/ui_props.h"
#include "graphics.h"
#include "color_channels.h"

#include "menus/icon_kit.h"

#define FIRST_TRAIL_ID 27

static void ui_icon_update(UIElement* e, UIInput* touch, UITransform *transform) {
    ui_button_update(e, touch, transform);
}

static void ui_icon_draw(UIElement* e, UITransform *transform) {
    UIIcon *icon = (UIIcon *) e;
    UIButton *button = (UIButton *) e;

    if (icon->gamemode == GAMEMODE_SHIP) transform->y -= 4;

    u32 color1 = icon->player_color ? C2D_Color32(p1_color.r, p1_color.g, p1_color.b, 255)
                                    : C2D_Color32(175, 175, 175, 255);
    u32 color2 = icon->player_color ? C2D_Color32(p2_color.r, p2_color.g, p2_color.b, 255)
                                    : C2D_Color32(255, 255, 255, 255);

    if (icon->gamemode == TRAIL) {
        C2D_Sprite spr = { 0 };
        C2D_SpriteFromSheet(&spr, ui_2_sheet, FIRST_TRAIL_ID + icon->index);
        C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
        C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
        C2D_SpriteSetPos(&spr, transform->x, transform->y);
        C2D_SpriteSetScale(&spr, transform->scaleX,  transform->scaleY);
        C2D_DrawSprite(&spr);
#ifdef __PSP__
    } else if (icon->gamemode == ROBOT) {
        // standing: the run's first pose
        u8 anim = ROBOT_ANIM_RUN;
        spawn_robot_id_at(icon->index, transform->x, transform->y, 0, 0, 0, transform->scaleX,
            color1, color2, color1, false, &anim, 0, 0.f);
    } else if (icon->gamemode == SPIDER) {
        // standing: the idle pose
        u8 anim = SPIDER_ANIM_IDLE;
        spawn_spider_id_at(icon->index, transform->x, transform->y, 0, 0, 0, transform->scaleX,
            color1, color2, color1, false, &anim, 0);
#endif
    } else {
        spawn_icon_at(
            icon->gamemode,
            icon->index,
            false,
            transform->x, transform->y,
            0,
            0,
            0,
            transform->scaleX,
            color1,
            color2,
            0
        );
    }

    if (icon->isSelected) {
        C2D_SpriteSetCenter(&button->image.sprite, 0.5f, 0.5f);
        C2D_SpriteSetPos(&button->image.sprite, transform->x, transform->y);
        C2D_SpriteSetScale(&button->image.sprite, transform->scaleX, transform->scaleY);
        C2D_DrawSprite(&button->image.sprite);
    }
}

static void ui_icon_destroy(UIElement *e) {
    if (e) {
        free(e);
        e = NULL;
    }
}

void ui_icon_set_gamemode_index(UIIcon*e, int gamemode, int index) {
    if (!e) return;

    e->isSelected = *current_icons[gamemode] == index,
    e->gamemode = gamemode;
    e->index = index;
}

UIIcon *ui_create_icon(const UIContext *ctx) {
    UIIcon *e = malloc(sizeof(UIIcon));

    if (!e) return NULL;

    UIButton *button = (UIButton *) e;

    memset(e, 0, sizeof(UIIcon));
    button->base.type = UI_ICON;
    button->base.enabled = true;

    button->base.update = ui_icon_update;
    button->base.draw = ui_icon_draw;
    button->base.destroy = ui_icon_destroy;

    button->base.modify_transform = ui_button_modify_transform;

    ui_element_apply_default_properties(&button->base, ctx);
    
    button->hoverScale = 1;
    button->hoverFactor = 1;

    C2D_SpriteFromSheet(&button->image.sprite, ui_sheet, 175);
    C3D_TexSetFilter(button->image.sprite.image.tex, GPU_LINEAR, GPU_LINEAR);

    return e;
}

UIElement *ui_create_icon_from_props(const UIContext *ctx, const UIPropertyList *props) {
    UIIcon *icon = ui_create_icon(ctx);

    if (!icon) return NULL;

    UIButton *button = (UIButton *) icon;

    ui_element_apply_properties(&button->base, ctx, props);

    ui_element_set_size(&button->base, 30, 30);
    
    button->hoverFactor = ui_prop_float(props, "hoverFactor", 1);    

    ui_icon_set_gamemode_index(icon, 
        ui_prop_int(props, "gamemode", 0), 
        ui_prop_int(props, "id", 0));

    return &button->base;
}