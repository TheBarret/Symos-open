#include <stddef.h>
#include <stdint.h>
#include <lib/string.h>
#include <core/kprintf.h>
#include <core/klog.h>

#include <core/services/logger.h>

#include <core/bus.h>


static struct bus_device bus_table[BUS_MAX_DEVICES];
static size_t bus_used;
static bool   bus_is_ready;

/* interface */

void bus_init(void) {
    bus_is_ready = false;
    for (size_t i = 0; i < BUS_MAX_DEVICES; i++) {
        bus_table[i].name    = NULL;
        bus_table[i].class   = BUS_CLASS_NULL;
        bus_table[i].version = 0;
        bus_table[i].ops     = NULL;
    }
    bus_used     = 0;
    bus_is_ready = true;
    klog("• BUS      [OK] capacity=%u\n", (unsigned)BUS_MAX_DEVICES);
    log_write("bus.h: bus_init(capacity=%u)\n", (unsigned)BUS_MAX_DEVICES);
}

int bus_register(const struct bus_device *dev) {
    if (!bus_is_ready) return -1;
    if (dev == NULL || dev->name == NULL || dev->name[0] == '\0')
        return -1;
    if (dev->class == BUS_CLASS_NULL)
        return -1;
    if (dev->ops == NULL)
        return -1;
    if (dev->version != BUS_ABI_VERSION)
        return -1;
    if (bus_used >= BUS_MAX_DEVICES)
        return -1;

    /* first registrant wins. duplicate name is a caller bug. */
    for (size_t i = 0; i < bus_used; i++) {
        if (strcmp(bus_table[i].name, dev->name) == 0)
            return -1;
    }

    /* warn (do not reject) on a second device of the same class;
     * the *_0 accessors will keep returning the first one. */
    if (bus_find_class(dev->class, 0) != NULL)
        klog_error("bus.h: duplicate class %d detected!\n", (int)dev->class);

    bus_table[bus_used] = *dev;
    bus_used++;
    log_write("bus.h: bus_register(class=%u,version=%u,registrant=%s) success\n",
              (unsigned)dev->class, (unsigned)dev->version, dev->name);
    return 0;
}

/* helpers */

const struct bus_device *bus_find(const char *name) {
    if (!bus_is_ready) return NULL;
    if (name == NULL)
        return NULL;
    for (size_t i = 0; i < bus_used; i++) {
        if (strcmp(bus_table[i].name, name) == 0)
            return &bus_table[i];
    }
    return NULL;
}

const struct bus_device *bus_find_class(enum bus_class class, size_t index) {
    if (!bus_is_ready) return NULL;
    if (class == BUS_CLASS_NULL)
        return NULL;
    size_t seen = 0;
    for (size_t i = 0; i < bus_used; i++) {
        if (bus_table[i].class != class)
            continue;
        if (seen == index)
            return &bus_table[i];
        seen++;
    }
    return NULL;
}

const struct bus_device *bus_at(size_t index) {
    if (!bus_is_ready) return NULL;
    if (index >= bus_used)
        return NULL;
    return &bus_table[index];
}

bool bus_has(const char *name) {
    if (!bus_is_ready) return false;
    return bus_find(name) != NULL;
}

size_t bus_count(void) { return bus_used; }
bool   bus_ready(void) { return bus_is_ready; }

/* ops structs
 *
 * Each accessor returns the ops pointer of the first device of the matching class or NULL.
 * Only index 0 is exposed; multi-device access goes through bus_find_class() directly.
 */

/* ops: output device */
const struct port_output *std_output(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_OUTPUT, 0);
    return (d != NULL) ? (const struct port_output *)d->ops : NULL;
}
/* ops: input device */
const struct port_input *std_input(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_INPUT, 0);
    return (d != NULL) ? (const struct port_input *)d->ops : NULL;
}
/* ops: timer device */
const struct port_timer *std_timer(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_TIMER, 0);
    return (d != NULL) ? (const struct port_timer *)d->ops : NULL;
}
/* ops: clock device */
const struct port_clock *std_clock(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_CLOCK, 0);
    return (d != NULL) ? (const struct port_clock *)d->ops : NULL;
}
/* ops: storage device */
const struct port_storage *std_storage(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_STORAGE, 0);
    return (d != NULL) ? (const struct port_storage *)d->ops : NULL;
}
/* ops: aux device */
const struct port_auxiliary *std_aux(void) {
    const struct bus_device *d = bus_find_class(BUS_CLASS_AUXILIARY, 0);
    return (d != NULL) ? (const struct port_auxiliary *)d->ops : NULL;
}
