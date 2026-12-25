#pragma once

#include <backend/apploader/apploader.h>
#include "lvgl.h"
#include "client.h"

#include "lv_sdl_img.h"
#include "apps.controller.h"

typedef struct app_fonts_t app_fonts_t;

lv_obj_t *appitem_view(apps_fragment_t *controller, lv_obj_t *parent);

/** Height taken by the name of the app, below its cover */
lv_coord_t appitem_title_height(lv_obj_t *obj);

void appitem_style_init(appitem_styles_t *style);

void appitem_style_deinit(appitem_styles_t *style);