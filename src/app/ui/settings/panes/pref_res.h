#pragma once

#include "pref_obj.h"

lv_obj_t *pref_dropdown_res(lv_obj_t *parent, int native_w, int native_h, int max_w, int max_h,
                            int *w_value, int *h_value);

/** Selects one of the listed resolutions, and stores it. Does nothing if it is not listed. */
void pref_dropdown_res_set(lv_obj_t *dropdown, int w, int h);