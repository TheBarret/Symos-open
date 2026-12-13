/* codebase: 0.3.0
 *
 * 0.0.1 : GRUB bootloader, headerless, monolithic kernel
 * 0.1.0 : ported for Limine bootloader, 64bits, single-threaded with heap, cpu, interrupts, ramfs
 * 0.2.0 : refined shell manager, modular expansion framework, services, applications
 * 0.3.0 : added RTC driver, pci probe, network stack
 */

/* kernel core */
#include <core/version.h>           // Master version, includes master config.h
#include <core/arch/boot.h>         // Limine API vectors and helpers
#include <core/arch/cpu.h>          // CPU tables, CPUID, TSC-clock
#include <core/arch/serial.h>       // Serial sink
#include <core/arch/gdt.h>          // Global descriptor table, ring 0
#include <core/arch/idt.h>          // Interrupt Descriptor Table, 256 vectors
#include <core/arch/pic.h>          // 8259 PIC Driver, virtual wires (LAPIC), interrupt platform
#include <core/arch/isr.h>          // Interrupt Service Routine (ISR), isr_stubs.S stub wrapper
#include <core/arch/pmm.h>          // Physical memory manager
#include <core/arch/vmm.h>          // Virtual memory manager, ownership with PMM-backed frames
#include <core/arch/heap.h>         // generic heap, block headers, immediate coalescing, pmm_alloc_contig via HHDM

/* kernel devices */
#include <core/dev/keyboard.h>   // Keyboard device
#include <core/dev/console.h>   // Console device, ps/2
#include <core/dev/vfs.h>       // Virtual File System, ramfs
#include <core/dev/timer.h>     // Clock controller
#include <core/dev/rtc.h>     // rtc controller

/* kernel modules */
#include <core/kprintf.h>   // Formatted output
#include <core/klog.h>      // Kernel logger extension (kern, info, warn, error)
#include <core/panic.h>     // Panic handlers
#include <core/services/loop.h> // thread helper
#include <core/services/machine.h> // general operation helper

void kmain(void) {
    // Stage 1 ---------------------------------------------------------------------------
    // Limine validation logic or hang forever
    if (!boot_protocol_ok()) { cpu_halt_forever(); }
    klog_init();                // kernel logger
    serial_init();              // serial
    gdt_init();                 // CPU tables (no heap required)
    idt_init();                 // CPU tables (no heap required)
    pmm_init();                 // memory
    vmm_init();                 // memory
    heap_init();                // memory
    pic_init();                 // interrupts
    timer_init();               // interrupts
    cpu_sti();                  // interrupts
    vfs_init();                 // ramfs
    rtc_init();                 // date and time
    // Stage 2 ---------------------------------------------------------------------------
    machine_bootstrap();            // bootstraps, loop control, logs, pci, network stack
    // Stage 3 ---------------------------------------------------------------------------
    machine_welcome();          // screen welcome
    if (!machine_can_run()) { PANIC("kmain() loop.c not initialized"); }
    loop_run(cpu_sti_hlt);      /* managed by loop.c, noreturn */
}
