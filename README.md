# Symos-open

Symos-open is a small, bootable x86-64 hobby kernel for experimenting with operating-system internals. It is an intentionally evolving side project: features are added gradually, APIs and behavior may change, and there is no fixed product roadmap or compatibility promise.

The project is primarily a learning and experimentation platform for low-level C and assembly code. It does not aim to replace a general-purpose operating system.

## Current capabilities

- **Boot and architecture:** boots through Limine in BIOS or UEFI mode, with GDT, 256-vector IDT, PIC, LAPIC platform support, CPU/CPUID/TSC detection, and a panic/crash reporter.
- **Memory:** Limine memory-map parsing, physical memory manager, virtual memory manager, HHDM-based physical-address access, and a custom heap.
- **Devices:** PS/2 keyboard, PIT timer, CMOS RTC, PCI enumeration, serial console, and framebuffer console.
- **Kernel services:** interrupt handling, kernel logging, formatted output, a cooperative task/loop scheduler, shell command dispatch, and extension initialization by priority.
- **Ramfs:** an in-memory VFS with directories, files, handles, append/truncate behavior, seeking, unlinking, path normalization, and shell commands such as `ls`, `cd`, `cat`, `catn`, and `rm`.
- **Networking:** PCI discovery and Intel E1000e driver support, Ethernet/ARP, IPv4, ICMP, and a small TCP implementation with an HTTP/1.0-style status and monitor endpoint.
- **Interactive shell:** a small text shell with command lookup, typed arguments, usage reporting, command help, uptime, IRQ, memory, and system diagnostics.
- **Experimental extensions:** frame-buffer UI, LZ4 compression commands, memory tools and heap tests, a 16-bit Pico CPU emulator, Jargon generation, and optional system applets.

## Project status

Symos-open is a **hobby project maintained as one continuous open experiment**, not as a finalized product or stable distribution. The `"open"` name reflects that it is open-ended and may grow in small, independent additions over time.

The kernel is currently a single-threaded, low-memory environment intended for QEMU and other experimental virtualized or physical setups. It has no POSIX process model or general userspace ABI, and networking and hardware support are limited to the implementations in this repository.

### Boot flow
```
    kmain
     ├─ Stage 1: boot_protocol_ok?
     |                ↳ → klog → serial → gdt → idt → pmm → vmm → heap → pic → timer → cpu_sti → vfs → rtc
     ├─ Stage 2: machine_bootstrap
     │           ├─ kbd_init (halt if none)
     │           ├─ log_open(/kernel.log), print_machine_info
     │           ├─ pci_discover → catalog_build/report → load_net_init (if SYM_USE_NET)
     │           │     └─ net_init → net_selftest (ARP) + net_selftest_ipv4 (ICMP)
     │           ├─ load_lib_init (seed, rnd16/32)
     │           ├─ load_bus (bus_init + register 6 classes)
     │           ├─ ext_init_all
     │           └─ cmd_selfcheck
     └─ Stage 3: machine_welcome → machine_can_run → loop_run(cpu_sti_hlt)
```

## Screenshots

### Kernel console

<img width="1186" height="763" alt="image" src="https://github.com/user-attachments/assets/2ad992e7-8283-45ca-87e7-24730dc8a05f" />

### Web-based system monitor

*Caution: The kernel is not designed to be exposed on the public internet, only LAN!*  

The kernel will, if `config.h` has enabled the network, launch a webserver over `http` (no ssl).  
Browse and navigate to `http://127.0.0.1:8080/`.  

<img width="1909" height="996" alt="image" src="https://github.com/user-attachments/assets/759c4c13-5a3f-4491-8ba0-6ca2928eb412" />


<img width="770" height="280" alt="image" src="https://github.com/user-attachments/assets/a2f67f55-4498-423c-9d9d-28cbb23055b2" />  

*or `make run-serial` headless and pull the raw API `http://127.0.0.1:8080/status`*  




## Building and running

The top-level Makefile builds a bootable ISO and can run it in QEMU.

Install the usual GNU/Linux build tools, a C compiler, NASM, QEMU, Xorriso, Git, Make, and curl. From the repository root:

```sh
./kernel/get-deps
make
make run
```

Useful targets:

```sh
make run-bios       # BIOS boot
make run-serial     # BIOS boot with serial output and no graphical window
make run            # UEFI boot using an automatically downloaded OVMF image
make clean
make distclean
```

The default QEMU configuration provides `n` MiB of RAM and forwards host port `8080` to guest HTTP port `80`.

At `GNUmakefile` (root folder):  

  `QEMUFLAGS := -m 32M -serial stdio -cpu max -rtc base=localtime -netdev user,id=n0,hostfwd=tcp::8080-:80 -device e1000e,netdev=n0`  

### Default settings
- `-m <int>M`            : Use `n` mb memory (low-profile around 32mb~)
- `-serial stdio`        : Route IO to default endpoints (stdio)

### Time source
- `-rtc base=localtime`  : Use host date & time as source

### CPU Features
- `-cpu max`             : Qemu will expose host cpu capabilities

### Network Stack

- `-device e1000e,netdev=n0` : Assign `e1000e` device to `n0`
- `-netdev user,id=n0,hostfwd=tcp::8080-:80` : Forwarding `qemu:8080` to `kernel:80`, using device `n0`.

These parameters make QEMU and kernel RTC and Network stack operational.  

Extensions are selectable at build time:

```sh
make EXTENSIONS="system memory tools" run-bios
```

Available extension directories include `fbcon`, `system`, `memory`, `lz4`, `tools`, `pico`, and `jargon`. The default extension set is defined in both Makefiles.

## Source layout

- `kernel/src/main.c` - kernel startup and boot sequence
- `kernel/src/core/arch/` - CPU, GDT, IDT, memory, interrupts, boot protocol, and serial
- `kernel/src/core/dev/` - keyboard, console, timer, RTC, PCI, and VFS
- `kernel/src/core/network/` - E1000e, Ethernet, ARP, IPv4, ICMP, TCP, and HTTP
- `kernel/src/core/services/` - cooperative loop, machine initialization, and logging
- `kernel/src/ext/` - optional framebuffer, tools, compression, emulator, and application extensions
- `kernel/src/lib/` - small freestanding memory, string, random, hash, and measurement helpers

## Third-party software

- [LZ4](https://github.com/lz4/lz4) - compression
- [Limine](https://github.com/limine-bootloader/limine) - bootloader
- [Flanterm](https://github.com/mintsuki/flanterm) - framebuffer terminal
- [CC runtimes](https://github.com/osdev0/cc-runtime) - freestanding compiler runtime support
- [Debian Console Fonts](https://packages.debian.org/unstable/fonts/psf-unifont) - console font resources
