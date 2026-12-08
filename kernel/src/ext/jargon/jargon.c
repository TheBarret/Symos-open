#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <lib/random.h>
#include <core/version.h>
#include <core/dev/timer.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/ext.h>
#include <core/cmd.h>
#include <core/arch/heap.h>
#include <core/arch/pmm.h>

/* Jargon a 'Lorem Ipsum' for consoles, serves no practical function other then a digital cosmetic prop. */

#define JARGON_PERIOD_MS    700
#define JARGON_JITTER_MS    200

#define N(a) (sizeof (a) / sizeof (a)[0])

static bool     active;
static int      task_id = -1;

/* jargon templates */
enum subsystem { SYS_ALLOC, SYS_VMM, SYS_SCHED, SYS_VFS, SYS_IRQ };

/* slab / page allocator */
static const char *alloc_targets[] = {
    "kmalloc-64", "kmalloc-256", "kmalloc-4k", "page-alloc", "slab",
    "high-order", "dma-pool", "vmap-area", "percpu",
};
static const char *alloc_verbs[] = {
    "reclaiming", "coalescing", "splitting", "draining", "shrinking",
    "compacting", "watermark", "freelist", "trimming",
};
//static const char *alloc_status[] = {
//    "nominal", "fragmented", "watermark-low", "pressure", "steady",
//};

/* paging / vmm */
static const char *vmm_targets[] = {
    "pgtable", "pte", "pfn", "refcount", "tlb", "shootdown",
    "hhdm", "directmap", "guard-page",
};
static const char *vmm_verbs[] = {
    "flushing", "walking", "remapping", "unmapping", "syncing",
    "splitting", "merging",
};

/* scheduler / timer */
static const char *sched_targets[] = {
    "runqueue", "timeslice", "hrtimer", "expiry", "wakeup", "idle",
    "load-avg", "defer-queue", "softirq",
};
static const char *sched_verbs[] = {
    "rescheduling", "preempting", "deferring", "rebalancing", "ticking",
};

/* vfs / io */
static const char *vfs_targets[] = {
    "inode", "dentry", "superblock", "journal", "writeback", "ring",
    "completion", "dma-buf",
};
static const char *vfs_verbs[] = {
    "flushing", "syncing", "committing", "reaping", "revalidating",
};

/* irq / device */
static const char *irq_targets[] = {
    "vector", "eoi", "softirq", "nmi", "affinity", "msix", "doorbell",
    "scatter-gather",
};
static const char *irq_verbs[] = {
    "masking", "coalescing", "dispatching", "acking",
};

/* status */
static const char *status[] = { "KERNEL", "MEMORY", "TIMER" };

static void jargon_emit(void) {
    uint16_t r0 = rnd_next();
    uint16_t r1 = rnd_next();
    uint16_t r2 = rnd_next();
    uint16_t r3 = rnd_next();

    const char *st = status[r0 % N(status)];
    int sub = r1 % 5;

    switch (sub) {
    case SYS_ALLOC:
        kprintf("[%s] slab: %s %s ... free %zuk/%zu\n",
                st,
                alloc_targets[r2 % N(alloc_targets)],
                alloc_verbs  [r3 % N(alloc_verbs)],
                heap_get_stats().bytes_free / 1024,
                heap_get_stats().blocks_free);
        break;
    case SYS_VMM:
        kprintf("[%s] vmm: %s %s ... pfn 0x%04x\n",
                st,
                vmm_targets[r2 % N(vmm_targets)],
                vmm_verbs  [r3 % N(vmm_verbs)],
                (unsigned)(r3 & 0xFFFF));
        break;
    case SYS_SCHED:
        kprintf("[%s] sched: %s %s ... jiffies %llu ... tasks %zu\n",
                st,
                sched_targets[r2 % N(sched_targets)],
                sched_verbs  [r3 % N(sched_verbs)],
                (unsigned long long)timer_ticks(),
                timer_tasks_active());
        break;
    case SYS_VFS:
        kprintf("[%s] vfs: %s %s ... uptime %llums\n",
                st,
                vfs_targets[r2 % N(vfs_targets)],
                vfs_verbs  [r3 % N(vfs_verbs)],
                (unsigned long long)uptime_ms());
        break;
    default: /* SYS_IRQ */
        kprintf("[%s] irq: %s %s ... vec 0x%02x\n",
                st,
                irq_targets[r2 % N(irq_targets)],
                irq_verbs  [r3 % N(irq_verbs)],
                (unsigned)(r3 & 0xFF));
        break;
    }
}

static void jargon_tick(void *arg);

static void jargon_schedule(void) {
    uint32_t delay = JARGON_PERIOD_MS + (rnd_next() % (2u * JARGON_JITTER_MS + 1u)) - JARGON_JITTER_MS;
    task_id = timer_after(delay, jargon_tick, NULL);
    if (task_id < 0) {
        active = false;
        kprintf("[jargon] scheduler full, stopping...\n");
    }
}

static void jargon_tick(void *arg) {
    (void)arg;
    task_id = -1;
    if (!active) return;
    jargon_emit();
    jargon_schedule();
}

void jargon_start(void) {
    if (active) return;
    active = true;
    jargon_schedule();
}

void jargon_stop(void) {
    if (!active) return;
    active = false;
    if (task_id >= 0) {
        timer_cancel(task_id); task_id = -1;
    }
}

bool jargon_active(void) { return active; }

static int cmd_jargon_fn(const struct cmd_args *a) {
        (void)a;
        jargon_start();
        return CMD_OK;
}
SYM_COMMAND(jargon, "", "Jargon generator", cmd_jargon_fn);
