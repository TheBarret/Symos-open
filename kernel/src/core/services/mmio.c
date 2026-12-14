#include <lib/mem.h>
#include <core/klog.h>
#include <core/version.h>
#include <core/arch/vmm.h>
#include <core/services/logger.h>
#include <core/services/mmio.h>

struct mmio_region {
    uintptr_t   va;      /* 0 = free slot */
    size_t      size;    /* page-aligned */
    uint64_t    phys;    /* 0 for reserve */
    const char *tag;
};

static struct mmio_region g_regions[MMIO_MAX_REGIONS];
//static uint64_t g_mmio_cursor = MMIO_WINDOW_BASE;

static size_t round_pages(size_t n) {
    const size_t p = VMM_PAGE_SIZE;
    return (n + p - 1) & ~(p - 1);
}

/* First-fit scan for a free VA range of `size` bytes. Returns the VA,
 * or 0 if the window is exhausted. */
static uintptr_t carve(size_t size) {
    const uint64_t base = MMIO_WINDOW_BASE;
    const uint64_t end  = base + MMIO_WINDOW_SIZE;

    /* Walk the regions sorted by VA; try the gap before each. Simpler
     * than a real allocator and plenty for a handful of devices. */
    uint64_t cursor = base;
    for (;;) {
        uint64_t next = end;
        for (size_t i = 0; i < MMIO_MAX_REGIONS; i++) {
            if (!g_regions[i].va) continue;
            if (g_regions[i].va < cursor) continue;
            if (g_regions[i].va < next) next = g_regions[i].va;
        }
        if (next - cursor >= size) return (uintptr_t)cursor;
        if (next == end) return 0;              /* no more gaps */
        /* skip past this region and try the gap after it */
        for (size_t i = 0; i < MMIO_MAX_REGIONS; i++) {
            if (g_regions[i].va == next) {
                cursor = next + g_regions[i].size;
                break;
            }
        }
    }
}

static struct mmio_region *slot_alloc(void) {
    for (size_t i = 0; i < MMIO_MAX_REGIONS; i++)
        if (!g_regions[i].va) return &g_regions[i];
    return NULL;
}

uintptr_t mmio_map(uint64_t phys, size_t size, const char *tag) {
    if (size == 0) return 0;
    size_t len = round_pages(size);

    struct mmio_region *r = slot_alloc();
    if (!r) { klog_error("mmio.h: region table full\n"); return 0; }

    uintptr_t va = carve(len);
    if (!va) { klog_error("mmio.h window exhausted (%s)\n", tag); return 0; }

    uint64_t pa = phys & ~(uint64_t)(VMM_PAGE_SIZE - 1);
    uint64_t off = phys - pa;
    for (size_t i = 0; i < len; i += VMM_PAGE_SIZE) {
        if (!vmm_map(va + i, pa + i, VMM_WRITE | VMM_NOCACHE)) {
            klog_error("mmio.h vmm_map failed at 0x%llx (%s)\n",
                       (unsigned long long)(va + i), tag);
            return 0;   /* leak: page tables, not VA; see header */
        }
    }

    *r = (struct mmio_region){ .va = va, .size = len, .phys = pa, .tag = tag };
    log_write("mmio.h mapping %s at phys=0x%llx\n", tag, (unsigned long long)pa);
    return va + off;
}

uintptr_t mmio_reserve(size_t size, const char *tag) {
    if (size == 0) return 0;
    size_t len = round_pages(size);

    struct mmio_region *r = slot_alloc();
    if (!r) { klog_error("mmio.h region table full\n"); return 0; }

    uintptr_t va = carve(len);
    if (!va) { klog_error("mmio.h window exhausted (%s)\n", tag); return 0; }

    *r = (struct mmio_region){ .va = va, .size = len, .phys = 0, .tag = tag };
    log_write("mmio.h reserve %s size=%lu -> va=0x%llx\n",
         tag, (unsigned long)len, (unsigned long long)va);
    return va;
}

void mmio_release(uintptr_t va) {
    for (size_t i = 0; i < MMIO_MAX_REGIONS; i++) {
        if (g_regions[i].va == va) {
            /* No vmm_unmap yet; pages leak until that lands. VA is freed. */
            g_regions[i] = (struct mmio_region){0};
            return;
        }
    }
}

void mmio_dump(void) {
    log_write("mmio.h: mmio_dump(0x%llx..0x%llx)\n",
         (unsigned long long)MMIO_WINDOW_BASE,
         (unsigned long long)(MMIO_WINDOW_BASE + MMIO_WINDOW_SIZE));
    for (size_t i = 0; i < MMIO_MAX_REGIONS; i++) {
        if (!g_regions[i].va) continue;
        log_write("     - %s, va=0x%llx, size=%lu, phys=0x%llx\n",
             g_regions[i].tag,
             (unsigned long long)g_regions[i].va,
             (unsigned long)g_regions[i].size,
             (unsigned long long)g_regions[i].phys);
    }
}

size_t mmio_used(void) {
    size_t n = 0;
    for (size_t i = 0; i < MMIO_MAX_REGIONS; i++)
        if (g_regions[i].va) n += g_regions[i].size;
    return n;
}

size_t mmio_regions(void) {
    size_t n = 0;
    for (size_t i = 0; i < MMIO_MAX_REGIONS; i++)
        if (g_regions[i].va) n++;
    return n;
}

size_t mmio_capacity(void) { return MMIO_WINDOW_SIZE; }
