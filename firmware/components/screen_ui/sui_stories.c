// sui_stories.c -- Orvo's built-in story library (no AI, no tokens) and the no-repeat "shuffle bag".
#include "sui_stories_priv.h"
#include "sui_ramble.h"

int sui_story_count(void) { return k_sui_stories_a_n + k_sui_stories_b_n; }

const char *sui_story(int i)
{
    if (i < 0 || i >= sui_story_count()) return "";
    return i < k_sui_stories_a_n ? k_sui_stories_a[i] : k_sui_stories_b[i - k_sui_stories_a_n];
}

static uint32_t xs(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

// the round's order: a Fisher-Yates shuffle of 0..n-1 from the round's seed; never starts with the story
// that ended the previous round
static int bag_at(const sui_story_bag_t *b, int n, int pos)
{
    unsigned char p[SUI_STORY_MAX];
    for (int i = 0; i < n; i++) p[i] = (unsigned char)i;
    uint32_t s = b->seed;
    for (int i = n - 1; i > 0; i--) {
        int j = (int)(xs(&s) % (uint32_t)(i + 1));
        unsigned char t = p[i]; p[i] = p[j]; p[j] = t;
    }
    if (n > 1 && p[0] == b->last) { unsigned char t = p[0]; p[0] = p[1]; p[1] = t; }
    return p[pos];
}

int sui_story_bag_next(sui_story_bag_t *b, int n)
{
    if (n <= 0) return -1;
    if (n > SUI_STORY_MAX) n = SUI_STORY_MAX;
    if (b->idx >= n) {                          // round over (or the library changed size): reshuffle
        b->last = b->idx == n ? (uint8_t)bag_at(b, n, n - 1) : 0xFF;
        uint32_t s = b->seed ^ 0xA5A5F00Du;
        b->seed = xs(&s);
        b->idx = 0;
    }
    return bag_at(b, n, b->idx++);
}
