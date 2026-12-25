#include "e2e_base.h"
#include "backend/pcmanager/pclist.h"
#include "backend/pcmanager/priv.h"
#include "lv_gridview.h"
#include "ui/launcher/appgroups.h"
#include "ui/launcher/appsearch.h"
#include "ui/launcher/apps.controller.h"
#include "ui/launcher/launcher.controller.h"

static apps_fragment_t *apps;
static launcher_fragment_t *launcher;

/* Stands in for the launcher, which the apps fragment only needs for its focus group. */
static lv_obj_t *launcher_stub_create_obj(lv_fragment_t *self, lv_obj_t *container) {
    ((launcher_fragment_t *) self)->detail_group = lv_group_create();
    lv_obj_t *obj = lv_obj_create(container);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    return obj;
}

static const lv_fragment_class_t launcher_stub_class = {
        .create_obj_cb = launcher_stub_create_obj,
        .instance_size = sizeof(launcher_fragment_t),
};

static void open_apps(void) {
    lv_fragment_t *fragment = lv_fragment_create(&launcher_stub_class, NULL);
    launcher = (launcher_fragment_t *) fragment;
    lv_fragment_manager_push(app.ui.fm, fragment, &app.ui.container);
    apps_fragment_arg_t arg = {.global = &app};
    apps = (apps_fragment_t *) lv_fragment_create(&apps_controller_class, &arg);
    lv_fragment_manager_replace(fragment->child_manager, &apps->base, &fragment->obj);
    lv_group_add_obj(launcher->detail_group, apps->applist);
    lv_group_add_obj(launcher->detail_group, apps->searchkeys);
    app_input_set_group(&app.ui.input, launcher->detail_group);
    waitFor(50);
}

static const char *grouped[] = {"Desktop", "Nintendo | DS - Pokemon Diamond", "Nintendo | GBA - Pokemon Emerald",
                                "Nintendo | SNES - Donkey Kong Country 3 - Dixie Kong's Double Trouble!",
                                "Sega | Golden Axe", "Sega | Streets of Rage 2", "Steam | Cuphead", NULL};
static const char *plain[] = {"Desktop", "Cuphead", NULL};

