#pragma once

#include "backend/apploader/apploader.h"

/**
 * Hosts have no notion of groups, so they are taken from the names: an app called "Group | Name" belongs to "Group",
 * and is shown as "Name".
 */
#define APP_GROUP_SEPARATOR " | "

/** Name to show for an app, without its group. Points into the given string. */
const char *app_display_name(const char *name);

/**
 * Collect the groups of the apps in the list, sorted by name.
 * @param first Label to put before the groups, not copied
 * @return Array of labels ending with "", to be used as button matrix map. NULL if there are no groups.
 * Free it with app_groups_free().
 */
char **app_groups_create(const apploader_list_t *apps, bool show_hidden, const char *first);

void app_groups_free(char **groups);

/**
 * List of the apps in a group. It borrows the names from the full list, so it has to be freed first, with free().
 * @param group NULL for all apps
 */
apploader_list_t *app_group_list(const apploader_list_t *apps, const char *group);
