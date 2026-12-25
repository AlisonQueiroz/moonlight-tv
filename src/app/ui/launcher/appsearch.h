#pragma once

#include "backend/apploader/apploader.h"

/**
 * Whether the name has every word of the query, in any order. Case and accents of latin letters are ignored.
 * The group is part of the name here, so "wii mario" finds "Nintendo | Wii - Mario Kart".
 */
bool app_search_matches(const char *name, const char *query);

/**
 * List of the apps matching the query. It borrows the names from the full list, so it has to be freed first, with free().
 */
apploader_list_t *app_search_list(const apploader_list_t *apps, const char *query);
