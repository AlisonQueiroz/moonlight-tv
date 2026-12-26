/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015-2017 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */
#pragma once

#include <Limelight.h>

#include <stdbool.h>
#include "ss4s/video.h"

typedef struct window_state_t {
    int x, y, w, h;
} window_state_t;

enum {
    TOUCHPAD_MODE_MOUSE = 0,
    TOUCHPAD_MODE_NATIVE = 1,
};

#define TOUCHPAD_SPEED_MIN 25
#define TOUCHPAD_SPEED_MAX 200
#define TOUCHPAD_SPEED_DEFAULT 100

typedef struct app_settings_t {
    STREAM_CONFIGURATION stream;
    int debug_level;
    char *decoder;
    char *audio_backend;
    char *audio_device;
    char *language;
    bool sops;
    bool localaudio;
    bool fullscreen;
    window_state_t window_state;
    int rotate;
    bool unsupported;
    bool quitappafter;
    bool viewonly;
    bool absmouse;
    bool hardware_mouse;
    bool virtual_mouse;
    int touchpad_mode;
    int touchpad_speed;
    bool touchpad_multitouch;
    bool touchpad_natural_scroll;
    bool swap_abxy;
    bool syskey_capture;
    bool hdr;
    bool hevc;
    bool av1;
    int stick_deadzone;

    char *conf_dir;
    char *ini_path;
    char *condb_path;
    char *key_dir;
    bool conf_persistent;
} CONFIGURATION, *PCONFIGURATION, app_settings_t;

typedef struct audio_config_entry_t {
    int configuration;
    const char *value;
    const char *name;
} audio_config_entry_t;

extern const audio_config_entry_t audio_configs[];
extern const size_t audio_config_len;

#define CONF_NAME_MOONLIGHT "moonlight.ini"
#define CONF_NAME_HOSTS "hosts.ini"

#define RES_MERGE(w, h) (((w) & 0xFFFF) << 16 | ((h) & 0xFFFF))

#define RES_720P RES_MERGE(1280, 720)
#define RES_1080P RES_MERGE(1920, 1080)
#define RES_1440P RES_MERGE(2560, 1440)
#define RES_1800P RES_MERGE(3200, 1800)
#define RES_4K RES_MERGE(3840, 2160)

void settings_initialize(app_settings_t *config, char *conf_dir);

bool settings_read(app_settings_t *config);

bool settings_save(app_settings_t *config);

void settings_clear(app_settings_t *config);

int settings_optimal_bitrate(const SS4S_VideoCapabilities *capabilities, int w, int h, int fps);

/**
 * Highest frame rate known to work for this decoder and size, 0 if not known. May be higher than the refresh rate of the panel.
 */
int settings_max_fps(const char *video_module, bool hevc, int w, int h);

/** Full set of stream settings that gave the lowest measured delay for one resolution. */
typedef struct settings_recommended_t {
    /** Decoder group, as stored in app_settings_t.decoder */
    const char *decoder;
    /** Module of that group on this device */
    const char *video_module;
    const char *decoder_name;
    bool hevc;
    int fps;
    int bitrate;
} settings_recommended_t;

/**
 * @return false where nothing was measured: other devices, and other resolutions
 */
bool settings_recommended(int w, int h, settings_recommended_t *result);

/**
 * Bitrate to offer to the user for this decoder and picture size. Measured values are used on the TV they come from
 * (see deploy/webos/webos4-k5lp); anything else gets settings_optimal_bitrate.
 * @param video_module ID of the video decoder module, may be NULL
 * @param hevc Whether H.265 is allowed
 */
int settings_recommended_bitrate(const char *video_module, const SS4S_VideoCapabilities *capabilities, bool hevc,
                                 int w, int h, int fps);

bool audio_config_valid(int config);