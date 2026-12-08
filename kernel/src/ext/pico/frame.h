#ifndef EXT_PICO_FRAME_H
#define EXT_PICO_FRAME_H

#include <stdint.h>
#include <stddef.h>
#include <ext/pico/alu.h>

typedef struct {
    bit zero;
    bit carry;
    bit overflow;
} frame_flags;

typedef struct {
    uint16_t *memory;
    uint16_t  addr_a;
    uint16_t  addr_b;
    uint16_t  addr_dest;
    frame_flags flags;
} frame_bus;

int  frame_init(frame_bus* bus);
void frame_discard(frame_bus* bus);

int frame_write(frame_bus* bus, uint16_t addr, uint16_t value);
uint16_t frame_read(const frame_bus* bus, uint16_t addr);
int frame_execute(frame_bus* bus, const bit control[4]);
int frame_alu_op(frame_bus* bus, uint16_t addr_a, uint16_t addr_b, uint16_t addr_dest, const bit control[4]);
int frame_load_immediate(frame_bus* bus, uint16_t addr, uint16_t value);
void frame_dump(const frame_bus* bus, uint16_t start, uint16_t end);
int frame_load(frame_bus* bus, const uint16_t* words, size_t count);

#endif
