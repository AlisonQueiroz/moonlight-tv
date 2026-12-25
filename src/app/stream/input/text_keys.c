#include "text_keys.h"
#include "vk.h"

#include <string.h>

bool text_key_from_char(char c, short *key, bool *shift) {
    static const struct {
        char c;
        short key;
        bool shift;
    } symbols[] = {
            {' ',  VK_SPACE,      false},
            {'\n', VK_RETURN,     false},
            {'-',  VK_OEM_MINUS,  false},
            {'_',  VK_OEM_MINUS,  true},
            {'=',  VK_OEM_PLUS,   false},
            {'+',  VK_OEM_PLUS,   true},
            {',',  VK_OEM_COMMA,  false},
            {'.',  VK_OEM_PERIOD, false},
            /* The position of this one depends on the layout, except for the numeric keypad */
            {'/',  VK_DIVIDE,     false},
            {'!',  '1',           true},
            {'@',  '2',           true},
            {'#',  '3',           true},
            {'$',  '4',           true},
            {'%',  '5',           true},
            {'&',  '7',           true},
            {'*',  '8',           true},
            {'(',  '9',           true},
            {')',  '0',           true},
    };
    *shift = c >= 'A' && c <= 'Z';
    if ((c >= '0' && c <= '9') || *shift) {
        *key = (short) c;
        return true;
    }
    if (c >= 'a' && c <= 'z') {
        *key = (short) (c - 'a' + 'A');
        return true;
    }
    for (size_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++) {
        if (symbols[i].c == c) {
            *key = symbols[i].key;
            *shift = symbols[i].shift;
            return true;
        }
    }
    return false;
}
