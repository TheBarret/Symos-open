#ifndef CORE_SERVICES_MACHINE_H
#define CORE_SERVICES_MACHINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <core/arch/cpu.h>
#include <core/dev/timer.h>

/* codebase: 0.3.0 */

/* todo create machine frame:
 * - establishb capabilities system wide
 * - toggle capabilities on/off

struct host {
    // cpu info
    cpu_info    cpu;
    uint64_t    cpu_tsc_hz;
    // memory info

    // capabilities
    bool        ramfs_enabled;
    bool        timer_enabled;
    bool        pci_enabled;
    bool        pcica_enabled;
    bool        net_enabled;
    bool        http_enabled;
};
 */

bool machine_can_run(void);
bool machine_welcome(void);
void machine_bootstrap(void);
__attribute__((noreturn)) void machine_shutoff(void);

#endif