static void load(const char *names[], int hidden_from) {
    int count = 0;
    while (names[count] != NULL) { count++; }
    apploader_list_t *list = calloc(1, sizeof(apploader_list_t) + count * sizeof(apploader_item_t));
    list->count = count;
    list->items = (apploader_item_t *) (list + 1);
    for (int i = 0; i < count; i++) {
        list->items[i].base.id = i + 1;
        list->items[i].base.name = strdup(names[i]);
        list->items[i].hidden = hidden_from >= 0 && i >= hidden_from;
    }
    /* Hands the list to the same callback the apploader uses, i.e. appload_loaded() */
    apps->apploader_cb.data(list, apps);
    /* There's no host in the tests, so the view never gets to the state that shows the list */
    lv_obj_clear_flag(apps->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(apps->appload, LV_OBJ_FLAG_HIDDEN);
    if (apps->groups != NULL && !apps->searching) { lv_obj_clear_flag(apps->grouptabs, LV_OBJ_FLAG_HIDDEN); }
    waitFor(100);
}

static void assert_titles(const char *expected[]) {
    int i = 0;
    for (; expected[i] != NULL; i++) {
        lv_obj_t *cell = lv_gridview_get_item_view(apps->applist, i);
        TEST_ASSERT_NOT_NULL(cell);
        const appitem_viewholder_t *holder = lv_obj_get_user_data(cell);
        /* Long names end with dots until they are focused */
        const char *text = lv_label_get_text(holder->title), *dots = strstr(text, "...");
        TEST_ASSERT_EQUAL_STRING_LEN(expected[i], text, dots != NULL ? dots - text : strlen(expected[i]) + 1);
        TEST_ASSERT_FALSE(lv_obj_has_flag(holder->title, LV_OBJ_FLAG_HIDDEN));
    }
    TEST_ASSERT_NULL(lv_gridview_get_item_view(apps->applist, i));
}

static void assert_groups(const char *expected[]) {
    int i = 0;
    for (; expected[i] != NULL; i++) {
        TEST_ASSERT_EQUAL_STRING(expected[i], apps->groups[i]);
    }
    TEST_ASSERT_EQUAL_STRING("", apps->groups[i]);
}

static const char *sega[] = {"Golden Axe", "Streets of Rage 2", NULL};

static void key(SDL_Keycode code) {
    fakeKeyPress(code);
    waitFor(150);
}

static void screenshot(const char *name) {
    const char *dir = getenv("SCREENSHOT_DIR");
    if (dir == NULL) { return; }
    char cmd[512];
    waitFor(500);
    snprintf(cmd, sizeof(cmd), "import -window root %s/%s.png", dir, name);
    TEST_ASSERT_EQUAL_INT(0, system(cmd));
}

void test_display_name(void) {
    TEST_ASSERT_EQUAL_STRING("Golden Axe", app_display_name("Sega | Golden Axe"));
    TEST_ASSERT_EQUAL_STRING("Golden Axe", app_display_name("Golden Axe"));
    TEST_ASSERT_EQUAL_STRING(" | Golden Axe", app_display_name(" | Golden Axe"));
}

void test_no_groups_no_tabs(void) {
    open_apps();
    load(plain, -1);
    TEST_ASSERT_NULL(apps->groups);
    TEST_ASSERT_TRUE(lv_obj_has_flag(apps->grouptabs, LV_OBJ_FLAG_HIDDEN));
    TEST_ASSERT_EQUAL_INT(lv_obj_get_height(lv_obj_get_parent(apps->applist)), lv_obj_get_height(apps->applist));
    assert_titles(plain);
}

void test_groups_filter_with_keys(void) {
    open_apps();
    load(grouped, -1);
    assert_groups((const char *[]) {"All", "Nintendo", "Sega", "Steam", NULL});
    TEST_ASSERT_NOT_NULL(lv_gridview_get_item_view(apps->applist, 6));

    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 1);
    screenshot("all");
    key(SDLK_UP);
    TEST_ASSERT_EQUAL_PTR(apps->grouptabs, lv_group_get_focused(launcher->detail_group));
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    TEST_ASSERT_EQUAL_STRING("Sega", apps->selected_group);
    assert_titles(sega);
    screenshot("tabs");

    /* Refreshing the list keeps the group, and the focus on the tabs */
    load(grouped, -1);
    assert_titles(sega);
    TEST_ASSERT_EQUAL_PTR(apps->grouptabs, lv_group_get_focused(launcher->detail_group));

    key(SDLK_DOWN);
    TEST_ASSERT_EQUAL_PTR(apps->applist, lv_group_get_focused(launcher->detail_group));
    TEST_ASSERT_EQUAL_INT(0, lv_gridview_get_focused_index(apps->applist));
    screenshot("sega");

    /* Shoulder buttons, they always leave the first app selected */
    lv_gridview_focus(apps->applist, -1);
    key(SDLK_HOME);
    TEST_ASSERT_EQUAL_STRING("Nintendo", apps->selected_group);
    TEST_ASSERT_EQUAL_INT(0, lv_gridview_get_focused_index(apps->applist));
    screenshot("nintendo");
    key(SDLK_HOME);
    key(SDLK_HOME);
    TEST_ASSERT_NULL(apps->selected_group);
    for (int i = 0; i < 5; i++) { key(SDLK_END); }
    TEST_ASSERT_EQUAL_STRING("Steam", apps->selected_group);
}

void test_group_gone_shows_everything(void) {
    open_apps();
    load(grouped, -1);
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 0);
    key(SDLK_END);
    key(SDLK_END);
    assert_titles(sega);

    /* Hidden apps don't make a group, here Sega and Steam */
    load(grouped, 4);
    assert_groups((const char *[]) {"All", "Nintendo", NULL});
    TEST_ASSERT_NULL(apps->selected_group);

    load(plain, -1);
    TEST_ASSERT_NULL(apps->groups);
    assert_titles(plain);
    load(grouped, -1);
    TEST_ASSERT_NOT_NULL(apps->groups);
}

/* Only the first row goes to the tabs */
void test_up_moves_in_grid_first(void) {
    open_apps();
    load(grouped, -1);
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 1);
    key(SDLK_DOWN);
    TEST_ASSERT_EQUAL_INT(6, lv_gridview_get_focused_index(apps->applist));
    key(SDLK_UP);
    TEST_ASSERT_EQUAL_PTR(apps->applist, lv_group_get_focused(launcher->detail_group));
    TEST_ASSERT_EQUAL_INT(1, lv_gridview_get_focused_index(apps->applist));
    /* The second row has 2 items */
    lv_gridview_focus(apps->applist, 4);
    key(SDLK_DOWN);
    TEST_ASSERT_EQUAL_INT(6, lv_gridview_get_focused_index(apps->applist));
    key(SDLK_UP);
    key(SDLK_UP);
    TEST_ASSERT_EQUAL_PTR(apps->grouptabs, lv_group_get_focused(launcher->detail_group));
}

