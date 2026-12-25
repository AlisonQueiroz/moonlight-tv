#include "unity.h"
#include "stream/input/text_keys.h"
#include "stream/input/vk.h"

void setUp(void) {}

void tearDown(void) {}

static void assert_key(char c, short expected_key, bool expected_shift) {
    short key = 0;
    bool shift = !expected_shift;
    TEST_ASSERT_TRUE(text_key_from_char(c, &key, &shift));
    TEST_ASSERT_EQUAL_HEX16(expected_key, key);
    TEST_ASSERT_EQUAL(expected_shift, shift);
}

void test_same_in_most_layouts(void) {
    assert_key('a', VK_A, false);
    assert_key('Z', VK_Z, true);
    assert_key('0', VK_0, false);
    assert_key('/', VK_DIVIDE, false);
    assert_key(' ', VK_SPACE, false);
    assert_key('_', VK_OEM_MINUS, true);
    assert_key('@', VK_2, true);
}

void test_others_are_text(void) {
    short key;
    bool shift;
    for (const char *c = "?;:'\"^~\xC3\xA7"; *c != '\0'; c++) {
        TEST_ASSERT_FALSE(text_key_from_char(*c, &key, &shift));
    }
}

static void assert_strokes(const char *text, int count, short key0, bool shift0, bool altgr0, short key1, bool shift1) {
    text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX];
    size_t size = 0;
    TEST_ASSERT_EQUAL_MESSAGE(count, text_key_strokes(text, true, strokes, &size), text);
    TEST_ASSERT_EQUAL_HEX16(key0, strokes[0].key);
    TEST_ASSERT_EQUAL(shift0, strokes[0].shift);
    TEST_ASSERT_EQUAL(altgr0, strokes[0].altgr);
    TEST_ASSERT_EQUAL_HEX16(key1, strokes[1].key);
    TEST_ASSERT_EQUAL(shift1, strokes[1].shift);
}

void test_br_layout(void) {
    assert_strokes("a", 1, VK_A, false, false, 0, false);
    assert_strokes("?", 1, VK_W, false, true, 0, false);
    assert_strokes(":", 1, VK_OEM_2, true, false, 0, false);
    assert_strokes("~", 2, VK_OEM_7, false, false, VK_SPACE, false);
    assert_strokes("\xC3\xA7", 1, VK_OEM_1, false, false, 0, false);
    assert_strokes("\xC3\x87", 1, VK_OEM_1, true, false, 0, false);
    assert_strokes("\xC3\xA3o", 2, VK_OEM_7, false, false, VK_A, false);
    assert_strokes("\xC3\x89", 2, VK_OEM_4, false, false, VK_E, true);
}

void test_strokes_sizes(void) {
    text_key_stroke_t strokes[TEXT_KEY_STROKES_MAX];
    size_t size = 0;
    TEST_ASSERT_EQUAL(0, text_key_strokes("\xC3\xA3o", false, strokes, &size));
    TEST_ASSERT_EQUAL(2, size);
    TEST_ASSERT_EQUAL(0, text_key_strokes("\xE2\x82\xAC.", true, strokes, &size));
    TEST_ASSERT_EQUAL(3, size);
    TEST_ASSERT_EQUAL(0, text_key_strokes("?", false, strokes, &size));
    TEST_ASSERT_EQUAL(1, size);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_same_in_most_layouts);
    RUN_TEST(test_others_are_text);
    RUN_TEST(test_br_layout);
    RUN_TEST(test_strokes_sizes);
    return UNITY_END();
}
