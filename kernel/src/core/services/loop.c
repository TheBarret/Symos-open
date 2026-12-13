#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <float.h>
#include <lib/measure.h>
#include <core/arch/cpu.h>
#include <core/dev/timer.h>
#include <core/klog.h>
#include <core/kprintf.h>
#include <core/services/loop.h>

/* codebase: 0.3.0 */

static struct task *g_tasks[LOOP_MAX_TASKS];
static uint32_t g_count;
static volatile uint32_t g_ready;     /* written by ISRs: atomics only */
static uint64_t g_passes, g_halts;

/* Load accounting, in TSC cycles. Only the ratio matters, so the TSC frequency is not needed.
 * g_start_tsc: when loop_run() began. g_idle_tsc: total time spent inside idle_fn() (halted). */
static uint64_t g_start_tsc, g_idle_tsc;

static inline uint64_t tsc_now(void) { return rdtsc(); }

void loop_wake(struct task *t) {
    if (t == NULL || t->bit == 0) return;
    __atomic_fetch_or(&g_ready, t->bit, __ATOMIC_RELEASE);
}

bool loop_add(struct task *t) {
    if (t == NULL || t->run == NULL || t->name == NULL || t->budget == 0) return false;
    if (g_count >= LOOP_MAX_TASKS) return false;
    t->bit      = 1u << g_count;
    t->next_due = timer_ticks() + t->period;
    g_tasks[g_count++] = t;
    loop_wake(t);                     /* first run doubles as warm-up */
    return true;
}

static void arm_periodic(uint64_t now) {
    for (uint32_t i = 0; i < g_count; i++) {
        struct task *t = g_tasks[i];
        if (t->period != 0 && now >= t->next_due) {
            t->next_due = now + t->period;
            loop_wake(t);
        }
    }
}

static void run_task(struct task *t) {
    /* clear BEFORE running so a wake during run() is not lost */
    __atomic_fetch_and(&g_ready, ~t->bit, __ATOMIC_ACQ_REL);

    uint64_t t0   = timer_ticks();
    uint32_t used = t->run(t->ctx, t->budget);
    uint64_t dt   = timer_ticks() - t0;

    t->runs++;
    t->units += used;
    if (used > t->max_units) t->max_units = used;
    if (dt > t->max_ticks)   t->max_ticks = dt;
    if (t->limit_ticks != 0 && dt > t->limit_ticks) t->slow++;

    if (used >= t->budget) loop_wake(t);   /* cut off: still has work */
}

__attribute__((noreturn))
void loop_run(void (*idle_fn)(void)) {
    g_start_tsc = tsc_now();
    for (;;) {
        arm_periodic(timer_ticks());

        uint32_t pass = __atomic_load_n(&g_ready, __ATOMIC_ACQUIRE);
        while (pass != 0) {
            uint32_t i = (uint32_t)__builtin_ctz(pass);
            pass &= pass - 1;
            run_task(g_tasks[i]);
        }
        g_passes++;

        /* Idle decision: check and halt with no window for a lost wakeup.
         * Time inside idle_fn() is the only time counted as idle (this includes the ISR that
         * ends the halt, which is tiny). With no idle_fn the loop spins and counts no idle. */
        cpu_cli();
        if (idle_fn != NULL && __atomic_load_n(&g_ready, __ATOMIC_ACQUIRE) == 0) {
            g_halts++;
            uint64_t h0 = tsc_now();
            idle_fn();                        /* sti; hlt */
            g_idle_tsc += tsc_now() - h0;
        } else {
            cpu_sti();
        }
    }
}

/* metrics */

struct loop_stats loop_get_stats(void) {
    struct loop_stats v_stats = { .passes = g_passes, .halts = g_halts, .tasks = g_count };
    return v_stats;
}

const struct task *loop_get_task(uint32_t index) { return (index < g_count) ? g_tasks[index] : NULL; }

/* Share of `total` cycles that were NOT spent halted, in basis points (0..10000). */
uint64_t busy_bp(uint64_t total, uint64_t idle) {
    if (total == 0) return 0;
    if (idle > total) idle = total;                   /* defensive */
    uint64_t busy = total - idle;
    while (total > UINT64_MAX / 10000ULL) {           /* keep busy * 10000 from overflowing */
        total >>= 1;
        busy  >>= 1;
    }
    return busy * 10000ULL / total;
}

uint64_t loop_bp(void) {
    uint64_t total = tsc_now() - g_start_tsc;
    uint64_t idle  = g_idle_tsc;
    uint64_t all_bp = busy_bp(total, idle);
    return all_bp;
}

void loop_display_status(void) {
    static uint64_t prev_total, prev_idle;
    struct loop_stats r_stats = loop_get_stats();
    uint64_t total = tsc_now() - g_start_tsc;
    uint64_t idle  = g_idle_tsc;
    uint64_t all_bp = busy_bp(total, idle);
    uint64_t win_bp = busy_bp(total - prev_total, idle - prev_idle);   /* since the last call */
    prev_total = total;
    prev_idle  = idle;

    kprintf("Thread Status\n");
    kprintf("  Running  : %u\n", (unsigned)r_stats.tasks);
    kprintf("  Awake    : %lu.%02lu%% (since start %lu.%02lu%%)\n\n",
            (unsigned long)(all_bp / 100), (unsigned long)(all_bp % 100),
            (unsigned long)(win_bp / 100), (unsigned long)(win_bp % 100));
    kprintf("  ┐ TASK                   ┐ BUDGET   ┐ PERIOD   ┐ LIMIT    ┐ RUNS       ┐ SLICES\n");
    kprintf("  └────────────────────────┼──────────┼──────────┼──────────┼────────────┼────────────\n");
    for (uint32_t i = 0; i < g_count; i++) {
        struct task *t = g_tasks[i];
        char tmp_runs[32];
        ticks_format(tmp_runs, sizeof(tmp_runs), (unsigned long)t->runs, NULL);
        kprintf("    %-19s %10u %9u %14u %12s %10lu\n",
                t->name,
                (unsigned)t->budget,
                (unsigned)t->period,
                (unsigned)t->limit_ticks,
                tmp_runs,
                (unsigned long)t->slow);
    }
    kprintf("  └───────────────────────────────────────────────────────────────────────────────────\n");
}