static const char *many[] = {"Desktop", "Arcade | A", "Dreamcast | B", "Emulators | C", "Game Boy | D", "Indie | E",
                             "Nintendo | F", "PC | G", "PlayStation | H", "Racing | I", "Sega | J", "Sports | K",
                             "Steam | L", "Xbox | M", NULL};

static lv_coord_t tabs_scroll(void) { return lv_obj_get_scroll_x(lv_obj_get_parent(apps->grouptabs)); }

static void assert_tab_visible(uint16_t index) {
    waitFor(500);
    lv_area_t bar, tab = ((lv_btnmatrix_t *) apps->grouptabs)->button_areas[index];
    lv_obj_get_coords(lv_obj_get_parent(apps->grouptabs), &bar);
    lv_area_move(&tab, apps->grouptabs->coords.x1, apps->grouptabs->coords.y1);
    TEST_ASSERT_TRUE(_lv_area_is_in(&tab, &bar, 0));
}

void test_few_tabs_dont_scroll(void) {
    open_apps();
    load(grouped, -1);
    lv_obj_t *bar = lv_obj_get_parent(apps->grouptabs);
    TEST_ASSERT_EQUAL_INT(lv_obj_get_width(bar), lv_obj_get_width(apps->grouptabs));
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 0);
    key(SDLK_UP);
    for (int i = 0; i < 5; i++) { key(SDLK_RIGHT); }
    waitFor(500);
    TEST_ASSERT_EQUAL_INT(0, tabs_scroll());
}

void test_many_tabs_scroll(void) {
    open_apps();
    load(many, -1);
    lv_obj_t *bar = lv_obj_get_parent(apps->grouptabs);
    lv_coord_t end = lv_obj_get_width(apps->grouptabs) - lv_obj_get_width(bar);
    TEST_ASSERT_GREATER_THAN(0, end);
    TEST_ASSERT_EQUAL_INT(0, tabs_scroll());
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 0);
    key(SDLK_UP);
    TEST_ASSERT_EQUAL_INT(0, tabs_scroll());
    screenshot("many_start");
    for (int i = 1; i <= 13; i++) {
        key(SDLK_RIGHT);
        assert_tab_visible(i);
        if (i == 9) { screenshot("many_middle"); }
    }
    TEST_ASSERT_EQUAL_STRING("Xbox", apps->selected_group);
    /* Search is the last one */
    key(SDLK_RIGHT);
    assert_tab_visible(14);
    TEST_ASSERT_EQUAL_INT(end, tabs_scroll());
    screenshot("many_end");

    /* Shoulder buttons with the focus on the tabs */
    key(SDLK_END);
    TEST_ASSERT_EQUAL_STRING("Xbox", apps->selected_group);
    TEST_ASSERT_EQUAL_INT(13, lv_btnmatrix_get_selected_btn(apps->grouptabs));
    for (int i = 0; i < 9; i++) { key(SDLK_HOME); }
    TEST_ASSERT_EQUAL_STRING("Game Boy", apps->selected_group);
    assert_tab_visible(4);
    for (int i = 0; i < 6; i++) { key(SDLK_HOME); }
    TEST_ASSERT_NULL(apps->selected_group);
    for (int i = 0; i < 13; i++) { key(SDLK_END); }
    TEST_ASSERT_EQUAL_STRING("Xbox", apps->selected_group);
    TEST_ASSERT_EQUAL_PTR(apps->grouptabs, lv_group_get_focused(launcher->detail_group));

    /* From the apps, faster than the animation */
    key(SDLK_DOWN);
    for (int i = 0; i < 13; i++) { fakeKeyPress(SDLK_HOME); waitFor(40); }
    TEST_ASSERT_NULL(apps->selected_group);
    assert_tab_visible(0);
    TEST_ASSERT_EQUAL_INT(0, tabs_scroll());

    /* Coming back from the search, or with other apps, the group is still visible */
    for (int i = 0; i < 12; i++) { key(SDLK_END); }
    TEST_ASSERT_EQUAL_STRING("Steam", apps->selected_group);
    key(SDLK_BACKSPACE);
    key(SDLK_ESCAPE);
    assert_tab_visible(12);
    many[1] = "Desktop 2";
    load(many, -1);
    TEST_ASSERT_EQUAL_STRING("Steam", apps->selected_group);
    assert_tab_visible(11);
    many[1] = "Arcade | A";
    load(grouped, -1);
    waitFor(500);
    TEST_ASSERT_EQUAL_INT(0, tabs_scroll());
}

