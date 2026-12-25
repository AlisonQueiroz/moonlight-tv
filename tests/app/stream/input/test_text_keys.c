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

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_same_in_most_layouts);
    RUN_TEST(test_others_are_text);
    return UNITY_END();
}
