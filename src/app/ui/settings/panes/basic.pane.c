#include "app.h"
#include "config.h"

#include "pref_obj.h"
#include "pref_fps.h"
#include "pref_res.h"
#include "ui/settings/settings.controller.h"

#include "util/i18n.h"
#include "logging.h"

/** Resolution and bitrate to use for one goal, the rest comes from settings_recommended() for that resolution. */
typedef struct {
    const char *name;
    const char *desc;
    int width, height;
    /** 0 for the recommended one */
    int bitrate;
} stream_profile_t;

// Delay and picture quality measured on the TV that settings_recommended() knows, see deploy/webos/webos4-k5lp
static const stream_profile_t stream_profiles[] = {
    {translatable("Lowest latency"),
     translatable("Fastest response to the controller, in 1080p. For action, racing and fighting games."), 1920, 1080},
    {translatable("Balanced"),
     translatable("Sharper picture in 1440p, with a little more delay."), 2560, 1440},
    {translatable("Best picture"),
     translatable("4K, with the longest delay. For slower games, and ones that your computer runs in 4K at 60 FPS."),
     3840, 2160},
    {translatable("Weak network"),
     translatable("A third of the data, for Wi-Fi or an unstable connection. Less detail in busy scenes."),
     1920, 1080, 20000},
};

#define NUM_PROFILES ((int) (sizeof(stream_profiles) / sizeof(stream_profile_t)))
#define PROFILE_CUSTOM NUM_PROFILES

typedef struct {
    lv_fragment_t base;
    settings_controller_t *parent;
    // Limits of the decoder chosen in settings, which may not be running until the app restarts
    SS4S_VideoCapabilities video_cap;
    const char *video_module;

    // NULL when there are no profiles for this device
    lv_obj_t *profile_dropdown;
    lv_obj_t *profile_desc;
    pref_dropdown_int_entry_t profile_entries[NUM_PROFILES + 1];
    int profile;
    lv_obj_t *res_dropdown;
    lv_obj_t *fps_dropdown;
    lv_obj_t *res_warning;
    lv_obj_t *bitrate_label;
    lv_obj_t *bitrate_slider;
    lv_obj_t *bitrate_recommended;
    lv_obj_t *bitrate_recommended_label;
    lv_obj_t *bitrate_warning;

    pref_dropdown_string_entry_t *lang_entries;
    int lang_entries_len;
} basic_pane_t;

static void pane_ctor(lv_fragment_t *self, void *args);

static void pane_dtor(lv_fragment_t *self);

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container);

static void on_bitrate_changed(lv_event_t *e);

static void on_bitrate_recommended_clicked(lv_event_t *e);

static void on_res_fps_updated(lv_event_t *e);

static void on_fullscreen_updated(lv_event_t *e);

static void update_bitrate_label(basic_pane_t *pane);

static int recommended_bitrate(const basic_pane_t *pane);

static void apply_recommended(basic_pane_t *pane, const settings_recommended_t *best);

static void update_res_warning(basic_pane_t *pane);

static void create_profiles(basic_pane_t *pane, lv_obj_t *view);

static void on_profile_changed(lv_event_t *e);

static void update_profile(basic_pane_t *pane);

static int current_profile(const basic_pane_t *pane);

static bool is_in_use(const basic_pane_t *pane, const settings_recommended_t *settings);

static int max_bitrate(const basic_pane_t *pane);

static void init_locale_entries(basic_pane_t *pane);

static void pref_mark_restart_cb(lv_event_t *e);

static void update_bitrate_hint(basic_pane_t *pane);

static SS4S_VideoCapabilities chosen_video_cap(app_t *app, const char **module_id);

const lv_fragment_class_t settings_pane_basic_cls = {
    .constructor_cb = pane_ctor,
    .destructor_cb = pane_dtor,
    .create_obj_cb = create_obj,
    .instance_size = sizeof(basic_pane_t),
};
#define BITRATE_STEP 1000

static void pane_ctor(lv_fragment_t *self, void *args) {
    basic_pane_t *pane = (basic_pane_t *) self;
    pane->parent = args;
    pane->video_cap = chosen_video_cap(pane->parent->app, &pane->video_module);
#ifdef FEATURE_I18N_LANGUAGE_SETTINGS
    init_locale_entries(pane);
#endif
}

