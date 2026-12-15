#include <stdbool.h>
#include <stdint.h>
#include <lib/mem.h>
#include <core/arch/heap.h>
#include <core/arch/pmm.h>
#include <core/arch/vmm.h>
#include <core/version.h>
#include <core/network/mmio.h>
#include <core/services/logger.h>

/* OBSOLETE, moved to ref: /core/services/mmio.h */

/* codebase: 0.3.0 */

/* MMIO
 * A fixed MMIO window in kernel VA.
 * MMIO_WINDOW_BASE (0xFFFFA00000000000) allocation guide:
 * - Must be far from the kernel image at 0xFFFFFFFF80000000
 * - Must be far from the HHDM at 0xFFFF800000000000
 * This to prevent overlap and collisions, given 2 MiB should be enough for one NIC BAR0 (128 KiB),
 * with the intent to allow for headroom ofr future devices.
 

static uint64_t g_mmio_cursor = MMIO_WINDOW_BASE;

// Map a physical MMIO region as UC. Returns the virtual base, or 0 on failure.
// Phys must be page-aligned; size is rounded up to pages.
uintptr_t mmio_map_uc(uint64_t phys, size_t size) {
    log_write("mmio.h: mapping uc phys=0x%016llx, size=%lu, cursor=0x%016llx\n",
             (unsigned long long)phys, (unsigned long)size,
             (unsigned long long)g_mmio_cursor);
    uint64_t pa = phys & ~(uint64_t)(VMM_PAGE_SIZE - 1);
    uint64_t off = phys - pa;
    size_t   len = (size_t)((off + size + VMM_PAGE_SIZE - 1) & ~(uint64_t)(VMM_PAGE_SIZE - 1));

    if (g_mmio_cursor + len > MMIO_WINDOW_BASE + MMIO_WINDOW_SIZE)
        return 0;

    uintptr_t va = (uintptr_t)g_mmio_cursor;
    for (size_t i = 0; i < len; i += VMM_PAGE_SIZE) {
        //if (!vmm_map(va + i, pa + i, VMM_NOCACHE))
        //    return 0;   partial map is leaked; fine for a first cut
        if (!vmm_map(va + i, pa + i, VMM_WRITE | VMM_NOCACHE))
            return 0;
    }
    g_mmio_cursor += len;
    return va + off;
}
*/
