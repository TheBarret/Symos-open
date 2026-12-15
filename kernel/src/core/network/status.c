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
#include <core/network/net.h>
#include <core/network/arp.h>
#include <core/network/ipv4.h>
#include <core/network/http.h>
#include <core/services/loop.h>
#include <core/network/status.h>

/* codebase: 0.3.0 */

#define STATUS_MAX_SECTIONS 22  /* 6 built in + 16 registered */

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

static void status_cpu_features(struct json *j) {
    json_array_begin(j, "features");
    for (int f = 0; f < CPU_F_COUNT; f++) {
        if (cpu_has((enum cpu_feature)f)) {
            json_str(j, NULL, cpu_feature_name((enum cpu_feature)f));
        }
    }
    json_array_end(j);
}

static void status_cpu_caches(struct json *j) {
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
    status_cpu_features(j);
    status_cpu_caches(j);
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

static void status_net(struct json *j) {
    json_u64(j, "frames",   net_get_frames_total());
    json_u64(j, "dropped",  net_get_frames_dropped());
    json_u64(j, "bytes",    net_get_frames_bytes());

    json_u64(j, "arp_req",  arp_get_requests_total());
    json_u64(j, "arp_rep",  arp_get_replies_total());

    json_u64(j, "ipv4_ok",  ipv4_get_packets_total());
    json_u64(j, "ipv4_drp", ipv4_get_dropped_total());
    json_u64(j, "ipv4_echo",ipv4_get_echo_total());

    json_u64(j, "http_served",  http_get_served());
    json_u64(j, "http_dropped", http_get_dropped());
    json_u64(j, "http_404",     http_get_notfound());
    json_u64(j, "http_badreq",  http_get_badreq());
    json_u64(j, "http_error",   http_get_error());
}

/* filled front to back; the first NULL name marks the end */
static struct status_section sections[STATUS_MAX_SECTIONS] = {
    { "heap",   status_heap   },
    { "pmm",    status_pmm    },
    { "loop",   status_loop   },
    { "cpu",    status_cpu    },
    { "seed",   status_seed   },
    { "random", status_random },
    { "net",    status_net    },
};

static bool same_name(const char *a, const char *b) {
    size_t n = strlen(a);
    return strlen(b) == n && memcmp(a, b, n) == 0;
}

/* keys already used by the document header */
static bool is_reserved(const char *name) {
    return same_name(name, "kernel") ||
           same_name(name, "version") ||
           same_name(name, "uptime_ms");
}

bool status_register(const char *name, status_fn fn) {
    if (!name || !fn || is_reserved(name)) return false;

    for (size_t i = 0; i < STATUS_MAX_SECTIONS; i++) {
        if (!sections[i].name) {
            sections[i].name = name;
            sections[i].fn = fn;
            return true;
        }
        if (same_name(sections[i].name, name)) return false;
    }
    return false;   /* table full */
}

bool status_render(struct json *j) {
    char version[64];
    ksnprintf(version, sizeof(version), "%s-%s", SYM_VERSION, SYM_VERSION_INFO);

    json_object_begin(j, NULL);
    json_str(j, "kernel", SYM_BOOTNAME);
    json_str(j, "version", version);
    json_u64(j, "uptime_ms", uptime_ms());

    for (size_t i = 0; i < STATUS_MAX_SECTIONS && sections[i].name; i++) {
        json_object_begin(j, sections[i].name);
        sections[i].fn(j);
        json_object_end(j);
    }

    json_object_end(j);
    return json_ok(j);
}
