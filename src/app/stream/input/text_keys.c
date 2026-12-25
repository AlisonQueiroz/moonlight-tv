#include "text_keys.h"
#include "vk.h"

#include <string.h>

#define DEAD_ACUTE {VK_OEM_4, false, false}
#define DEAD_GRAVE {VK_OEM_4, true, false}
#define DEAD_TILDE {VK_OEM_7, false, false}
#define DEAD_CIRCUMFLEX {VK_OEM_7, true, false}
#define DEAD_DIAERESIS {VK_6, true, false}

static bool br_symbol_stroke(char c, text_key_stroke_t *stroke);

static bool br_dead_key(char c, text_key_stroke_t *stroke);

static int br_latin1_strokes(unsigned char c, text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX]);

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
            {'<',  VK_OEM_COMMA,  true},
            {'>',  VK_OEM_PERIOD, true},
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

int text_key_strokes(const char *text, bool br_layout, text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX], size_t *size) {
    *size = 1;
    while ((text[*size] & 0xC0) == 0x80) { (*size)++; }
    memset(strokes, 0, sizeof(text_key_stroke_t) * TEXT_KEY_STROKES_MAX);
    if (*size == 1 && text_key_from_char(text[0], &strokes[0].key, &strokes[0].shift)) {
        return 1;
    }
    if (!br_layout) {
        return 0;
    }
    if (*size == 1) {
        if (br_symbol_stroke(text[0], &strokes[0])) {
            return 1;
        }
        if (br_dead_key(text[0], &strokes[0])) {
            strokes[1].key = VK_SPACE;
            return 2;
        }
    } else if (*size == 2 && (unsigned char) text[0] == 0xC3) {
        return br_latin1_strokes((unsigned char) text[1], strokes);
    }
    return 0;
}

static bool br_symbol_stroke(char c, text_key_stroke_t *stroke) {
    static const struct {
        char c;
        text_key_stroke_t stroke;
    } symbols[] = {
            /* The key of this one isn't known by all the hosts, but it's also on W */
            {'?',  {VK_W,       false, true}},
            {';',  {VK_OEM_2,   false, false}},
            {':',  {VK_OEM_2,   true,  false}},
            {'\'', {VK_OEM_3,   false, false}},
            {'"',  {VK_OEM_3,   true,  false}},
            {'[',  {VK_OEM_6,   false, false}},
            {'{',  {VK_OEM_6,   true,  false}},
            {']',  {VK_OEM_5,   false, false}},
            {'}',  {VK_OEM_5,   true,  false}},
            {'\\', {VK_OEM_102, false, false}},
            {'|',  {VK_OEM_102, true,  false}},
    };
    for (size_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++) {
        if (symbols[i].c == c) {
            *stroke = symbols[i].stroke;
            return true;
        }
    }
    return false;
}

static bool br_dead_key(char c, text_key_stroke_t *stroke) {
    static const text_key_stroke_t grave = DEAD_GRAVE, tilde = DEAD_TILDE, circumflex = DEAD_CIRCUMFLEX;
    switch (c) {
        case '`':
            *stroke = grave;
            return true;
        case '~':
            *stroke = tilde;
            return true;
        case '^':
            *stroke = circumflex;
            return true;
        default:
            return false;
    }
}

/** @param c Second byte of the characters from U+00C0 to U+00FF */
static int br_latin1_strokes(unsigned char c, text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX]) {
    static const struct {
        unsigned char c;
        text_key_stroke_t dead;
        short key;
    } letters[] = {
            {0x80, DEAD_GRAVE,      VK_A},
            {0x81, DEAD_ACUTE,      VK_A},
            {0x82, DEAD_CIRCUMFLEX, VK_A},
            {0x83, DEAD_TILDE,      VK_A},
            {0x84, DEAD_DIAERESIS,  VK_A},
            {0x88, DEAD_GRAVE,      VK_E},
            {0x89, DEAD_ACUTE,      VK_E},
            {0x8A, DEAD_CIRCUMFLEX, VK_E},
            {0x8B, DEAD_DIAERESIS,  VK_E},
            {0x8C, DEAD_GRAVE,      VK_I},
            {0x8D, DEAD_ACUTE,      VK_I},
            {0x8E, DEAD_CIRCUMFLEX, VK_I},
            {0x8F, DEAD_DIAERESIS,  VK_I},
            {0x91, DEAD_TILDE,      VK_N},
            {0x92, DEAD_GRAVE,      VK_O},
            {0x93, DEAD_ACUTE,      VK_O},
            {0x94, DEAD_CIRCUMFLEX, VK_O},
            {0x95, DEAD_TILDE,      VK_O},
            {0x96, DEAD_DIAERESIS,  VK_O},
            {0x99, DEAD_GRAVE,      VK_U},
            {0x9A, DEAD_ACUTE,      VK_U},
            {0x9B, DEAD_CIRCUMFLEX, VK_U},
            {0x9C, DEAD_DIAERESIS,  VK_U},
    };
    /* Lower case letters are 0x20 after the upper case ones */
    bool upper = c < 0xA0;
    unsigned char upper_c = upper ? c : (unsigned char) (c - 0x20);
    if (upper_c == 0x87) {
        strokes[0].key = VK_OEM_1;
        strokes[0].shift = upper;
        return 1;
    }
    for (size_t i = 0; i < sizeof(letters) / sizeof(letters[0]); i++) {
        if (letters[i].c == upper_c) {
            strokes[0] = letters[i].dead;
            strokes[1].key = letters[i].key;
            strokes[1].shift = upper;
            return 2;
        }
    }
    return 0;
}
