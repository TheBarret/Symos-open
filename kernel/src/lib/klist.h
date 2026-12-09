#ifndef LIB_KLIST_H
#define LIB_KLIST_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#include <lib/random.h>
#include <lib/hash.h>
#include <core/kprintf.h>
#include <core/cmd.h>
#include <core/ext.h>

/* codebase: 0.3.0 */

/* Linked List objects
 *
 * [random.h] takes seed, provides 16bit pseudo random vectors
 *     |
 *    [16bit 0x0000]
 *    [16bit 0x0000]
 *    [16bit 0x0000]
 *    [16bit 0x0000]
 *     |
 * [hash.h] takes numbers, provides 64bit pseudo random hash vectors
 *     |
 *    [64bit 0x0000000000000000]
 *     |
 * [tag:x64] >> [klist.h] takes tag, provides linked list objects
 *
 * Supports `SYM_DEBUG` to debug for overflow leaks
 *
 */

typedef struct klist_node {
#ifdef SYM_DEBUG
    uint64_t overflow;           // debug leaks
#endif
    struct klist_node *next;
    struct klist_node *prev;
} klist_node_t;

// retrieve parent struct from embedded klist_node_t
#define klist_entry(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

/* helpers */

static inline uint64_t __klist_compute_overflow(klist_node_t *node) {
    // mix node address with your 64-bit hash primitive for a unique per-node signature
    return hash_next() ^ (uintptr_t)node;
}

static inline void __klist_poison(klist_node_t *node) {
    // Generate non-canonical / unmapped addresses using your 16-bit RNG
    // Accessing these on use-after-free triggers an immediate, traceable Page Fault
    uintptr_t salt = (uintptr_t)rnd_next();
    node->next = (klist_node_t *)(0xDEAD000000000000ULL | (salt << 16) | 0x1);
    node->prev = (klist_node_t *)(0xBEEF000000000000ULL | (salt << 16) | 0x2);
}

static inline bool klist_verify(klist_node_t *node) {
#ifndef SYM_DEBUG
    (void)node;
#endif
#ifdef SYM_DEBUG
    if (!node || !node->next || !node->prev) return false;
    // Check if pointers point back to this node (detects broken links)
    if (node->next->prev != node || node->prev->next != node) {
        kprintf("klist.h: broken link at node %p\n", (void *)node);
        return false;
    }
#endif
    return true;
}

/* list */

static inline void klist_init(klist_node_t *head) {
#ifdef SYM_DEBUG
    head->overflow = __klist_compute_overflow(head);
#endif
    head->next = head;
    head->prev = head;
}

static inline bool klist_empty(const klist_node_t *head) {
    return head->next == head;
}

static inline void __klist_insert(klist_node_t *new_node, klist_node_t *prev, klist_node_t *next) {
#ifdef SYM_DEBUG
    new_node->overflow = __klist_compute_overflow(new_node);
#endif
    next->prev = new_node;
    new_node->next = next;
    new_node->prev = prev;
    prev->next = new_node;
}

/* push to front (LIFO / Stack) */
static inline void klist_push_front(klist_node_t *head, klist_node_t *new_node) {
    klist_verify(head);
    __klist_insert(new_node, head, head->next);
}

/* push to back (FIFO / Queue) */
static inline void klist_push_back(klist_node_t *head, klist_node_t *new_node) {
    klist_verify(head);
    __klist_insert(new_node, head->prev, head);
}

/* remove a node in O(1) and poison its pointers */
static inline void klist_remove(klist_node_t *entry) {
    klist_verify(entry);
    entry->next->prev = entry->prev;
    entry->prev->next = entry->next;
    __klist_poison(entry);
}

/* get random item */

static inline klist_node_t *klist_pick_random(klist_node_t *head, size_t count) {
    if (klist_empty(head) || count == 0) return NULL;
    uint16_t target = rnd_next() % (uint16_t)count;
    klist_node_t *curr = head->next;
    for (uint16_t i = 0; i < target && curr != head; i++) { curr = curr->next; }
    return (curr == head) ? NULL : curr;
}

/*  macros */

#define klist_for_each(pos, head) \
    for (pos = (head)->next; pos != (head); pos = pos->next)

/* safe against node deletion during iteration */
#define klist_for_each_safe(pos, tmp, head) \
    for (pos = (head)->next, tmp = pos->next; pos != (head); pos = tmp, tmp = pos->next)


/* test api */
int cmd_test_klist_fn(const struct cmd_args *a);

#endif
