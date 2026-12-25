#include "appgroups.h"

#include <stdlib.h>
#include <string.h>

static size_t group_len(const char *name) {
    const char *separator = strstr(name, APP_GROUP_SEPARATOR);
    return separator != NULL ? separator - name : 0;
}

static int group_compare(const void *a, const void *b) {
    return strcoll(*(char *const *) a, *(char *const *) b);
}

const char *app_display_name(const char *name) {
    size_t len = group_len(name);
    return len > 0 ? name + len + strlen(APP_GROUP_SEPARATOR) : name;
}

char **app_groups_create(const apploader_list_t *apps, bool show_hidden, const char *first) {
    static char end[] = "";
    /* First label and end mark */
    char **groups = calloc(apps->count + 2, sizeof(char *));
    int count = 1;
    for (size_t i = 0; i < apps->count; i++) {
        const char *name = apps->items[i].base.name;
        size_t len = group_len(name);
        if (len == 0 || (apps->items[i].hidden && !show_hidden)) { continue; }
        bool found = false;
        for (int j = 1; j < count && !found; j++) {
            found = strlen(groups[j]) == len && strncmp(groups[j], name, len) == 0;
        }
        if (!found) {
            groups[count++] = strndup(name, len);
        }
    }
    if (count == 1) {
        free(groups);
        return NULL;
    }
    qsort(&groups[1], count - 1, sizeof(char *), group_compare);
    groups[0] = (char *) first;
    groups[count] = end;
    return groups;
}

void app_groups_free(char **groups) {
    if (groups == NULL) { return; }
    for (int i = 1; groups[i][0] != '\0'; i++) {
        free(groups[i]);
    }
    free(groups);
}

apploader_list_t *app_group_list(const apploader_list_t *apps, const char *group) {
    apploader_list_t *list = malloc(sizeof(apploader_list_t) + apps->count * sizeof(apploader_item_t));
    list->count = 0;
    list->items = (apploader_item_t *) (list + 1);
    for (size_t i = 0; i < apps->count; i++) {
        const char *name = apps->items[i].base.name;
        if (group != NULL && (strlen(group) != group_len(name) || strncmp(name, group, strlen(group)) != 0)) {
            continue;
        }
        list->items[list->count++] = apps->items[i];
    }
    return list;
}
