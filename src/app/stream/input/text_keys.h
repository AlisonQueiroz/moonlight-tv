#pragma once

#include <stdbool.h>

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
