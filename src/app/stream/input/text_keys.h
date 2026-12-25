#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Key that types an ASCII character, for characters on the same key of most Latin keyboard layouts.
 *
 * Hosts may have to type text in ways that games don't understand (Sunshine on Linux uses Ctrl+Shift+U and the code of
 * the character), while keys work everywhere.
 *
 * @param key Virtual key code
 * @param shift Whether shift has to be held
 * @return false if the character has to be sent as text
 */
bool text_key_from_char(char c, short *key, bool *shift);

typedef struct text_key_stroke_t {
    short key;
    bool shift;
    bool altgr;
} text_key_stroke_t;

#define TEXT_KEY_STROKES_MAX 2

/**
 * Same as text_key_from_char, for a UTF-8 character. Characters with accents may take two strokes (dead keys).
 *
 * @param text UTF-8 text, only the first character is used
 * @param br_layout Whether the host is expected to use the Brazilian ABNT2 layout. It has more characters available
 * @param size Size of the first character, in bytes
 * @return Number of strokes, 0 if the character has to be sent as text
 */
int text_key_strokes(const char *text, bool br_layout, text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX], size_t *size);
