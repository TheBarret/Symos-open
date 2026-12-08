#ifndef EXT_PICO_ALU_H
#define EXT_PICO_ALU_H

#include <stddef.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <ext/pico/bit.h>
#include <ext/pico/globals.h>

/*
 * ALU flags
 */
typedef struct {
    bit zero;      /* Result is all zeros */
    bit carry;     /* Carry out of MSB (unsigned overflow) */
    bit overflow;  /* Signed overflow (two's complement) */
} alu_flags;

/*
 * 16-bit ripple-carry adder.
 * Built entirely from full_adders.
 *
 * Parameters:
 *   - A, B: input operands (must be BIT_WORD_WIDTH bits)
 *   - bits_len: must equal BIT_WORD_WIDTH (enforced at runtime)
 *   - carry_in: carry input (0 or 1)
 *   - sum: output buffer (must be BIT_WORD_WIDTH bits)
 *   - carry_out: carry out of MSB
 *   - carry_into_msb: carry that was fed into the MSB (for overflow detection)
 *
 * Returns:
 *   1 on success, 0 on error (NULL pointer, wrong length, invalid bits)
 */

int adder_16(
    const bit* A,
    const bit* B,
    size_t bits_len,
    bit carry_in,
    bit* sum,
    bit* carry_out,
    bit* carry_into_msb
);

/*
 * ALU forward path.
 *
 * Parameters:
 *   - A, B: input operands (must be BIT_WORD_WIDTH bits)
 *   - bits_len: must equal BIT_WORD_WIDTH (enforced at runtime)
 *   - control: 4-bit operation selector (control[0] = LSB)
 *   - result: output buffer (must be BIT_WORD_WIDTH bits)
 *   - flags: output flags (zero, carry, overflow)
 *
 * Returns:
 *   1 on success, 0 on error (NULL pointer, wrong length, invalid bits)
 */
int alu_forward(
    const bit* A,
    const bit* B,
    size_t bits_len,
    const bit control[4],
    bit* result,
    alu_flags* flags
);

#endif
