#ifndef LIB_HASH_H
#define LIB_HASH_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* codebase: 0.3.0 */

/* Generating pseudo hash vectors */

void hash_init(void);
uint64_t hash_next(void);
uint64_t hash_ring_at(uint32_t off);

#endif /* LIB_HASH_H */
