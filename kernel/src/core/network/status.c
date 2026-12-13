#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <lib/seed.h>
#include <lib/random.h>
#include <core/version.h>
#include <core/kprintf.h>
#include <core/arch/cpu.h>
#include <core/dev/timer.h>
#include <core/arch/pmm.h>
#include <core/arch/heap.h>
#include <core/services/loop.h>
#include <core/network/status.h>

#define STATUS_MAX_ADDED 16

struct status_section {
    const char *name;
    status_fn   fn;
};

static void status_heap(struct json *j) {
    struct heap_stats h = heap_get_stats();
    json_u64(j, "used", h.bytes_used);
    json_u64(j, "free", h.bytes_free);
    json_u64(j, "chunks", h.chunks);
    json_u64(j, "blocks", h.blocks);
}

static void status_pmm(struct json *j) {
    struct pmm_stats p = pmm_get_stats();
    json_u64(j, "total", p.total_frames);
    json_u64(j, "free", p.free_frames);
}

static void status_loop(struct json *j) {
    struct loop_stats l = loop_get_stats();
    json_u64(j, "passes", l.passes);
    json_u64(j, "halts", l.halts);
    json_u64(j, "tasks", l.tasks);
}

static void status_cpu(struct json *j) {
    const struct cpu_info *cpu = cpu_probe();

    json_str(j, "vendor", cpu->vendor);
    json_str(j, "brand", cpu->brand);
    json_str(j, "hypervisor", cpu->hypervisor);
    json_bool(j, "virtualised", cpu_is_virtualised());
    json_u64(j, "family", cpu->family);
    json_u64(j, "model", cpu->model);
    json_u64(j, "stepping", cpu->stepping);
    json_u64(j, "logical_cpus", cpu->logical_cpus);
    json_u64(j, "threads_per_core", cpu->threads_per_core);
    json_u64(j, "phys_bits", cpu->phys_bits);
    json_u64(j, "virt_bits", cpu->virt_bits);
    json_u64(j, "tsc_hz", cpu_tsc_hz());
    json_str(j, "tsc_source", cpu_tsc_source_name());

    json_array_begin(j, "features");
    for (int f = 0; f < CPU_F_COUNT; f++) {
        if (cpu_has((enum cpu_feature)f)) {
            json_str(j, NULL, cpu_feature_name((enum cpu_feature)f));
        }
    }
    json_array_end(j);

    json_array_begin(j, "caches");
    struct cpu_cache cache;
    for (uint32_t idx = 0; cpu_cache_get(idx, &cache); idx++) {
        char type = (char)cache.type;
        json_object_begin(j, NULL);
        json_u64(j, "level", cache.level);
        json_strn(j, "type", &type, 1);
        json_u64(j, "size", cache.size);
        json_u64(j, "line", cache.line);
        json_u64(j, "ways", cache.ways);
        json_object_end(j);
    }
    json_array_end(j);
}

static void status_seed(struct json *j) {
    json_str(j, "source", seed_source_name());
    json_u64(j, "pool_avail", seed_pool_available());
    json_u64(j, "pool_cap", seed_pool_capacity());
}

static void status_random(struct json *j) {
    json_u64(j, "rnd16_count", rnd16_count());
    json_u64(j, "rnd32_count", rnd32_count());
}

static const struct status_section builtin[] = {
    { "heap",   status_heap   },
    { "pmm",    status_pmm    },
    { "loop",   status_loop   },
    { "cpu",    status_cpu    },
    { "seed",   status_seed   },
    { "random", status_random },
};

#define BUILTIN_COUNT (sizeof(builtin) / sizeof(builtin[0]))

static struct status_section added[STATUS_MAX_ADDED];
static size_t added_count;

static bool name_taken(const char *name) {
    size_t n = strlen(name);
    for (size_t i = 0; i < BUILTIN_COUNT + added_count; i++) {
        const char *other = i < BUILTIN_COUNT ? builtin[i].name
                                              : added[i - BUILTIN_COUNT].name;
        if (strlen(other) == n && memcmp(other, name, n) == 0) {
            return true;
        }
    }
    /* reserved by the document header */
    return (n == 6 && memcmp(name, "kernel", 6) == 0) ||
           (n == 7 && memcmp(name, "version", 7) == 0) ||
           (n == 9 && memcmp(name, "uptime_ms", 9) == 0);
}

bool status_register(const char *name, status_fn fn) {
    if (!name || !fn || added_count >= STATUS_MAX_ADDED || name_taken(name)) {
        return false;
    }
    added[added_count].name = name;
    added[added_count].fn = fn;
    added_count++;
    return true;
}

static void render_section(struct json *j, const struct status_section *s) {
    json_object_begin(j, s->name);
    s->fn(j);
    json_object_end(j);
}

bool status_render(struct json *j) {
    char version[64];
    ksnprintf(version, sizeof(version), "%s-%s", SYM_VERSION, SYM_VERSION_INFO);

    json_object_begin(j, NULL);
    json_str(j, "kernel", SYM_BOOTNAME);
    json_str(j, "version", version);
    json_u64(j, "uptime_ms", uptime_ms());

    for (size_t i = 0; i < BUILTIN_COUNT; i++) {
        render_section(j, &builtin[i]);
    }
    for (size_t i = 0; i < added_count; i++) {
        render_section(j, &added[i]);
    }

    json_object_end(j);
    return json_ok(j);
}
