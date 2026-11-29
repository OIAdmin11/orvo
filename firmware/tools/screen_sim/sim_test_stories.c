// sim_test_stories.c -- checks for Orvo's built-in story library and its no-repeat shuffle bag.
#include "sim_priv.h"
#include <ctype.h>

static bool has_word(const char *s, const char *w)
{
    size_t n = strlen(w);
    for (const char *p = s; *p; p++)
        if (!strncasecmp(p, w, n)) return true;
    return false;
}

static void test_library(void)
{
    static const char *const banned[] = {"home assistant", "drunk", "tipsy", "beer", "wine", "booze",
                                         "alcohol", "AI "};
    int n = sui_story_count();
    CHECK(n >= 40 && n <= SUI_STORY_MAX);
    CHECK(!strcmp(sui_story(-1), "") && !strcmp(sui_story(n), ""));
    for (int i = 0; i < n; i++) {
        const char *s = sui_story(i);
        int words = 0, len = (int)strlen(s);
        bool ok = true;
        for (int k = 0; k < len; k++) {
            if (s[k] == '"' || s[k] == '\\' || s[k] == '\n' || !isprint((unsigned char)s[k])) ok = false;
            if (s[k] != ' ' && (k == 0 || s[k - 1] == ' ')) words++;
        }
        CHECK(ok);                                        // plain JSON-safe text
        CHECK(words >= 70 && words <= 115 && len < 900);  // ~30-45 s spoken
        for (size_t b = 0; b < sizeof(banned) / sizeof(banned[0]); b++) CHECK(!has_word(s, banned[b]));
        for (int j = 0; j < i; j++) CHECK(strcmp(s, sui_story(j)));   // no duplicates
    }
}

static void test_bag(void)
{
    int n = sui_story_count();
    sui_story_bag_t b = {.seed = 12345, .idx = 0xFF, .last = 0xFF};
    int prev = -1, repeats = 0;
    for (int round = 0; round < 25; round++) {
        unsigned char seen[SUI_STORY_MAX] = {0};
        for (int k = 0; k < n; k++) {
            int i = sui_story_bag_next(&b, n);
            CHECK(i >= 0 && i < n && !seen[i]);           // every story once per round
            seen[i] = 1;
            if (i == prev) repeats++;
            prev = i;
        }
    }
    CHECK(repeats == 0);                                  // never the same story twice in a row, even across rounds
    // two bags with different seeds tell different orders
    sui_story_bag_t a = {.seed = 1, .idx = 0xFF, .last = 0xFF}, c = {.seed = 2, .idx = 0xFF, .last = 0xFF};
    int same = 0;
    for (int k = 0; k < n; k++) same += sui_story_bag_next(&a, n) == sui_story_bag_next(&c, n);
    CHECK(same < n / 2);
    // the library shrinks (a stored bag from other firmware): still in range, then a fresh round
    b.idx = 50;
    for (int k = 0; k < 12; k++) { int i = sui_story_bag_next(&b, 10); CHECK(i >= 0 && i < 10); }
    CHECK(sui_story_bag_next(&b, 0) == -1);
    sui_story_bag_t one = {0};
    CHECK(sui_story_bag_next(&one, 1) == 0 && sui_story_bag_next(&one, 1) == 0);
}

void test_stories(void)
{
    test_library();
    test_bag();
}
