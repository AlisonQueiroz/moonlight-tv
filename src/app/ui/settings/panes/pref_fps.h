#pragma once

#include "pref_obj.h"

lv_obj_t *pref_dropdown_fps(lv_obj_t *parent, const int *options, int max, int *value);

/** Selects one of the listed frame rates, and stores it. Does nothing if it is not listed. */
void pref_dropdown_fps_set(lv_obj_t *dropdown, int fps);