static void pane_dtor(lv_fragment_t *self) {
    basic_pane_t *pane = (basic_pane_t *) self;
#ifdef FEATURE_I18N_LANGUAGE_SETTINGS
    lv_mem_free(pane->lang_entries);
#endif
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    basic_pane_t *pane = (basic_pane_t *) self;
    settings_controller_t *parent = pane->parent;
    app_t *app = parent->app;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_ROW_WRAP);
    create_profiles(pane, view);
    pref_title_label(view, locstr("Resolution and FPS"));


    int max_width = (int) pane->video_cap.maxWidth, max_height = (int) pane->video_cap.maxHeight;
    int native_width = app->ui.width, native_height = app->ui.height;

#if TARGET_WEBOS
    if (parent->panel_width > 0 && parent->panel_height > 0) {
        native_width = parent->panel_width;
        native_height = parent->panel_height;
    }

    commons_log_info("Settings", "Panel native resolution: %d x %d, maximum video resolution: %d x %d",
                     native_width, native_height, max_width, max_height);
#endif
    if (max_width == 0 || max_height == 0) {
        max_width = native_width;
        max_height = native_height;
    }

    settings_recommended_t best;
    if (settings_recommended(3840, 2160, &best)) {
        // Another decoder of this device plays it, and the recommended settings select that decoder
        max_width = native_width;
        max_height = native_height;
    }

    lv_obj_t *res_dropdown = pref_dropdown_res(view, native_width, native_height, max_width, max_height,
                                               &app_configuration->stream.width, &app_configuration->stream.height);
    lv_obj_set_width(res_dropdown, LV_PCT(60));
    pane->res_dropdown = res_dropdown;
    lv_obj_add_event_cb(res_dropdown, on_res_fps_updated, LV_EVENT_VALUE_CHANGED, self);

    unsigned int max_fps = pane->video_cap.maxFps;
#if TARGET_WEBOS
    if (parent->panel_fps > 0 && (max_fps == 0 || parent->panel_fps < max_fps)) {
        max_fps = parent->panel_fps;
    }
