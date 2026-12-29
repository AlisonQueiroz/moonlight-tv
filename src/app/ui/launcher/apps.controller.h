#pragma once

#include "lvgl.h"
#include "coverloader.h"
#include "backend/apploader/apploader.h"
#include "uuidstr.h"

typedef struct app_t app_t;

typedef struct {
    lv_style_t cover;
    lv_style_t btn;
    lv_style_transition_dsc_t tr_pressed;
    lv_style_transition_dsc_t tr_released;
    lv_img_dsc_t fav_indicator_src;
    lv_img_dsc_t defcover_src;
} appitem_styles_t;


typedef struct {
    lv_fragment_t base;
    app_t *global;
    uuidstr_t uuid;

    int def_app;
    bool def_app_launched;

    bool show_hidden_apps;

    apploader_t *apploader;
    coverloader_t *coverloader;
    apploader_cb_t apploader_cb;

    apploader_list_t *apploader_apps;
    /* What the grid shows: apps of the selected group, names borrowed from apploader_apps */
    apploader_list_t *grid_apps;
    char **groups;
    char *selected_group;
    /* Labels of the tabs: groups, then search */
    const char **tab_labels;
    uint16_t group_count;
    /* While searching, the grid shows matching apps of all groups instead */
    bool searching;
    char search_query[32];
    const char *apploader_error;

    lv_obj_t *grouptabs;
    lv_obj_t *searchbox, *searchkeys;
    lv_obj_t *applist, *appload, *apperror;
    lv_obj_t *errortitle, *errorhint, *errordetail;
    lv_obj_t *actions;

    lv_obj_t *quit_progress;
    /* App to start once the one that's open quits, 0 if none */
    int launch_after_quit;

    appitem_styles_t appitem_style;
    int col_count;
    lv_coord_t col_width, col_height;
    int focus_backup;
    /* Grows each time the list gets new data */
    unsigned int refresh_count;
} apps_fragment_t;

typedef struct {
    int app_id;
    /* What the cover shows or is loading, so that binding the same app again leaves it alone */
    int cover_id;
    lv_coord_t cover_width, cover_height;
    /* The cover could not be loaded, or was dropped from the memory: try again when the list is refreshed */
    bool cover_missing;
    char *name;
    unsigned int cover_refresh;
    apps_fragment_t *controller;
    const appitem_styles_t *styles;
    lv_obj_t *cover;
    lv_obj_t *play_indicator;
    lv_obj_t *title;
} appitem_viewholder_t;

typedef struct {
    app_t *global;
    uuidstr_t host;
    int def_app;
} apps_fragment_arg_t;

extern const lv_fragment_class_t apps_controller_class;