void test_search_matches(void) {
    TEST_ASSERT_TRUE(app_search_matches("Steam | ABZ\u00db", "ABZU"));
    TEST_ASSERT_TRUE(app_search_matches("Nintendo | Wii - Mario Kart Wii", "mario WII"));
    TEST_ASSERT_TRUE(app_search_matches("Pok\u00e9mon", "POKEMON "));
    TEST_ASSERT_FALSE(app_search_matches("Pok\u00e9mon", "POKEMON X"));
    TEST_ASSERT_TRUE(app_search_matches("Anything", ""));
}

void test_search(void) {
    open_apps();
    load(grouped, -1);
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 0);
    key(SDLK_END);
    key(SDLK_END);
    key(SDLK_UP);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    TEST_ASSERT_EQUAL_STRING("Steam", apps->selected_group);
    key(SDLK_RETURN);
    TEST_ASSERT_TRUE(apps->searching);
    TEST_ASSERT_EQUAL_PTR(apps->searchkeys, lv_group_get_focused(launcher->detail_group));
    TEST_ASSERT_EQUAL_STRING("", apps->search_query);

    /* D is below E, G is 2 to its right */
    key(SDLK_DOWN);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    key(SDLK_RIGHT);
    key(SDLK_RETURN);
    TEST_ASSERT_EQUAL_STRING("G", apps->search_query);
    screenshot("search");
    assert_titles((const char *[]) {"GBA - Pokemon Emerald", "SNES - Donkey Kong Country 3 - Dixie Kong's Double Trouble!",
                                    "Golden Axe", "Streets of Rage 2", NULL});
    /* Refreshing the list keeps the search */
    load(grouped, -1);
    TEST_ASSERT_EQUAL_PTR(apps->searchkeys, lv_group_get_focused(launcher->detail_group));
    TEST_ASSERT_NULL(lv_gridview_get_item_view(apps->applist, 4));

    key(SDLK_UP);
    key(SDLK_UP);
    key(SDLK_UP);
    TEST_ASSERT_EQUAL_PTR(apps->applist, lv_group_get_focused(launcher->detail_group));
    TEST_ASSERT_EQUAL_INT(0, lv_gridview_get_focused_index(apps->applist));
    key(SDLK_DOWN);
    TEST_ASSERT_EQUAL_PTR(apps->searchkeys, lv_group_get_focused(launcher->detail_group));
    key(SDLK_BACKSPACE);
    TEST_ASSERT_EQUAL_STRING("", apps->search_query);
    TEST_ASSERT_NOT_NULL(lv_gridview_get_item_view(apps->applist, 4));

    /* Back to the group */
    key(SDLK_ESCAPE);
    TEST_ASSERT_FALSE(apps->searching);
    TEST_ASSERT_EQUAL_PTR(apps->applist, lv_group_get_focused(launcher->detail_group));
    assert_titles((const char *[]) {"Cuphead", NULL});
    TEST_ASSERT_FALSE(lv_obj_has_flag(apps->grouptabs, LV_OBJ_FLAG_HIDDEN));

    /* Without groups there are no tabs, but there's still the button */
    load(plain, -1);
    key(SDLK_BACKSPACE);
    TEST_ASSERT_TRUE(apps->searching);
    key(SDLK_ESCAPE);
    assert_titles(plain);
    TEST_ASSERT_EQUAL_INT(lv_obj_get_height(lv_obj_get_parent(apps->applist)), lv_obj_get_height(apps->applist));
}

static lv_obj_t *top_dialog(void) {
    for (int i = (int) lv_obj_get_child_cnt(lv_layer_top()) - 1; i >= 0; i--) {
        lv_obj_t *backdrop = lv_obj_get_child(lv_layer_top(), i);
        lv_obj_t *child = lv_obj_get_child(backdrop, 0);
        if (child != NULL && lv_obj_check_type(child, &lv_msgbox_class)) { return child; }
    }
    return NULL;
}