#endif
    const static int panel_fps_options[] = {30, 60, 90, 120, 144, 240, 0}, double_fps_options[] = {30, 60, 120, 0};
    const int *fps_options = panel_fps_options;
    // Twice the panel's rate, for the lower latency
    if (max_fps == 60 && settings_recommended(1920, 1080, &best) && best.fps == 120) {
        max_fps = 120;
        fps_options = double_fps_options;
    }
    lv_obj_t *fps_dropdown = pref_dropdown_fps(view, fps_options, (int) max_fps, &app_configuration->stream.fps);
    lv_obj_set_flex_grow(fps_dropdown, 1);
    pane->fps_dropdown = fps_dropdown;
    lv_obj_add_event_cb(fps_dropdown, on_res_fps_updated, LV_EVENT_VALUE_CHANGED, self);

    pane->res_warning = lv_label_create(view);
    lv_obj_add_flag(pane->res_warning, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(pane->res_warning, LV_PCT(100));
    lv_obj_set_style_text_font(pane->res_warning, lv_theme_get_font_small(view), 0);
    lv_obj_set_style_text_color(pane->res_warning, lv_palette_main(LV_PALETTE_AMBER), 0);
    lv_label_set_long_mode(pane->res_warning, LV_LABEL_LONG_WRAP);

    pane->bitrate_label = pref_title_label(view, locstr("Video bitrate"));

    lv_obj_t *bitrate_slider = pref_slider(view, &app_configuration->stream.bitrate, 5000, max_bitrate(pane), BITRATE_STEP);
    lv_obj_set_width(bitrate_slider, LV_PCT(100));
    lv_obj_add_event_cb(bitrate_slider, on_bitrate_changed, LV_EVENT_VALUE_CHANGED, self);
    pane->bitrate_slider = bitrate_slider;

    lv_obj_t *recommended = lv_btn_create(view);
    lv_obj_add_flag(recommended, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_event_cb(recommended, on_bitrate_recommended_clicked, LV_EVENT_CLICKED, self);
    pane->bitrate_recommended = recommended;
    pane->bitrate_recommended_label = lv_label_create(recommended);

    pane->bitrate_warning = lv_label_create(view);
    lv_obj_add_flag(pane->bitrate_warning, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(pane->bitrate_warning, LV_PCT(100));
    lv_obj_set_style_text_font(pane->bitrate_warning, lv_theme_get_font_small(view), 0);
    lv_obj_set_style_text_color(pane->bitrate_warning, lv_palette_main(LV_PALETTE_AMBER), 0);
    lv_label_set_long_mode(pane->bitrate_warning, LV_LABEL_LONG_WRAP);

#if !FEATURE_FORCE_FULLSCREEN
    lv_obj_t *checkbox = pref_checkbox(view, locstr("Fullscreen UI"), &app_configuration->fullscreen, false);
    if (app->ss4s.video_cap.transform & SS4S_VIDEO_CAP_TRANSFORM_AREA_DEST) {
        lv_obj_add_event_cb(checkbox, on_fullscreen_updated, LV_EVENT_VALUE_CHANGED, pane);
    } else {
        lv_obj_add_state(checkbox, LV_STATE_DISABLED);
        pref_desc_label(view, locstr("Can't use windowed UI for this decoder"), false);
    }
#endif

#ifdef FEATURE_I18N_LANGUAGE_SETTINGS
    lv_obj_t *lang_label = pref_title_label(view, "Language");
    if (strcmp(locstr("Language"), "Language") != 0) {
        lv_label_set_text_fmt(lang_label, "%s (Language)", locstr("Language"));
    }

    lv_obj_t *language_dropdown = pref_dropdown_string(view, pane->lang_entries, pane->lang_entries_len,
                                                       &app_configuration->language);
    lv_obj_add_event_cb(language_dropdown, pref_mark_restart_cb, LV_EVENT_VALUE_CHANGED, pane);
    lv_obj_set_width(language_dropdown, LV_PCT(100));
#endif

    update_res_warning(pane);
    update_bitrate_label(pane);
    update_bitrate_hint(pane);

    return view;
}

static void on_bitrate_changed(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    update_bitrate_label(pane);
    update_bitrate_hint(pane);
}

static void on_bitrate_recommended_clicked(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    settings_recommended_t best;
    if (settings_recommended(app_configuration->stream.width, app_configuration->stream.height, &best)) {
        apply_recommended(pane, &best);
    }
    lv_slider_set_value(pane->bitrate_slider, recommended_bitrate(pane) / BITRATE_STEP, LV_ANIM_OFF);
    app_configuration->stream.bitrate = lv_slider_get_value(pane->bitrate_slider) * BITRATE_STEP;
    update_res_warning(pane);
    update_bitrate_label(pane);
    update_bitrate_hint(pane);
}

/** Everything but the bitrate, which needs the limits of the new decoder. */
static void apply_recommended(basic_pane_t *pane, const settings_recommended_t *best) {
    if (pane->video_module == NULL || strcmp(pane->video_module, best->video_module) != 0) {
        free(app_configuration->decoder);
        app_configuration->decoder = strdup(best->decoder);
        pane->video_cap = chosen_video_cap(pane->parent->app, &pane->video_module);
        pane->parent->needs_restart = true;
        lv_slider_set_range(pane->bitrate_slider, 5000 / BITRATE_STEP, max_bitrate(pane) / BITRATE_STEP);
    }
    if (best->hevc) {
        app_configuration->hevc = true;
    }
    pref_dropdown_fps_set(pane->fps_dropdown, best->fps);
}

static void create_profiles(basic_pane_t *pane, lv_obj_t *view) {
    settings_recommended_t best;
    if (!settings_recommended(1920, 1080, &best)) {
        return;
    }
    for (int i = 0; i < NUM_PROFILES; i++) {
        pane->profile_entries[i].name = locstr(stream_profiles[i].name);
        pane->profile_entries[i].value = i;
    }
    pane->profile_entries[PROFILE_CUSTOM].name = locstr("Custom");
    pane->profile_entries[PROFILE_CUSTOM].value = PROFILE_CUSTOM;
    pane->profile = current_profile(pane);

    pref_title_label(view, locstr("Profile"));
    pane->profile_dropdown = pref_dropdown_int(view, pane->profile_entries, NUM_PROFILES + 1, &pane->profile, NULL);
    lv_obj_set_width(pane->profile_dropdown, LV_PCT(100));
    lv_obj_add_event_cb(pane->profile_dropdown, on_profile_changed, LV_EVENT_VALUE_CHANGED, pane);
    pane->profile_desc = pref_desc_label(view, NULL, false);
    lv_obj_set_width(pane->profile_desc, LV_PCT(100));
}

static void on_profile_changed(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    settings_recommended_t best;
    if (pane->profile >= 0 && pane->profile < NUM_PROFILES) {
        const stream_profile_t *profile = &stream_profiles[pane->profile];
        if (settings_recommended(profile->width, profile->height, &best)) {
            pref_dropdown_res_set(pane->res_dropdown, profile->width, profile->height);
            apply_recommended(pane, &best);
            int bitrate = profile->bitrate ? profile->bitrate : best.bitrate;
            lv_slider_set_value(pane->bitrate_slider, bitrate / BITRATE_STEP, LV_ANIM_OFF);
            app_configuration->stream.bitrate = lv_slider_get_value(pane->bitrate_slider) * BITRATE_STEP;
        }
    }
    // "Custom" changes nothing, so the profile that matches the settings gets selected again
    update_res_warning(pane);
    update_bitrate_label(pane);
    update_bitrate_hint(pane);
}

/** Shows the profile that matches the settings, whichever way they were changed. */
static void update_profile(basic_pane_t *pane) {
    if (pane->profile_dropdown == NULL) {
        return;
    }
    pane->profile = current_profile(pane);
    lv_dropdown_set_selected(pane->profile_dropdown, pane->profile);
    lv_label_set_text(pane->profile_desc, pane->profile == PROFILE_CUSTOM
                                          ? locstr("Your own settings. Choose a profile to change them all at once.")
                                          : locstr(stream_profiles[pane->profile].desc));
}

static int current_profile(const basic_pane_t *pane) {
    settings_recommended_t best;
    for (int i = 0; i < NUM_PROFILES; i++) {
        const stream_profile_t *profile = &stream_profiles[i];
        if (app_configuration->stream.width != profile->width || app_configuration->stream.height != profile->height ||
            !settings_recommended(profile->width, profile->height, &best)) {
            continue;
        }
        if (profile->bitrate) {
            best.bitrate = profile->bitrate;
        }
        if (is_in_use(pane, &best)) {
            return i;
        }
    }
    return PROFILE_CUSTOM;
}

static bool is_in_use(const basic_pane_t *pane, const settings_recommended_t *settings) {
    return app_configuration->stream.bitrate == settings->bitrate && app_configuration->stream.fps == settings->fps &&
           (!settings->hevc || app_configuration->hevc) && pane->video_module != NULL &&
           strcmp(pane->video_module, settings->video_module) == 0;
}

static void on_res_fps_updated(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    int bitrate = settings_optimal_bitrate(&pane->video_cap, app_configuration->stream.width,
                                           app_configuration->stream.height, app_configuration->stream.fps);
    if (bitrate > app_configuration->stream.bitrate) {
        lv_slider_set_value(pane->bitrate_slider, bitrate / BITRATE_STEP, LV_ANIM_OFF);
        app_configuration->stream.bitrate = lv_slider_get_value(pane->bitrate_slider) * BITRATE_STEP;
    }
    update_res_warning(pane);
    update_bitrate_label(pane);
    update_bitrate_hint(pane);
}

static void update_res_warning(basic_pane_t *pane) {
    int known_max = settings_max_fps(pane->video_module, app_configuration->hevc, app_configuration->stream.width,
                                     app_configuration->stream.height);
    settings_recommended_t best;
    if (app_configuration->stream.width > 2560 && pane->video_module != NULL &&
        settings_recommended(app_configuration->stream.width, app_configuration->stream.height, &best) &&
        strcmp(pane->video_module, best.video_module) != 0) {
        lv_obj_clear_flag(pane->res_warning, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_static(pane->res_warning, locstr("This decoder plays up to 1440p. Use the recommended settings "
                                                           "for 4K."));
    } else if (known_max > 0 && app_configuration->stream.fps > known_max) {
        lv_obj_clear_flag(pane->res_warning, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_static(pane->res_warning, locstr("This TV plays 120 FPS only up to 1080p, with SMP and H.265. "
                                                           "60 FPS will be used."));
    } else if (app_configuration->stream.width > 1920 && app_configuration->stream.height > 1080 &&
        app_configuration->stream.fps > 60) {
        lv_obj_clear_flag(pane->res_warning, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_static(pane->res_warning, locstr("Your computer may not perform well when using this "
                                                           "resolution and framerate."));
    } else {
        lv_obj_add_flag(pane->res_warning, LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_fullscreen_updated(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    app_set_fullscreen(pane->parent->app, app_configuration->fullscreen);
}

static void update_bitrate_label(basic_pane_t *pane) {
    lv_label_set_text_fmt(pane->bitrate_label, locstr("Video bitrate - %d kbps"), app_configuration->stream.bitrate);
    int recommended = recommended_bitrate(pane);
    bool in_use = app_configuration->stream.bitrate == recommended;
    settings_recommended_t best;
    if (settings_recommended(app_configuration->stream.width, app_configuration->stream.height, &best)) {
        in_use = is_in_use(pane, &best);
        lv_label_set_text_fmt(pane->bitrate_recommended_label,
                              in_use ? locstr("Using recommended: %s, %s, %d FPS, %d Mbps")
                                     : locstr("Use recommended: %s, %s, %d FPS, %d Mbps"),
                              best.decoder_name, best.hevc ? "H.265" : "H.264", best.fps, best.bitrate / 1000);
    } else {
        lv_label_set_text_fmt(pane->bitrate_recommended_label,
                              in_use ? locstr("Using recommended: %d Mbps") : locstr("Use recommended: %d Mbps"),
                              recommended / 1000);
    }
    // Still focusable when there is nothing to change, or the focus would be lost right after a click
    lv_obj_set_style_bg_opa(pane->bitrate_recommended, in_use ? LV_OPA_40 : LV_OPA_COVER, 0);
    update_profile(pane);
}

static int max_bitrate(const basic_pane_t *pane) {
    return pane->video_cap.maxBitrate ? (int) pane->video_cap.maxBitrate : 100000;
}

static int recommended_bitrate(const basic_pane_t *pane) {
    int bitrate = settings_recommended_bitrate(pane->video_module, &pane->video_cap, app_configuration->hevc,
                                               app_configuration->stream.width, app_configuration->stream.height,
                                               app_configuration->stream.fps);
    // What the slider can hold
    bitrate = LV_CLAMP(lv_slider_get_min_value(pane->bitrate_slider), bitrate / BITRATE_STEP,
                       lv_slider_get_max_value(pane->bitrate_slider));
    return bitrate * BITRATE_STEP;
}

static void update_bitrate_hint(basic_pane_t *pane) {
    if (pane->video_cap.suggestedBitrate > 0 &&
        app_configuration->stream.bitrate > pane->video_cap.suggestedBitrate &&
        app_configuration->stream.bitrate > recommended_bitrate(pane)) {
        lv_obj_clear_flag(pane->bitrate_warning, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_static(pane->bitrate_warning, locstr("Higher bitrate may cause performance issue, "
                                                               "try with caution."));
    } else {
        lv_obj_add_flag(pane->bitrate_warning, LV_OBJ_FLAG_HIDDEN);
    }
}

static SS4S_VideoCapabilities chosen_video_cap(app_t *app, const char **module_id) {
    const SS4S_ModulePreferences preferences = {
        .audio_module = app_configuration->audio_backend,
        .video_module = app_configuration->decoder,
    };
    SS4S_ModuleSelection selection = {0};
    SS4S_ModulesSelect(&app->ss4s.modules, &preferences, &selection, false);
    const SS4S_ModuleInfo *module = selection.video_module ? selection.video_module : app->ss4s.selection.video_module;
    *module_id = module ? SS4S_ModuleInfoGetId(module) : NULL;
    if (selection.video_module == NULL || selection.video_module == app->ss4s.selection.video_module) {
        return app->ss4s.video_cap;
    }
    // Its real limits are only known after the restart: offer everything the panel can show
    return (SS4S_VideoCapabilities) {0};
}

static void init_locale_entries(basic_pane_t *pane) {
    pane->lang_entries = lv_mem_alloc(sizeof(pref_dropdown_string_entry_t) * (I18N_LOCALES_LEN + 2));
    lv_memset_00(pane->lang_entries, sizeof(pref_dropdown_string_entry_t) * (I18N_LOCALES_LEN + 2));
    for (int i = 0; i < 2; i++) {
        pref_dropdown_string_entry_t *def_entry = &pane->lang_entries[i];
        const i18n_entry_t *entry = i18n_entry_at(i);
        def_entry->value = entry->locale;
        def_entry->name = locstr(entry->name);
        def_entry->fallback = i == 0;
        pane->lang_entries_len++;
    }
    char *input = strdup(I18N_LOCALES), *tok = NULL, *saveptr = input;
    while ((tok = strtok_r(saveptr, ";", &saveptr)) != NULL) {
        const i18n_entry_t *entry = i18n_entry(tok);
        if (entry) {
            pref_dropdown_string_entry_t *pref_entry = &pane->lang_entries[pane->lang_entries_len];
            pref_entry->value = entry->locale;
            pref_entry->name = entry->name;
            pane->lang_entries_len++;
        }
    }
    free(input);
}

static void pref_mark_restart_cb(lv_event_t *e) {
    basic_pane_t *pane = (basic_pane_t *) lv_event_get_user_data(e);
    settings_controller_t *parent = pane->parent;
    parent->needs_restart |= strcasecmp(i18n_locale(), app_configuration->language) != 0;
}
