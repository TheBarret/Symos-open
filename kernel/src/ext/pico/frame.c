#include <lib/mem.h>
#include <core/arch/heap.h>
#include <core/klog.h>
#include <core/kprintf.h>
#include <ext/pico/frame.h>
#include <ext/pico/globals.h>

int frame_init(frame_bus* bus) {
    if (!bus) return 0;
    bus->memory = kmalloc(CPU_MEMORY_SIZE * sizeof(uint16_t));
    if (!bus->memory) return 0;
    memset(bus->memory, 0, CPU_MEMORY_SIZE * sizeof(uint16_t));
    bus->addr_a = 0;
    bus->addr_b = 0;
    bus->addr_dest = 0;
    bus->flags.zero = BIT_ZERO;
    bus->flags.carry = BIT_ZERO;
    bus->flags.overflow = BIT_ZERO;
    return 1;
}

void frame_discard(frame_bus* bus) {
    if (!bus || !bus->memory) return;
    kfree(bus->memory);
    bus->memory = NULL;
}

int frame_write(frame_bus* bus, uint16_t addr, uint16_t value) {
    /* addr is uint16_t, so its maximum value is 65535.
     * MEMORY_SIZE is 65536, addr >= MEMORY_SIZE is mathematically impossible.
     * No bounds check is required here.
     */
    bus->memory[addr] = value;
    return 1;
}

uint16_t frame_read(const frame_bus* bus, uint16_t addr) {
    /* addr is uint16_t, so its maximum value is 65535.
     * MEMORY_SIZE is 65536, addr >= MEMORY_SIZE is mathematically impossible.
     * No bounds check is required here.
     */
    return bus->memory[addr];
}

int frame_execute(frame_bus* bus, const bit control[4]) {
    /* addr_a, addr_b, and addr_dest are uint16_t.
     * MEMORY_SIZE is 65536, bounds checks are mathematically impossible.
     */

    /* Convert operands from uint16_t to bit[] arrays */
    bit A[BIT_WORD_WIDTH];
    bit B[BIT_WORD_WIDTH];
    bit result[BIT_WORD_WIDTH];

    if (!uint16_to_bits(bus->memory[bus->addr_a], A, BIT_WORD_WIDTH)) {
        return 0;
    }
    if (!uint16_to_bits(bus->memory[bus->addr_b], B, BIT_WORD_WIDTH)) {
        return 0;
    }

    /* Run the ALU */
    alu_flags alu_f;
    if (!alu_forward(A, B, BIT_WORD_WIDTH, control, result, &alu_f)) {
        return 0;
    }

    /* Convert result back and store */
    uint16_t out;
    if (!bits_to_uint16(result, BIT_WORD_WIDTH, &out)) {
        return 0;
    }
    bus->memory[bus->addr_dest] = out;

    /* Update flags */
    bus->flags.zero     = alu_f.zero;
    bus->flags.carry    = alu_f.carry;
    bus->flags.overflow = alu_f.overflow;

    return 1;
}

int frame_alu_op(frame_bus* bus, uint16_t addr_a, uint16_t addr_b, uint16_t addr_dest, const bit control[4]) {
    bus->addr_a   = addr_a;
    bus->addr_b   = addr_b;
    bus->addr_dest = addr_dest;
    return frame_execute(bus, control);
}

int frame_load_immediate(frame_bus* bus, uint16_t addr, uint16_t value) { return frame_write(bus, addr, value); }

int frame_load(frame_bus* bus, const uint16_t* words, size_t count) {
    if (bus == NULL || words == NULL) {
        return 0;
    }
    if (count > (size_t)(CPU_MEMORY_SIZE - CPU_PROGRAM_START)) {
        return 0;
    }
    for (size_t i = 0; i < count; i++) {
        if (!frame_write(bus, (uint16_t)(CPU_PROGRAM_START + i), words[i])) {
            return 0;
        }
    }
    return 1;
}

void frame_dump(const frame_bus* bus, uint16_t start, uint16_t end) {
    /* Start and end are uint16_t.
     * MEMORY_SIZE is 65536, bounds checks are mathematically impossible.
     */
    if (start > end) return;

    kprintf("frame_bus [%03u..%03u]:\n", start, end);
    for (uint16_t i = start; i <= end; i++) {
        kprintf("  [%03u] = 0x%04X", i, bus->memory[i]);
        if (i < CPU_NUM_REGISTERS) {
            kprintf("  (R%u)", i);
        }
        kprintf("\n");
    }
}