/** A host where the app with this ID is open */
static void set_current_app(int id) {
    static uuidstr_t uuid;
    uuidstr_fromstr(&uuid, "6d22414b-0000-0000-0000-000000000001");
    SERVER_DATA *server = serverdata_new();
    server->uuid = strdup((const char *) &uuid);
    server->hostname = strdup("Test");
    server->paired = true;
    server->serverInfo.address = strdup("127.0.0.1");
    server->currentGame = id;
    SERVER_STATE state = {.code = SERVER_STATE_AVAILABLE};
    pclist_upsert(pcmanager, &uuid, &state, server);
    apps->uuid = uuid;
}

/* Starting something else while an app is open asks before quitting it */
void test_switch_app_asks(void) {
    open_apps();
    load(grouped, -1);
    set_current_app(5);
    load(grouped, -1);
    lv_group_focus_obj(apps->applist);
    lv_gridview_focus(apps->applist, 6);
    key(SDLK_RETURN);
    lv_obj_t *dialog = top_dialog();
    TEST_ASSERT_NOT_NULL(dialog);
    TEST_ASSERT_EQUAL_STRING("Cuphead", lv_label_get_text(lv_msgbox_get_title(dialog)));
    TEST_ASSERT_NOT_NULL(strstr(lv_label_get_text(lv_msgbox_get_text(dialog)), "Golden Axe"));
    screenshot("switch");

    /* Back closes it, and nothing happens */
    key(SDLK_ESCAPE);
    TEST_ASSERT_NULL(top_dialog());
    TEST_ASSERT_EQUAL_INT(5, pcmanager_server_current_app(pcmanager, &apps->uuid));
    TEST_ASSERT_EQUAL_INT(0, apps->launch_after_quit);

    /* Cancel is what's selected first */
    key(SDLK_RETURN);
    TEST_ASSERT_NOT_NULL(top_dialog());
    key(SDLK_RETURN);
    TEST_ASSERT_NULL(top_dialog());
    TEST_ASSERT_NULL(apps->quit_progress);

    /* The host can't be reached: there's an error, and the other app isn't started */
    key(SDLK_RETURN);
    key(SDLK_RIGHT);
    key(SDLK_RETURN);
    for (int i = 0; i < 100 && apps->quit_progress != NULL; i++) { waitFor(100); }
    TEST_ASSERT_NULL(apps->quit_progress);
    TEST_ASSERT_EQUAL_INT(0, apps->launch_after_quit);
    TEST_ASSERT_NOT_NULL(top_dialog());
    screenshot("switch_failed");
    key(SDLK_RETURN);
    TEST_ASSERT_NULL(top_dialog());

    /* The app that's open has its own menu, without this question */
    lv_gridview_focus(apps->applist, 4);
    key(SDLK_RETURN);
    TEST_ASSERT_NOT_NULL(top_dialog());
    TEST_ASSERT_EQUAL_STRING("Golden Axe", lv_label_get_text(lv_msgbox_get_title(top_dialog())));
    TEST_ASSERT_NULL(lv_msgbox_get_text(top_dialog()));
    key(SDLK_ESCAPE);
    TEST_ASSERT_NULL(top_dialog());
}

/* Starting a stream cancels loading the list, it must be possible to load it again when coming back */
void test_load_after_cancel(void) {
    open_apps();
    set_current_app(0);
    for (int i = 0; i < 20; i++) {
        apploader_load(apps->apploader);
        TEST_ASSERT_EQUAL_INT(APPLOADER_STATE_LOADING, apploader_state(apps->apploader));
        apploader_cancel(apps->apploader);
        for (int j = 0; j < 50 && apploader_state(apps->apploader) == APPLOADER_STATE_LOADING; j++) { waitFor(20); }
        TEST_ASSERT_NOT_EQUAL_INT(APPLOADER_STATE_LOADING, apploader_state(apps->apploader));
    }
}

void initSettings(app_settings_t *settings) {
    settings->fullscreen = false;
    settings->window_state = (window_state_t) {.w = 1280, .h = 720};
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_display_name);
    RUN_TEST(test_no_groups_no_tabs);
    RUN_TEST(test_groups_filter_with_keys);
    RUN_TEST(test_group_gone_shows_everything);
    RUN_TEST(test_up_moves_in_grid_first);
    RUN_TEST(test_few_tabs_dont_scroll);
    RUN_TEST(test_many_tabs_scroll);
    RUN_TEST(test_search_matches);
    RUN_TEST(test_search);
    RUN_TEST(test_switch_app_asks);
    RUN_TEST(test_load_after_cancel);
    return UNITY_END();
}
