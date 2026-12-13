#ifndef CORE_SERVICES_MMIO_H
#define CORE_SERVICES_MMIO_H

#include <stdint.h>
#include <stddef.h>

/* Register a physical region (BARs, framebuffers). Returns kernel VA or 0.
 * phys must be page-aligned. size is rounded up to pages.
 * tag is a short non-owned string used by mmio_dump() (pass a string literal).
 */
uintptr_t mmio_map(uint64_t phys, size_t size, const char *tag);

/* Reserve a VA window with no backing phys.
 * For kernel subsystems that will map their own pages (virtio rings, DMA tables). Returns VA or 0.
 * */
uintptr_t mmio_reserve(size_t size, const char *tag);

/* Release a region obtained from either of the above.
 * Page tables are left as-is for now (no vmm_unmap yet); only the VA range is reclaimed.
 */
void      mmio_release(uintptr_t va);

/* Introspection: log every allocated region. */
void      mmio_dump(void);

/* diagnostics */
size_t    mmio_used(void);      /* bytes currently handed out */
size_t    mmio_capacity(void);  /* MMIO_WINDOW_SIZE */
size_t    mmio_regions(void);   /* live region count */


#endif
