
//#ifndef CORE_NETWORK_MMIO_H
//#define CORE_NETWORK_MMIO_H
//#include <stddef.h>
//#include <stdint.h>

/* OBSOLETE, moved to ref: /core/services/mmio.h */

/* codebase: 0.3.0 */

/* Map a physical MMIO region as uncacheable. Returns the kernel virtual
 * base (offset-adjusted for a non-page-aligned phys), or 0 on failure.
 * Idempotent for the same (phys, size) — returns the existing mapping. */
//uintptr_t mmio_map_uc(uint64_t phys, size_t size);

/* Release a mapping previously returned by mmio_map_uc. Refuses to
 * unmap a mapping that still has callers (reference count). */
//void mmio_unmap(uintptr_t virt);

/* Diagnostics: dump the active mapping table. */
//void mmio_dump(void);

//#endif
