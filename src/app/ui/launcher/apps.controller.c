//
// Created by Mariotaku on 2021/08/31.
//

#include "app.h"
#include "appitem.view.h"
#include "apps.controller.h"
#include "launcher.controller.h"
#include "ui/streaming/streaming.controller.h"

#include "appgroups.h"
#include "appsearch.h"
#include "coverloader.h"
#include "backend/apploader/apploader.h"
#include <errors.h>
#include <assert.h>

#include "lvgl/lv_ext_utils.h"
#include "lvgl/util/lv_app_utils.h"
#include "lv_gridview.h"

#include "util/user_event.h"
#include "util/i18n.h"
#include "pair.dialog.h"
#include "ui/common/progress_dialog.h"

#define GROUP_TABS_HEIGHT 48
#define GROUP_TAB_PADDING 16
#define SEARCH_KEYS_HEIGHT 150

/* Positions in the search keys: 10 digits, then letters */
#define SEARCH_KEY_FIRST 10
#define SEARCH_KEY_SPACE 36
#define SEARCH_KEY_DELETE 37

typedef void (*action_cb_t)(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static lv_obj_t *apps_view(lv_fragment_t *self, lv_obj_t *container);

static void on_view_created(lv_fragment_t *self, lv_obj_t *view);

static void obj_will_delete(lv_fragment_t *self, lv_obj_t *obj);

static void on_destroy_view(lv_fragment_t *self, lv_obj_t *view);

static bool on_event(lv_fragment_t *self, int code, void *userdata);

static void host_info_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void send_wol_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void on_host_updated(const uuidstr_t *uuid, void *userdata);

static void on_host_removed(const uuidstr_t *uuid, void *userdata);

static void item_click_cb(lv_event_t *event);

static void item_longpress_cb(lv_event_t *event);

static void launcher_launch_game(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_launch_or_switch(apps_fragment_t *controller, const apploader_item_t *app);

static void switch_dialog_open(apps_fragment_t *controller, const apploader_item_t *app, int current_app);

static void switch_dialog_cb(lv_event_t *event);

static void launcher_toggle_fav(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_toggle_hidden(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_quit_game(apps_fragment_t *controller);

static void applist_focus_enter(lv_event_t *event);

static void applist_focus_leave(lv_event_t *event);

static void update_view_state(apps_fragment_t *controller);

static void appitem_bind(apps_fragment_t *controller, lv_obj_t *item, apploader_item_t *app);

static int adapter_item_count(lv_obj_t *, void *data);

static lv_obj_t *adapter_create_view(lv_obj_t *parent);

static void adapter_bind_view(lv_obj_t *, lv_obj_t *, void *data, int position);

static void quitgame_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void apps_controller_ctor(lv_fragment_t *self, void *args);

static void apps_controller_dtor(lv_fragment_t *self);

static void appload_started(void *userdata);

static void appload_loaded(apploader_list_t *apps, void *userdata);

static void appload_errored(int code, const char *error, void *userdata);

static void quit_dialog_cb(lv_event_t *event);

static void actions_click_cb(lv_event_t *event);

static void action_cb_wol(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void action_cb_host_reload(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void action_cb_pair(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void update_grid_config(apps_fragment_t *controller);

static void open_context_menu(apps_fragment_t *fragment, appitem_viewholder_t *holder);

static void context_menu_cancel_cb(lv_event_t *event);

static void context_menu_click_cb(lv_event_t *event);

static void app_detail_dialog(apps_fragment_t *fragment, const apploader_item_t *app);

static void app_detail_click_cb(lv_event_t *event);

static void set_actions(apps_fragment_t *controller, const char **labels, const action_cb_t *callbacks);

/**
 *
 * @param old_list
 * @param new_list
 * @param num_changes number of changes. It will be assigned to -1 if the whole dataset has been changed.
 * @return Allocated array of changes. It should be freed by caller.
 */
static lv_gridview_data_change_t *apps_list_detect_change(const apploader_list_t *old_list,
                                                          const apploader_list_t *new_list, int *num_changes);

static void update_groups(apps_fragment_t *fragment);

static void update_tabs_width(apps_fragment_t *fragment);

static void scroll_tabs_to(apps_fragment_t *fragment, uint16_t index, lv_anim_enable_t anim);

static void select_group(apps_fragment_t *fragment, uint16_t index);

static uint16_t selected_group_index(apps_fragment_t *fragment);

static void grouptabs_changed_cb(lv_event_t *event);

static void grouptabs_key_cb(lv_event_t *event);

static void applist_key_cb(lv_event_t *event);

static apploader_list_t *create_grid_apps(apps_fragment_t *fragment);

static void update_grid_area(apps_fragment_t *fragment);

static void create_search_view(apps_fragment_t *fragment, lv_obj_t *view);

static void close_search(apps_fragment_t *fragment);

static void update_searchbox(apps_fragment_t *fragment);

static void searchkeys_changed_cb(lv_event_t *event);

static void searchkeys_key_cb(lv_event_t *event);

static void search_cancel_cb(lv_event_t *event);

static void show_progress(apps_fragment_t *fragment);

static void show_ok(apps_fragment_t *fragment);

static void show_error(apps_fragment_t *fragment, const char *title, const char *hint, const char *detail);

static apps_fragment_t *current_instance = NULL;

const static lv_gridview_adapter_t apps_adapter = {
        .item_count = adapter_item_count,
        .create_view = adapter_create_view,
        .bind_view = adapter_bind_view,
};
const static pcmanager_listener_t pc_listeners = {
        .updated = on_host_updated,
        .removed = on_host_removed,
};

const lv_fragment_class_t apps_controller_class = {
        .constructor_cb = apps_controller_ctor,
        .destructor_cb = apps_controller_dtor,
        .create_obj_cb = apps_view,
        .obj_will_delete_cb = obj_will_delete,
        .obj_created_cb = on_view_created,
        .obj_deleted_cb = on_destroy_view,
        .event_cb = on_event,
        .instance_size = sizeof(apps_fragment_t),
};

static const char *action_labels_offline[] = {translatable("Wake"), translatable("Retry"), ""};
static const action_cb_t action_callbacks_offline[] = {action_cb_wol, action_cb_host_reload};
static const char *action_labels_error[] = {translatable("Retry"), ""};
static const action_cb_t action_callbacks_error[] = {action_cb_host_reload};
static const char *actions_unpaired[] = {translatable("Pair"), ""};
static const action_cb_t action_callbacks_unpaired[] = {action_cb_pair};
static const char *actions_apps_none[] = {""};

static void apps_controller_ctor(lv_fragment_t *self, void *args) {
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->apploader_cb.start = appload_started;
    controller->apploader_cb.data = appload_loaded;
    controller->apploader_cb.error = appload_errored;
    apps_fragment_arg_t *arg = args;
    controller->global = arg->global;
    controller->uuid = arg->host;
    controller->def_app = arg->def_app;
    controller->apploader = apploader_create(arg->global, &controller->uuid, &controller->apploader_cb, controller);

    appitem_style_init(&controller->appitem_style);
}

static void apps_controller_dtor(lv_fragment_t *self) {
    apps_fragment_t *fragment = (apps_fragment_t *) self;
    appitem_style_deinit(&fragment->appitem_style);
    apploader_destroy(fragment->apploader);
    free(fragment->grid_apps);
    if (fragment->apploader_apps != NULL) {
        apploader_list_free(fragment->apploader_apps);
    }
    app_groups_free(fragment->groups);
    free(fragment->tab_labels);
    free(fragment->selected_group);
}

static lv_obj_t *apps_view(lv_fragment_t *self, lv_obj_t *container) {
    apps_fragment_t *controller = (apps_fragment_t *) self;
    lv_obj_t *view = lv_obj_create(container);
    lv_obj_remove_style_all(view);
    lv_obj_add_flag(view, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(view, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scroll_dir(view, LV_DIR_NONE);

    launcher_fragment_t *parent_controller = (launcher_fragment_t *) lv_fragment_get_parent(&controller->base);

    lv_obj_t *applist = controller->applist = lv_gridview_create(view);
    lv_obj_add_flag(applist, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_scroll_dir(applist, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(applist, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_all(applist, lv_dpx(24), 0);
    lv_obj_set_style_pad_gap(applist, lv_dpx(24), 0);
    lv_obj_set_style_radius(applist, 0, 0);
    lv_obj_set_style_border_side(applist, LV_BORDER_SIDE_NONE, 0);
    lv_obj_set_style_bg_opa(applist, 0, 0);
    lv_obj_set_size(applist, LV_PCT(100), LV_PCT(100));
    lv_obj_update_layout(applist);

    lv_gridview_set_adapter(applist, &apps_adapter);

    /* The tabs are as wide as this if they fit, otherwise they scroll in it. When there are none, it must not get
     * clicks meant for the grid. */
    lv_obj_t *tabsbar = lv_obj_create(view);
    lv_obj_remove_style_all(tabsbar);
    lv_obj_add_flag(tabsbar, LV_OBJ_FLAG_EVENT_BUBBLE);
    /* It gets the keys of the tabs too */
    lv_obj_clear_flag(tabsbar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_size(tabsbar, LV_PCT(100), LV_DPX(GROUP_TABS_HEIGHT));
    lv_obj_align(tabsbar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_scroll_dir(tabsbar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(tabsbar, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *grouptabs = controller->grouptabs = lv_btnmatrix_create(tabsbar);
    /* The launcher only does this for children of the view */
    lv_group_add_obj(parent_controller->detail_group, grouptabs);
    lv_obj_add_flag(grouptabs, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_HIDDEN);
    /* Scrolling is up to scroll_tabs_to(), this would scroll to the ends of the tabs */
    lv_obj_clear_flag(grouptabs, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_size(grouptabs, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_radius(grouptabs, 0, 0);
    lv_obj_set_style_border_width(grouptabs, 0, 0);
    lv_obj_set_style_outline_width(grouptabs, 0, 0);
    lv_obj_set_style_outline_width(grouptabs, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_opa(grouptabs, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(grouptabs, LV_DPX(24), 0);
    lv_obj_set_style_pad_top(grouptabs, LV_DPX(12), 0);
    lv_obj_set_style_pad_bottom(grouptabs, LV_DPX(4), 0);
    lv_obj_set_style_pad_gap(grouptabs, LV_DPX(8), 0);
    lv_obj_set_style_text_font(grouptabs, lv_theme_get_font_small(grouptabs), LV_PART_ITEMS);

    create_search_view(controller, view);

    lv_obj_t *appload = controller->appload = lv_spinner_create(view, 1000, 60);
    lv_group_add_obj(parent_controller->detail_group, appload);
    lv_obj_add_flag(appload, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(appload, lv_dpx(60), lv_dpx(60));
    lv_obj_center(appload);

    lv_obj_t *apperror = controller->apperror = lv_obj_create(view);
    lv_obj_add_flag(apperror, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(apperror, LV_PCT(80), LV_PCT(60));
    lv_obj_center(apperror);
    lv_obj_set_flex_flow(apperror, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(apperror, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *errortitle = controller->errortitle = lv_label_create(apperror);
    lv_obj_set_width(errortitle, LV_PCT(100));
    lv_obj_set_style_text_font(errortitle, lv_theme_get_font_large(apperror), 0);
    lv_obj_t *errorlabel = controller->errorhint = lv_label_create(apperror);
    lv_obj_set_width(errorlabel, LV_PCT(100));
    lv_obj_t *errordetail = controller->errordetail = lv_label_create(apperror);
    lv_obj_set_style_border_width(errordetail, LV_DPX(2), 0);
    lv_obj_set_style_border_opa(errordetail, LV_OPA_50, 0);
    lv_obj_set_style_border_color(errordetail, lv_palette_main(LV_PALETTE_BLUE_GREY), 0);
    lv_obj_set_style_pad_all(errordetail, LV_DPX(10), 0);
    lv_obj_set_style_radius(errordetail, LV_DPX(20), 0);
    lv_obj_set_width(errordetail, LV_PCT(100));
    lv_obj_set_flex_grow(errordetail, 1);

    lv_obj_t *actions = controller->actions = lv_btnmatrix_create(apperror);
    lv_obj_set_style_outline_width(actions, 0, 0);
    lv_obj_set_style_outline_width(actions, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_all(actions, LV_DPX(5), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_side(actions, LV_BORDER_SIDE_NONE, 0);
    const lv_font_t *font = lv_obj_get_style_text_font(actions, LV_PART_ITEMS);
    lv_obj_set_height(actions, lv_font_get_line_height(font) + LV_DPI_DEF / 10 + LV_DPX(5) * 2);
    lv_obj_set_style_max_width(actions, LV_PCT(100), 0);
    lv_obj_add_flag(actions, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_btnmatrix_set_btn_ctrl_all(actions, LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);

    set_actions(controller, actions_apps_none, NULL);

    return view;
}

static void create_search_view(apps_fragment_t *fragment, lv_obj_t *view) {
    lv_obj_t *searchbox = fragment->searchbox = lv_label_create(view);
    lv_obj_add_flag(searchbox, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_long_mode(searchbox, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(searchbox, LV_PCT(100), LV_DPX(GROUP_TABS_HEIGHT));
    lv_obj_align(searchbox, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_pad_hor(searchbox, LV_DPX(24), 0);
    lv_obj_set_style_pad_top(searchbox, LV_DPX(16), 0);

    static const char *keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
                                 "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
                                 "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
                                 "Z", "X", "C", "V", "B", "N", "M", translatable("Space"), translatable("Delete"), ""};
    static const char *labels[sizeof(keys) / sizeof(keys[0])];
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        labels[i] = strlen(keys[i]) > 1 ? locstr(keys[i]) : keys[i];
    }
    lv_obj_t *searchkeys = fragment->searchkeys = lv_btnmatrix_create(view);
    lv_obj_add_flag(searchkeys, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(searchkeys, LV_PCT(100), LV_DPX(SEARCH_KEYS_HEIGHT));
    lv_obj_align(searchkeys, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(searchkeys, 0, 0);
    lv_obj_set_style_border_width(searchkeys, 0, 0);
    lv_obj_set_style_outline_width(searchkeys, 0, 0);
    lv_obj_set_style_outline_width(searchkeys, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_hor(searchkeys, LV_DPX(24), 0);
    lv_obj_set_style_pad_ver(searchkeys, LV_DPX(8), 0);
    lv_obj_set_style_pad_gap(searchkeys, LV_DPX(6), 0);
    lv_obj_set_style_text_font(searchkeys, lv_theme_get_font_small(searchkeys), LV_PART_ITEMS);
    lv_btnmatrix_set_map(searchkeys, labels);
    lv_btnmatrix_set_btn_ctrl_all(searchkeys, LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);
    lv_btnmatrix_set_btn_width(searchkeys, SEARCH_KEY_SPACE, 2);
    lv_btnmatrix_set_btn_width(searchkeys, SEARCH_KEY_DELETE, 2);
}

static void on_view_created(lv_fragment_t *self, lv_obj_t *view) {
    LV_UNUSED(view);
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->coverloader = coverloader_new(controller->global);
    pcmanager_register_listener(pcmanager, &pc_listeners, controller);
    lv_obj_t *applist = controller->applist;
    lv_obj_add_event_cb(applist, item_click_cb, LV_EVENT_SHORT_CLICKED, controller);
    lv_obj_add_event_cb(applist, item_longpress_cb, LV_EVENT_LONG_PRESSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_enter, LV_EVENT_FOCUSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_leave, LV_EVENT_DEFOCUSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_leave, LV_EVENT_LEAVE, controller);
    lv_obj_add_event_cb(applist, applist_key_cb, LV_EVENT_KEY, controller);
    lv_obj_add_event_cb(controller->grouptabs, grouptabs_changed_cb, LV_EVENT_VALUE_CHANGED, controller);
    lv_obj_add_event_cb(controller->grouptabs, grouptabs_key_cb, LV_EVENT_KEY, controller);
    lv_obj_add_event_cb(applist, search_cancel_cb, LV_EVENT_CANCEL, controller);
    lv_obj_add_event_cb(controller->searchkeys, searchkeys_changed_cb, LV_EVENT_VALUE_CHANGED, controller);
    lv_obj_add_event_cb(controller->searchkeys, searchkeys_key_cb, LV_EVENT_KEY | LV_EVENT_PREPROCESS, controller);
    lv_obj_add_event_cb(controller->searchkeys, search_cancel_cb, LV_EVENT_CANCEL, controller);
    lv_obj_add_event_cb(controller->actions, actions_click_cb, LV_EVENT_VALUE_CHANGED, controller);

    update_grid_config(controller);
    lv_obj_set_user_data(controller->applist, controller);

    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state != NULL && state->code != SERVER_STATE_QUERYING) {
        pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
        if (state->code == SERVER_STATE_AVAILABLE) {
            apploader_load(controller->apploader);
        }
    }
    current_instance = controller;
    update_view_state(controller);
}

static void obj_will_delete(lv_fragment_t *self, lv_obj_t *obj) {
    LV_UNUSED(obj);
    apps_fragment_t *fragment = (apps_fragment_t *) self;
    apploader_cancel(fragment->apploader);
    fragment->def_app = 0;
}

static void update_grid_config(apps_fragment_t *controller) {
    lv_obj_t *applist = controller->applist;
    lv_obj_update_layout(applist);
    lv_coord_t applist_width = lv_obj_get_width(applist);
    int col_count = LV_CLAMP(2, applist_width / lv_dpx(120), 5);
    lv_coord_t col_width = (applist_width - lv_obj_get_style_pad_left(applist, 0) -
                            lv_obj_get_style_pad_right(applist, 0) -
                            lv_obj_get_style_pad_column(applist, 0) * (col_count - 1)) / col_count;
    controller->col_count = col_count;
    controller->col_width = col_width;
    lv_coord_t row_height = col_width / 3 * 4;
    controller->col_height = row_height;
    lv_gridview_set_config(applist, col_count, row_height + appitem_title_height(applist), LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_CENTER);

    controller->appitem_style.defcover_src.header.w = col_width;
    controller->appitem_style.defcover_src.header.h = row_height;
}

static void on_destroy_view(lv_fragment_t *self, lv_obj_t *view) {
    LV_UNUSED(view);
    current_instance = NULL;
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->show_hidden_apps = false;
    controller->searching = false;
    pcmanager_unregister_listener(pcmanager, &pc_listeners);
    coverloader_unref(controller->coverloader);
}

static bool on_event(lv_fragment_t *self, int code, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = (apps_fragment_t *) self;
    switch (code) {
        case USER_SIZE_CHANGED: {
            update_grid_config(controller);
            lv_gridview_rebind(controller->applist);
            break;
        }
        case USER_SHOW_HIDDEN_APPS: {
            ui_userevent_t *event = userdata;
            if (uuidstr_t_equals_t(&controller->uuid, event->data1)) {
                controller->show_hidden_apps = true;
                apploader_load(controller->apploader);
            }
            free(event->data1);
            return true;
        }
        default:
            break;
    }
    return false;
}

static void on_host_updated(const uuidstr_t *uuid, void *userdata) {
    apps_fragment_t *controller = (apps_fragment_t *) userdata;
    if (controller != current_instance) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    const SERVER_STATE *state = pcmanager_state(pcmanager, uuid);
    if (state == NULL) { return; }
    if (state->code == SERVER_STATE_AVAILABLE) {
        apploader_load(controller->apploader);
    }
    update_view_state(controller);
}

static void on_host_removed(const uuidstr_t *uuid, void *userdata) {
    apps_fragment_t *controller = (apps_fragment_t *) userdata;
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    lv_fragment_del((lv_fragment_t *) controller);
}

static void host_info_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (!controller->base.managed->obj_created) { return; }
    lv_btnmatrix_clear_btn_ctrl_all(controller->actions, LV_BTNMATRIX_CTRL_DISABLED);
}

static void send_wol_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (!controller->base.managed->obj_created) { return; }
    lv_btnmatrix_clear_btn_ctrl_all(controller->actions, LV_BTNMATRIX_CTRL_DISABLED);
    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state == NULL) { return; }
    if (state->code & SERVER_STATE_ONLINE || result != GS_OK) { return; }
    pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
}

static void update_view_state(apps_fragment_t *controller) {
    if (controller != current_instance) { return; }
    if (!controller->base.managed->obj_created || controller->base.managed->destroying_obj) { return; }
    launcher_fragment_t *parent_controller = (launcher_fragment_t *) lv_fragment_get_parent(&controller->base);
    parent_controller->detail_changing = true;
    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state == NULL) {
        parent_controller->detail_changing = false;
        return;
    }
    switch (state->code) {
        case SERVER_STATE_NONE:
        case SERVER_STATE_QUERYING: {
            // waiting to load server info
            show_progress(controller);
            break;
        }
        case SERVER_STATE_AVAILABLE: {
            switch (apploader_state(controller->apploader)) {
                case APPLOADER_STATE_LOADING: {
                    // is loading apps
                    if (controller->apploader_apps) {
                        break;
                    }
                    show_progress(controller);
                    break;
                }
                case APPLOADER_STATE_ERROR: {
                    // apploader has error
                    show_error(controller, locstr("Failed to load apps"),
                               locstr("Press \"Retry\" to load again.\n\nRestart your computer if error persists."),
                               controller->apploader_error);

                    set_actions(controller, action_labels_error, action_callbacks_error);
                    lv_group_focus_obj(controller->actions);
                    lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
                    break;
                }
                case APPLOADER_STATE_IDLE: {
                    // has apps
                    show_ok(controller);
                    break;
                }
            }
            break;
        }
        case SERVER_STATE_NOT_PAIRED: {
            show_error(controller, locstr("Not paired"),
                       locstr("Press \"Pair\" to pair this host with your account."),
                       NULL);

            set_actions(controller, actions_unpaired, action_callbacks_unpaired);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        case SERVER_STATE_ERROR: {
            // server has error
            show_error(controller, locstr("Host error"),
                       locstr("Press \"Retry\" to load again.\n\nRestart your computer if error persists."),
                       state->error.errmsg);

            set_actions(controller, action_labels_error, action_callbacks_error);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        case SERVER_STATE_OFFLINE: {
            // server has error
            show_error(controller, locstr("Offline"),
                       locstr("Press \"Wake\" to send Wake-on-LAN packet to turn the computer on if it supports this feature, "
                              "press \"Retry\" to connect again.\n\n"
                              "Try restart your computer if these doesn't work."),
                       NULL);

            set_actions(controller, action_labels_offline, action_callbacks_offline);
            lv_btnmatrix_clear_btn_ctrl(controller->actions, 0, LV_BTNMATRIX_CTRL_DISABLED);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        default: {
            break;
        }
    }
    parent_controller->detail_changing = false;
}

static void show_progress(apps_fragment_t *fragment) {
    close_search(fragment);
    lv_obj_add_flag(fragment->grouptabs, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(fragment->actions, LV_STATE_DISABLED);

    lv_group_focus_obj(fragment->appload);
    lv_obj_add_state(fragment->appload, LV_STATE_FOCUS_KEY);
}

static void show_ok(apps_fragment_t *fragment) {
    if (fragment->groups != NULL && !fragment->searching) {
        lv_obj_clear_flag(fragment->grouptabs, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_clear_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(fragment->actions, LV_STATE_DISABLED);

    /* This runs every time the app list is refreshed, don't take the focus from the tabs or search then */
    lv_obj_t *focused = lv_group_get_focused(lv_obj_get_group(fragment->applist));
    if (focused != fragment->applist && (focused != fragment->grouptabs || fragment->groups == NULL) &&
        (focused != fragment->searchkeys || !fragment->searching)) {
        lv_group_focus_obj(fragment->applist);
    }
}

static void show_error(apps_fragment_t *fragment, const char *title, const char *hint, const char *detail) {
    close_search(fragment);
    lv_obj_add_flag(fragment->grouptabs, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_state(fragment->actions, LV_STATE_DISABLED);

    lv_obj_set_style_opa(fragment->errordetail, detail ? LV_OPA_100 : LV_OPA_0, 0);
    lv_label_set_text_static(fragment->errortitle, title);
    lv_label_set_text_static(fragment->errorhint, hint);
}

static void appload_started(void *userdata) {
    apps_fragment_t *fragment = userdata;
    update_view_state(fragment);
}

static void appload_loaded(apploader_list_t *apps, void *userdata) {
    apps_fragment_t *fragment = userdata;
    if (!fragment->base.managed->obj_created || fragment->base.managed->destroying_obj) {
        return;
    }
    apploader_list_t *old_apps = fragment->apploader_apps, *old_grid_apps = fragment->grid_apps;
    fragment->apploader_apps = apps;
    update_groups(fragment);
    fragment->refresh_count++;
    apploader_list_t *grid_apps = fragment->grid_apps = create_grid_apps(fragment);
    int num_changes = -1;
    lv_gridview_data_change_t *changes = apps_list_detect_change(old_grid_apps, grid_apps, &num_changes);
    if (num_changes == 0 && changes == NULL && old_grid_apps != NULL &&
        adapter_item_count(fragment->applist, old_grid_apps) ==
        adapter_item_count(fragment->applist, grid_apps)) {
        /*
         * The host's app list is refreshed every few seconds (each mDNS discovery hit triggers
         * on_host_updated -> apploader_load). Passing changes == NULL makes lv_gridview scrap and
         * re-create every visible cell, which makes the grid flicker and tiles jump while the user
         * is scrolling. Nothing moved, so pass an empty (non-NULL) change set: the gridview keeps
         * its cells and scroll position and only rebinds them to the new data.
         */
        static const lv_gridview_data_change_t no_changes[1];
        lv_gridview_set_data_advanced(fragment->applist, grid_apps, no_changes, 0);
    } else {
        if (num_changes != 0) {
            lv_gridview_focus(fragment->applist, -1);
        }
        lv_gridview_set_data_advanced(fragment->applist, grid_apps, changes, num_changes);
    }
    if (changes != NULL) {
        free(changes);
    }
    free(old_grid_apps);
    apploader_list_free(old_apps);
    if (fragment->searching) {
        update_searchbox(fragment);
    }
    update_view_state(fragment);

    if (fragment->def_app > 0 && !fragment->def_app_launched) {
        fragment->def_app_launched = true;
        const apploader_item_t *app = NULL;
        for (int i = 0; i < apps->count; ++i) {
            if (apps->items[i].base.id == fragment->def_app) {
                app = &apps->items[i];
                break;
            }
        }
        if (app != NULL) {
            launcher_launch_or_switch(fragment, app);
        }
    }
}

/** Rebuild the tabs for the current apps. Without groups, everything looks like there's no such feature. */
static void update_groups(apps_fragment_t *fragment) {
    lv_obj_t *tabs = fragment->grouptabs;
    char **old_groups = fragment->groups;
    char **groups = app_groups_create(fragment->apploader_apps, fragment->show_hidden_apps, locstr("All"));

    uint16_t selected = 0, count = 0;
    bool changed = (groups == NULL) != (old_groups == NULL);
    for (; groups != NULL && groups[count][0] != '\0'; count++) {
        if (count > 0 && fragment->selected_group != NULL && strcmp(groups[count], fragment->selected_group) == 0) {
            selected = count;
        }
        /* An earlier difference would have stopped the comparison before the end of the old groups */
        changed = changed || strcmp(groups[count], old_groups[count]) != 0;
    }
    changed = changed || (groups != NULL && old_groups[count][0] != '\0');
    if (selected == 0) {
        /* The group is gone, or none was selected */
        free(fragment->selected_group);
        fragment->selected_group = NULL;
    }
    if (!changed) {
        app_groups_free(groups);
        return;
    }
    static const char *no_groups[] = {""};
    const char **old_labels = fragment->tab_labels;
    fragment->tab_labels = NULL;
    if (groups != NULL) {
        fragment->tab_labels = calloc(count + 2, sizeof(char *));
        memcpy(fragment->tab_labels, groups, count * sizeof(char *));
        fragment->tab_labels[count] = locstr("Search");
        fragment->tab_labels[count + 1] = "";
    }
    lv_btnmatrix_set_map(tabs, groups != NULL ? fragment->tab_labels : no_groups);
    fragment->groups = groups;
    fragment->group_count = count;
    free(old_labels);
    app_groups_free(old_groups);

    if (groups != NULL) {
        lv_btnmatrix_set_btn_ctrl_all(tabs, LV_BTNMATRIX_CTRL_CHECKABLE | LV_BTNMATRIX_CTRL_NO_REPEAT |
                                            LV_BTNMATRIX_CTRL_CLICK_TRIG);
        lv_btnmatrix_set_one_checked(tabs, true);
        lv_btnmatrix_set_btn_ctrl(tabs, selected, LV_BTNMATRIX_CTRL_CHECKED);
        lv_btnmatrix_clear_btn_ctrl(tabs, count, LV_BTNMATRIX_CTRL_CHECKABLE);
        update_tabs_width(fragment);
        scroll_tabs_to(fragment, selected, LV_ANIM_OFF);
    } else {
        lv_obj_add_flag(tabs, LV_OBJ_FLAG_HIDDEN);
    }
    update_grid_area(fragment);
}

/** All the tabs have the same width, don't let it be less than what the longest label needs */
static void update_tabs_width(apps_fragment_t *fragment) {
    lv_obj_t *tabs = fragment->grouptabs;
    const lv_font_t *font = lv_obj_get_style_text_font(tabs, LV_PART_ITEMS);
    lv_coord_t letter_space = lv_obj_get_style_text_letter_space(tabs, LV_PART_ITEMS);
    lv_coord_t tab_width = 0;
    uint16_t count = fragment->group_count + 1;
    for (uint16_t i = 0; i < count; i++) {
        const char *label = fragment->tab_labels[i];
        tab_width = LV_MAX(tab_width, lv_txt_get_width(label, strlen(label), font, letter_space, LV_TEXT_FLAG_NONE));
    }
    tab_width += LV_DPX(GROUP_TAB_PADDING) * 2;
    lv_obj_set_style_min_width(tabs, count * tab_width + (count - 1) * lv_obj_get_style_pad_column(tabs, 0) +
                                     lv_obj_get_style_pad_left(tabs, 0) + lv_obj_get_style_pad_right(tabs, 0), 0);
}

/** Make a tab visible, and a part of the next one to show there are more */
static void scroll_tabs_to(apps_fragment_t *fragment, uint16_t index, lv_anim_enable_t anim) {
    if (fragment->groups == NULL || index > fragment->group_count) { return; }
    lv_obj_t *tabs = fragment->grouptabs, *bar = lv_obj_get_parent(tabs);
    lv_obj_update_layout(bar);
    const lv_area_t *tab = &((lv_btnmatrix_t *) tabs)->button_areas[index];
    lv_coord_t margin = lv_area_get_width(tab) / 2, bar_width = lv_obj_get_width(bar);
    /* It may be still scrolling */
    lv_point_t scroll;
    lv_obj_get_scroll_end(bar, &scroll);
    lv_coord_t x = scroll.x;
    x = LV_MAX(x, tab->x2 + margin - bar_width);
    x = LV_MIN(x, tab->x1 - margin);
    x = LV_CLAMP(0, x, lv_obj_get_width(tabs) - bar_width);
    if (x != scroll.x) {
        lv_obj_scroll_to_x(bar, x, anim);
    }
}

/** What the grid has to show for the current group or search */
static apploader_list_t *create_grid_apps(apps_fragment_t *fragment) {
    if (fragment->searching) {
        return app_search_list(fragment->apploader_apps, fragment->search_query);
    }
    return app_group_list(fragment->apploader_apps, fragment->selected_group);
}

/** Show other apps in the grid, from the start */
static void reset_grid(apps_fragment_t *fragment) {
    if (fragment->apploader_apps == NULL) { return; }
    apploader_list_t *old_grid_apps = fragment->grid_apps;
    fragment->grid_apps = create_grid_apps(fragment);
    /* It may be focused without having any item selected yet */
    bool applist_focused = lv_group_get_focused(lv_obj_get_group(fragment->applist)) == fragment->applist;
    lv_gridview_focus(fragment->applist, -1);
    lv_obj_scroll_to_y(fragment->applist, 0, LV_ANIM_OFF);
    lv_gridview_set_data(fragment->applist, fragment->grid_apps);
    fragment->focus_backup = 0;
    if (applist_focused) {
        lv_gridview_focus(fragment->applist, 0);
    }
    free(old_grid_apps);
}

/** Fit the grid between the tabs or search box, and the search keys */
static void update_grid_area(apps_fragment_t *fragment) {
    lv_coord_t top = fragment->searching || fragment->groups != NULL ? LV_DPX(GROUP_TABS_HEIGHT) : 0;
    lv_coord_t bottom = fragment->searching ? LV_DPX(SEARCH_KEYS_HEIGHT) : 0;
    lv_obj_set_height(fragment->applist, lv_obj_get_height(lv_obj_get_parent(fragment->applist)) - top - bottom);
    lv_obj_align(fragment->applist, LV_ALIGN_TOP_MID, 0, top);
    lv_obj_update_layout(fragment->applist);
}

static void select_group(apps_fragment_t *fragment, uint16_t index) {
    if (index >= fragment->group_count) { return; }
    const char *group = index > 0 ? fragment->groups[index] : NULL;
    lv_btnmatrix_set_btn_ctrl(fragment->grouptabs, index, LV_BTNMATRIX_CTRL_CHECKED);
    scroll_tabs_to(fragment, index, LV_ANIM_ON);
    if (group == NULL ? fragment->selected_group == NULL :
        fragment->selected_group != NULL && strcmp(group, fragment->selected_group) == 0) {
        return;
    }
    free(fragment->selected_group);
    fragment->selected_group = group != NULL ? strdup(group) : NULL;
    reset_grid(fragment);
}

static uint16_t selected_group_index(apps_fragment_t *fragment) {
    uint16_t index = 0;
    while (fragment->selected_group != NULL && strcmp(fragment->groups[index], fragment->selected_group) != 0) {
        index++;
    }
    return index;
}

static void update_searchbox(apps_fragment_t *fragment) {
    lv_label_set_text_fmt(fragment->searchbox, "%s: %s_  (%d)", locstr("Search"), fragment->search_query,
                          adapter_item_count(fragment->applist, fragment->grid_apps));
}

static void open_search(apps_fragment_t *fragment) {
    if (fragment->searching || fragment->apploader_apps == NULL) { return; }
    fragment->searching = true;
    fragment->search_query[0] = '\0';
    lv_obj_add_flag(fragment->grouptabs, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->searchbox, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->searchkeys, LV_OBJ_FLAG_HIDDEN);
    lv_group_focus_obj(fragment->searchkeys);
    lv_btnmatrix_set_selected_btn(fragment->searchkeys, SEARCH_KEY_FIRST);
    update_grid_area(fragment);
    reset_grid(fragment);
    update_searchbox(fragment);
}

static void close_search(apps_fragment_t *fragment) {
    if (!fragment->searching) { return; }
    fragment->searching = false;
    lv_obj_add_flag(fragment->searchbox, LV_OBJ_FLAG_HIDDEN);
    update_grid_area(fragment);
    reset_grid(fragment);
    /* Move the focus before hiding what has it */
    lv_group_focus_obj(fragment->applist);
    lv_obj_add_flag(fragment->searchkeys, LV_OBJ_FLAG_HIDDEN);
    if (fragment->groups != NULL) {
        lv_obj_clear_flag(fragment->grouptabs, LV_OBJ_FLAG_HIDDEN);
        scroll_tabs_to(fragment, selected_group_index(fragment), LV_ANIM_OFF);
    }
}

static void search_type(apps_fragment_t *fragment, const char *text) {
    char *query = fragment->search_query;
    size_t len = strlen(query);
    if (text == NULL) {
        if (len == 0) { return; }
        query[len - 1] = '\0';
    } else if (len + strlen(text) < sizeof(fragment->search_query)) {
        strcat(query, text);
    } else {
        return;
    }
    reset_grid(fragment);
    update_searchbox(fragment);
    if (adapter_item_count(fragment->applist, fragment->grid_apps) == 0) {
        lv_group_focus_obj(fragment->searchkeys);
    }
}

static void searchkeys_changed_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    uint16_t index = lv_btnmatrix_get_selected_btn(fragment->searchkeys);
    if (index == LV_BTNMATRIX_BTN_NONE) { return; }
    if (index == SEARCH_KEY_DELETE) {
        search_type(fragment, NULL);
    } else {
        search_type(fragment, index == SEARCH_KEY_SPACE ? " " : lv_btnmatrix_get_btn_text(fragment->searchkeys, index));
    }
}

/** Runs before the button matrix moves its selection, to know when it was in the first row already */
static void searchkeys_key_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    switch (lv_event_get_key(event)) {
        case LV_KEY_UP:
            if (lv_btnmatrix_get_selected_btn(fragment->searchkeys) < SEARCH_KEY_FIRST &&
                adapter_item_count(fragment->applist, fragment->grid_apps) > 0) {
                lv_group_focus_obj(fragment->applist);
                lv_event_stop_processing(event);
            }
            break;
        case LV_KEY_DEL:
        case LV_KEY_BACKSPACE:
            search_type(fragment, NULL);
            break;
        default:
            break;
    }
}

static void search_cancel_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    if (!fragment->searching || event->target != event->current_target) { return; }
    lv_event_stop_bubbling(event);
    close_search(fragment);
}

static void grouptabs_changed_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    uint16_t index = lv_btnmatrix_get_selected_btn(fragment->grouptabs);
    if (index == LV_BTNMATRIX_BTN_NONE) { return; }
    if (lv_indev_get_scroll_obj(lv_indev_get_act()) != NULL) {
        /* Released after dragging the tabs, not a click */
        lv_btnmatrix_set_btn_ctrl(fragment->grouptabs, selected_group_index(fragment), LV_BTNMATRIX_CTRL_CHECKED);
        return;
    }
    if (index == fragment->group_count) {
        open_search(fragment);
    } else {
        select_group(fragment, index);
    }
}

static void grouptabs_key_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    if (fragment->groups == NULL) { return; }
    uint16_t index = lv_btnmatrix_get_selected_btn(fragment->grouptabs);
    if (index == LV_BTNMATRIX_BTN_NONE) {
        index = selected_group_index(fragment);
    }
    switch (lv_event_get_key(event)) {
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            scroll_tabs_to(fragment, index, LV_ANIM_ON);
            select_group(fragment, index);
            break;
        case LV_KEY_HOME:
        case LV_KEY_END:
            /* Shoulder buttons, same as in the grid. They only go through the groups. */
            index = lv_event_get_key(event) == LV_KEY_END ? LV_MIN(index + 1, fragment->group_count - 1) :
                    LV_MAX(index, 1) - 1;
            lv_btnmatrix_set_selected_btn(fragment->grouptabs, index);
            select_group(fragment, index);
            break;
        case LV_KEY_ENTER:
            /* Search is opened when the key is released */
            if (index == fragment->group_count) { break; }
            /* Or releasing it would launch an app */
            lv_indev_wait_release(lv_indev_get_act());
            lv_group_focus_obj(fragment->applist);
            break;
        case LV_KEY_DOWN:
            lv_group_focus_obj(fragment->applist);
            /* The focus may have been on the search */
            scroll_tabs_to(fragment, selected_group_index(fragment), LV_ANIM_ON);
            break;
        case LV_KEY_BACKSPACE:
            open_search(fragment);
            break;
        default:
            break;
    }
}

static void applist_key_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    /* This gets called even if the grid has moved its focus, but it stops the event then */
    if (event->stop_processing || event->target != event->current_target) { return; }
    uint32_t key = lv_event_get_key(event);
    int focused = lv_gridview_get_focused_index(fragment->applist);
    int count = adapter_item_count(fragment->applist, fragment->grid_apps);
    if (key == LV_KEY_DOWN && focused >= 0 && focused / fragment->col_count < (count - 1) / fragment->col_count) {
        /* The last row is shorter */
        lv_gridview_focus(fragment->applist, count - 1);
        return;
    }
    if (fragment->searching) {
        if (key == LV_KEY_DOWN) {
            lv_group_focus_obj(fragment->searchkeys);
        } else if (key == LV_KEY_DEL || key == LV_KEY_BACKSPACE) {
            search_type(fragment, NULL);
        }
        return;
    }
    if (key == LV_KEY_BACKSPACE) {
        open_search(fragment);
        return;
    }
    if (fragment->groups == NULL) { return; }
    uint16_t index = selected_group_index(fragment);
    switch (key) {
        case LV_KEY_UP:
            lv_group_focus_obj(fragment->grouptabs);
            lv_btnmatrix_set_selected_btn(fragment->grouptabs, index);
            break;
        case LV_KEY_HOME:
            if (index > 0) {
                select_group(fragment, index - 1);
            }
            break;
        case LV_KEY_END:
            select_group(fragment, index + 1);
            break;
        default:
            break;
    }
}

static void appload_errored(int code, const char *error, void *userdata) {
    LV_UNUSED(code);
    apps_fragment_t *fragment = userdata;
    fragment->apploader_error = error;
    update_view_state(fragment);
}

static void appitem_bind(apps_fragment_t *controller, lv_obj_t *item, apploader_item_t *app) {
    appitem_viewholder_t *holder = lv_obj_get_user_data(item);

    /* Scrolling binds every visible item again on each frame, so only touch what is different: anything else restarts
     * the loading of the cover, lays the name out again and redraws the item */
    bool retry = holder->cover_missing && holder->cover_refresh != controller->refresh_count;
    if (holder->cover_id != app->base.id || holder->cover_width != controller->col_width ||
        holder->cover_height != controller->col_height || retry) {
        holder->cover_id = app->base.id;
        holder->cover_width = controller->col_width;
        holder->cover_height = controller->col_height;
        holder->cover_missing = false;
        holder->cover_refresh = controller->refresh_count;
        coverloader_display(controller->coverloader, &controller->uuid, app->base.id, holder->cover,
                            controller->col_width, controller->col_height);
    }
    const char *name = app_display_name(app->base.name);
    /* The label puts dots into its text if it's too long, so compare with what was set instead */
    if (holder->name == NULL || strcmp(holder->name, name) != 0) {
        free(holder->name);
        holder->name = strdup(name);
        lv_label_set_text(holder->title, name);
    }

    bool running = pcmanager_server_current_app(pcmanager, &controller->uuid) == app->base.id;
    if (running == lv_obj_has_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN)) {
        if (running) {
            lv_obj_clear_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);
        }
    }
    lv_opa_t opa = app->hidden ? LV_OPA_50 : LV_OPA_COVER;
    if (lv_obj_get_style_opa(item, 0) != opa) {
        lv_obj_set_style_opa(item, opa, 0);
    }
    holder->app_id = app->base.id;
}

static void item_click_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    lv_obj_t *target_parent = lv_obj_get_parent(target);
    if (target_parent != controller->applist) {
        return;
    }
    appitem_viewholder_t *holder = (appitem_viewholder_t *) lv_obj_get_user_data(target);
    if (holder->app_id == pcmanager_server_current_app(pcmanager, &controller->uuid)) {
        open_context_menu(controller, holder);
        return;
    }
    const apploader_item_t *item = apploader_list_item_by_id(controller->apploader_apps, holder->app_id);
    assert(item != NULL);
    launcher_launch_or_switch(controller, item);
}

static void item_longpress_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    lv_obj_t *target_parent = lv_obj_get_parent(target);
    if (target_parent != controller->applist) {
        return;
    }
    lv_event_send(target, LV_EVENT_RELEASED, lv_event_get_indev(event));
    open_context_menu(controller, (appitem_viewholder_t *) lv_obj_get_user_data(target));
}

static void launcher_launch_game(apps_fragment_t *controller, const apploader_item_t *app) {
    LV_ASSERT(app->base.id != 0);
    streaming_scene_arg_t args = {
            .global = controller->global,
            .uuid = controller->uuid,
            .app = app->base,
    };
    app_ui_t *ui = &controller->global->ui;
    lv_fragment_t *fragment = lv_fragment_create(&streaming_controller_class, &args);
    lv_obj_t *const *container = lv_fragment_get_container(lv_fragment_manager_get_top(ui->fm));
    lv_fragment_manager_push(ui->fm, fragment, container);
}

/** The host only runs one app at a time, so ask before quitting the one that's still open */
static void launcher_launch_or_switch(apps_fragment_t *controller, const apploader_item_t *app) {
    int current_app = pcmanager_server_current_app(pcmanager, &controller->uuid);
    if (current_app != 0 && current_app != app->base.id) {
        switch_dialog_open(controller, app, current_app);
        return;
    }
    launcher_launch_game(controller, app);
}

static void switch_dialog_open(apps_fragment_t *controller, const apploader_item_t *app, int current_app) {
    static const char *btn_texts[] = {translatable("Cancel"), translatable("Quit and start"), ""};
    const apploader_item_t *current = apploader_list_item_by_id(controller->apploader_apps, current_app);
    lv_obj_t *dialog = lv_msgbox_create_i18n(NULL, app_display_name(app->base.name), "placeholder", btn_texts, false);
    lv_label_set_text_fmt(lv_msgbox_get_text(dialog), locstr("Already open: %s.\n\n"
                                                             "Quit it to start this one? Unsaved progress will be lost."),
                          current != NULL ? app_display_name(current->base.name) : locstr("another game"));
    /* The app list may be reloaded while the dialog is open, so remember the ID only */
    lv_obj_set_user_data(dialog, (void *) (intptr_t) app->base.id);
    lv_obj_add_event_cb(dialog, switch_dialog_cb, LV_EVENT_VALUE_CHANGED, controller);
    lv_obj_set_width(lv_msgbox_get_btns(dialog), LV_PCT(100));
    lv_obj_center(dialog);
}

static void switch_dialog_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *dialog = lv_event_get_current_target(event);
    if (lv_msgbox_get_active_btn(dialog) == 1 && controller == current_instance) {
        controller->launch_after_quit = (int) (intptr_t) lv_obj_get_user_data(dialog);
        launcher_quit_game(controller);
    }
    lv_msgbox_close_async(dialog);
}

static void launcher_toggle_fav(apps_fragment_t *controller, const apploader_item_t *app) {
    pcmanager_favorite_app(pcmanager, &controller->uuid, app->base.id, !app->fav);
    apploader_load(controller->apploader);
}

static void launcher_toggle_hidden(apps_fragment_t *controller, const apploader_item_t *app) {
    pcmanager_set_app_hidden(pcmanager, &controller->uuid, app->base.id, !app->hidden);
    controller->show_hidden_apps = true;
    apploader_load(controller->apploader);
}

static void launcher_quit_game(apps_fragment_t *controller) {
    controller->quit_progress = progress_dialog_create(locstr("Quitting game..."));
    if (!pcmanager_quitapp(pcmanager, &controller->uuid, quitgame_cb, NULL)) {
        /* Something else quit it already */
        quitgame_cb(GS_OK, NULL, &controller->uuid, NULL);
    }
}

static int adapter_item_count(lv_obj_t *grid, void *data) {
    if (data == NULL) { return 0; }
    apps_fragment_t *controller = lv_obj_get_user_data(grid);
    apploader_list_t *list = data;
    // LVGL can only display up to 255 rows/columns, but I don't think anyone has library that big (1275 items)
    int count = LV_MIN(list->count, 255 * controller->col_count);
    if (!controller->show_hidden_apps) {
        for (int i = 0; i < count; i++) {
            if (list->items[i].hidden) {
                count = i;
                break;
            }
        }
    }
    return count;
}

static lv_obj_t *adapter_create_view(lv_obj_t *parent) {
    apps_fragment_t *controller = lv_obj_get_user_data(parent);
    return appitem_view(controller, parent);
}

static void adapter_bind_view(lv_obj_t *grid, lv_obj_t *item_view, void *data, int position) {
    apps_fragment_t *controller = lv_obj_get_user_data(grid);
    apploader_list_t *list = data;
    appitem_bind(controller, item_view, &list->items[position]);

    // IDE seems to be pretty confused...
    LV_UNUSED(list);
    LV_UNUSED(position);
}


static void applist_focus_enter(lv_event_t *event) {
    if (event->target != event->current_target) { return; }
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_gridview_focus(controller->applist, controller->focus_backup);
}

static void applist_focus_leave(lv_event_t *event) {
    if (event->target != event->current_target) { return; }
    apps_fragment_t *controller = lv_event_get_user_data(event);
    controller->focus_backup = lv_gridview_get_focused_index(controller->applist);
    lv_gridview_focus(controller->applist, -1);
}

static void quitgame_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (controller->quit_progress) {
        lv_msgbox_close(controller->quit_progress);
        controller->quit_progress = NULL;
    }
    lv_gridview_rebind(controller->applist);
    int launch_app = controller->launch_after_quit;
    controller->launch_after_quit = 0;
    if (result == GS_OK) {
        const apploader_item_t *app = launch_app != 0 ?
                                      apploader_list_item_by_id(controller->apploader_apps, launch_app) : NULL;
        if (app != NULL) {
            launcher_launch_game(controller, app);
        }
        return;
    }
    static const char *btn_texts[] = {translatable("OK"), ""};
    lv_obj_t *dialog = lv_msgbox_create_i18n(NULL, locstr("Unable to quit game"),
                                             locstr("Please make sure you are quitting with the same client."),
                                             btn_texts, false);
    lv_obj_add_event_cb(dialog, quit_dialog_cb, LV_EVENT_VALUE_CHANGED, controller);
    lv_obj_center(dialog);
}

static void quit_dialog_cb(lv_event_t *event) {
    lv_obj_t *dialog = lv_event_get_current_target(event);
    lv_msgbox_close_async(dialog);
}

static void actions_click_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    uint16_t index = lv_btnmatrix_get_selected_btn(controller->actions);
    const action_cb_t *actions = lv_obj_get_user_data(controller->actions);
    actions[index](controller, controller->actions, index);
}

static void action_cb_wol(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(index);
    lv_btnmatrix_set_btn_ctrl_all(buttons, LV_BTNMATRIX_CTRL_DISABLED);
    pcmanager_send_wol(pcmanager, &controller->uuid, send_wol_cb, NULL);
}

static void action_cb_host_reload(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(index);
    lv_btnmatrix_set_btn_ctrl_all(buttons, LV_BTNMATRIX_CTRL_DISABLED);
    pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
}

static void action_cb_pair(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(buttons);
    LV_UNUSED(index);
    pair_dialog_open(&controller->uuid);
}

static void open_context_menu(apps_fragment_t *fragment, appitem_viewholder_t *holder) {
    const apploader_item_t *app = apploader_list_item_by_id(fragment->apploader_apps, holder->app_id);
    assert(app != NULL);
    lv_obj_t *msgbox = lv_msgbox_create(NULL, app_display_name(app->base.name), NULL, NULL, false);
    lv_obj_set_user_data(msgbox, (void *) holder);
    lv_obj_t *content = lv_msgbox_get_content(msgbox);
    lv_obj_add_flag(content, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);

    lv_obj_add_event_cb(content, context_menu_cancel_cb, LV_EVENT_CANCEL, fragment);
    lv_obj_add_event_cb(content, context_menu_click_cb, LV_EVENT_SHORT_CLICKED, fragment);

    int currentId = pcmanager_server_current_app(pcmanager, &fragment->uuid);
    if (!currentId || currentId == app->base.id) {
        lv_obj_t *start_btn = lv_list_add_btn(content, NULL,
                                              currentId == app->base.id ? locstr("Resume streaming")
                                                                        : locstr("Start streaming"));
        lv_obj_add_flag(start_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_set_user_data(start_btn, launcher_launch_game);
    }

    if (currentId) {
        lv_obj_t *quit_btn = lv_list_add_btn(content, NULL, locstr("Stop streaming"));
        lv_obj_add_flag(quit_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_set_user_data(quit_btn, launcher_quit_game);
    }
    lv_obj_t *fav_btn = lv_list_add_btn(content, NULL, app->fav ? locstr("Unstar") : locstr("Star"));
    lv_obj_add_flag(fav_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_user_data(fav_btn, launcher_toggle_fav);

    lv_obj_t *hide_btn = lv_list_add_btn(content, NULL, app->hidden ? locstr("Unhide") : locstr("Hide"));
    lv_obj_add_flag(hide_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_user_data(hide_btn, launcher_toggle_hidden);

    lv_obj_t *info_btn = lv_list_add_btn(content, NULL, locstr("Info"));
    lv_obj_add_flag(info_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_user_data(info_btn, app_detail_dialog);

    lv_obj_t *cancel_btn = lv_list_add_btn(content, NULL, locstr("Cancel"));
    lv_obj_add_flag(cancel_btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_center(msgbox);
}

static void context_menu_cancel_cb(lv_event_t *e) {
    lv_obj_t *target = lv_event_get_target(e);
    if (target->parent != lv_event_get_current_target(e)) { return; }
    lv_msgbox_close(lv_event_get_current_target(e)->parent);
}

static void context_menu_click_cb(lv_event_t *e) {
    lv_obj_t *target = lv_event_get_target(e);
    lv_obj_t *current_target = lv_event_get_current_target(e);
    if (target->parent != current_target) { return; }
    lv_obj_t *mbox = lv_event_get_current_target(e)->parent;
    apps_fragment_t *self = lv_event_get_user_data(e);
    appitem_viewholder_t *holder = lv_obj_get_user_data(mbox);
    const apploader_item_t *app = apploader_list_item_by_id(self->apploader_apps, holder->app_id);
    assert(app != NULL);
    if (lv_obj_get_user_data(target) == launcher_quit_game) {
        launcher_quit_game(self);
    } else if (lv_obj_get_user_data(target) == launcher_launch_game) {
        launcher_launch_game(self, app);
    } else if (lv_obj_get_user_data(target) == launcher_toggle_fav) {
        launcher_toggle_fav(self, app);
    } else if (lv_obj_get_user_data(target) == launcher_toggle_hidden) {
        launcher_toggle_hidden(self, app);
    } else if (lv_obj_get_user_data(target) == app_detail_dialog) {
        app_detail_dialog(self, app);
    }
    lv_msgbox_close_async(mbox);
}

static void app_detail_dialog(apps_fragment_t *fragment, const apploader_item_t *app) {
    LV_UNUSED(fragment);
    static const char *btn_txts[] = {translatable("OK"), ""};
    lv_obj_t *msgbox = lv_msgbox_create_i18n(NULL, app_display_name(app->base.name), "text", btn_txts, false);
    lv_obj_t *msgobj = lv_msgbox_get_text(msgbox);
    lv_label_set_text_fmt(msgobj,
                          "ID: %d\n"
                          "Support HDR: %s",
                          app->base.id, app->base.hdr ? "Yes" : "No");
    lv_obj_center(msgbox);
    lv_obj_add_event_cb(msgbox, app_detail_click_cb, LV_EVENT_CLICKED, NULL);
}

static void app_detail_click_cb(lv_event_t *event) {
    lv_msgbox_close(lv_event_get_current_target(event));
}

static void set_actions(apps_fragment_t *controller, const char **labels, const action_cb_t *callbacks) {
    lv_btnmatrix_set_map(controller->actions, labels);
    int num_actions = 0;
    for (int i = 0; labels[i][0] != '\0'; i++) {
        num_actions++;
    }
    lv_obj_set_style_min_width(controller->actions, LV_PCT(20 * num_actions), 0);
    lv_obj_set_user_data(controller->actions, (void *) callbacks);
}


static lv_gridview_data_change_t *apps_list_detect_change(const apploader_list_t *old_list,
                                                          const apploader_list_t *new_list, int *num_changes) {
    if (old_list == NULL && new_list == NULL) {
        *num_changes = 0;
        return NULL;
    } else if ((old_list != NULL) != (new_list != NULL)) {
        *num_changes = -1;
        return NULL;
    } else if (old_list->count != new_list->count) {
        *num_changes = -1;
        return NULL;
    }
    for (int i = 0; i < old_list->count; i++) {
        if (old_list->items[i].base.id != new_list->items[i].base.id) {
            *num_changes = -1;
            return NULL;
        }
    }
    *num_changes = 0;
    return NULL;
}