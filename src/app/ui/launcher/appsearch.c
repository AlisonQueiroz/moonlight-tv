#include "appsearch.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/** Lower case copy of the text, with accents removed from letters in U+00C0 - U+00FF */
static char *fold(const char *text) {
    static const char latin1[] = "aaaaaaaceeeeiiiidnooooo*ouuuuyts" "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
    char *folded = malloc(strlen(text) + 1), *out = folded;
    for (const unsigned char *c = (const unsigned char *) text; *c != '\0'; c++) {
        if (c[0] == 0xC3 && c[1] >= 0x80 && c[1] <= 0xBF) {
            *out++ = latin1[c[1] - 0x80];
            c++;
        } else {
            *out++ = (char) (*c < 0x80 ? tolower(*c) : *c);
        }
    }
    *out = '\0';
    return folded;
}

bool app_search_matches(const char *name, const char *query) {
    char *folded_name = fold(name), *words = fold(query), *state = NULL;
    bool matches = true;
    for (char *word = strtok_r(words, " ", &state); word != NULL && matches; word = strtok_r(NULL, " ", &state)) {
        matches = strstr(folded_name, word) != NULL;
    }
    free(folded_name);
    free(words);
    return matches;
}

apploader_list_t *app_search_list(const apploader_list_t *apps, const char *query) {
    apploader_list_t *list = malloc(sizeof(apploader_list_t) + apps->count * sizeof(apploader_item_t));
    list->count = 0;
    list->items = (apploader_item_t *) (list + 1);
    for (size_t i = 0; i < apps->count; i++) {
        if (app_search_matches(apps->items[i].base.name, query)) {
            list->items[list->count++] = apps->items[i];
        }
    }
    return list;
}
