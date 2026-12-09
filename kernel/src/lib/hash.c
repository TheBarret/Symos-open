#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/hash.h>
#include <lib/random.h>
#include <core/version.h>

/* codebase: 0.3.0 */

static uint64_t g_ring[HASH_RING_SIZE];
static uint32_t g_head;            /* next write index, 0..HASH_RING_SIZE-1 */
static uint64_t g_state;           /* private 64-bit xorshift state */
static uint64_t g_count;           /* total hashes ever produced */

static uint64_t next_rnd64(void) {
    uint64_t w = 0;
    for (int i = 0; i < 4; i++)
        w = (w << 16) | (uint64_t)rnd_next();
    return w;
}

void hash_init(void) {
    /* obtain pseudo rnd */
    g_state = next_rnd64();
    if (g_state == 0)
        g_state = HASH_SEED_FALLBACK;

    for (uint32_t i = 0; i < HASH_RING_SIZE; i++)
        g_ring[i] = next_rnd64();
    g_head  = 0;
    g_count = 0;
}

uint64_t hash_ring_at(uint32_t off) {
    if (off >= HASH_RING_SIZE) return 0;
    return g_ring[off];
}

uint64_t hash_next(void) {
    /* Same shape as rnd_next(), widened to 64 bits (shifts 13/7/17 are a
     * maximal-period xorshift64 triple). */
    uint64_t x = g_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    g_state = x;

    /* One in, one out. */
    g_ring[g_head] = x;
    g_head = (g_head + 1u) % HASH_RING_SIZE;
    g_count++;

    /* Fold the whole ring into the returned hash so the buffer state */
    uint64_t acc = x;
    for (uint32_t i = 0; i < HASH_RING_SIZE; i++) {
        acc ^= g_ring[i];
        acc *= HASH_FOLD;
    }
    return acc;
}
