#include <stddef.h>

#include <lib/string.h>
#include <lib/mem.h>
#include <core/version.h>
#include <core/arch/heap.h>
#include <core/kprintf.h>
#include <core/cmd.h>
#include <core/ext.h>

#define BAR_W 60

struct chunk_bar {
    uint64_t phys;
    size_t   size;
    size_t   used;
    size_t   free;
    /* one cell per block, then we'll compress */
    char     cells[128];
    size_t   n;
};

static int visitor(const struct heap_block_view *v, void *ctx) {
    struct chunk_bar *bars = ctx;
    if (v->sentinel || v->block_size == 0) return 0;

    struct chunk_bar *b = &bars[v->chunk_index];
    b->phys = v->chunk_phys;
    b->size = v->chunk_size;

    if (v->free) b->free += v->block_size;   /* was: v->block_size - HDR_SIZE */
    else         b->used += v->block_size;

    if (b->n < sizeof b->cells)
        b->cells[b->n++] = v->free ? '.' : '#';

    return 0;
}

static void draw_bar(const struct chunk_bar *b, size_t cols, size_t index) {
    /* scale used/total to cols, render half-blocks for precision */
    size_t used_cells = (b->used * cols + b->size - 1) / b->size;
    if (used_cells > cols) used_cells = cols;

    kprintf("  #%zu 0x%016llx, %zu KiB [",
            (size_t)index,
            (unsigned long long)b->phys,
            b->size / 1024);

    size_t i;
    for (i = 0; i < used_cells; i++) kprintf("◙");
    for (; i < cols; i++)            kprintf("○");
    kprintf("]\n");
}

int cmd_heapmap_fn(const struct cmd_args *a) {
    (void)a;
    struct chunk_bar bars[32] = {0};
    size_t chunks = heap_walk(visitor, bars);
    if (chunks > 32) chunks = 32;
    kprintf("  Extended Memory Status\n");
    kprintf("  Chunks   : %zu\n\n", chunks);
    for (size_t i = 0; i < chunks; i++) draw_bar(&bars[i], BAR_W,i);
    return CMD_OK;
}
