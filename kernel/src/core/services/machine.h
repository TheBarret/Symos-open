#ifndef CORE_SERVICES_MACHINE_H
#define CORE_SERVICES_MACHINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool machine_can_run(void);
bool machine_welcome(void);
void machine_begin(void);
__attribute__((noreturn)) void machine_shutoff(void);

#endif
