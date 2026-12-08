#ifndef EXT_PICO_GLOBALS_H
#define EXT_PICO_GLOBALS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define CPU_NAME     "pico"  /* fullname */
#define CPU_VERSION  "0.1.0" /* version */

/* Pico 16-bit ALU with 4-bit control (16 operations)
 *
 * Operation encoding:
 *   0000: ADD        - A + B
 *   0001: SUB        - A - B
 *   0010: AND        - A & B
 *   0011: OR         - A | B
 *   0100: XOR        - A ^ B
 *   0101: NAND       - ~(A & B)
 *   0110: NOR        - ~(A | B)
 *   0111: NOT_A      - ~A
 *   1000: PASS_A     - A
 *   1001: PASS_B     - B
 *   1010: SHL        - A << 1
 *   1011: SHR        - A >> 1
 *   1100: ROL        - rotate left by 1
 *   1101: ROR        - rotate right by 1
 *   1110: CMP        - compare (flags only, result = 0)
 *   1111: SYS        - extensions
 */

/* pico.h */
// ALU opcodes (4-bit control word)
typedef enum {
    ALU_OP_ADD    = 0x0,
    ALU_OP_SUB    = 0x1,
    ALU_OP_AND    = 0x2,
    ALU_OP_OR     = 0x3,
    ALU_OP_XOR    = 0x4,
    ALU_OP_NAND   = 0x5,
    ALU_OP_NOR    = 0x6,
    ALU_OP_NOT    = 0x7,
    ALU_OP_PASS_A = 0x8,
    ALU_OP_PASS_B = 0x9,
    ALU_OP_SHL    = 0xA,
    ALU_OP_SHR    = 0xB,
    ALU_OP_ROL    = 0xC,
    ALU_OP_ROR    = 0xD,
    ALU_OP_CMP    = 0xE,
    ALU_OP_SYS    = 0xF
} ALUOp;

typedef enum {
    CPU_M_NORMAL          = 0, /* default */
    CPU_M_SATURATE        = 1, /* todo */
    CPU_M_SIGNED          = 2, /* todo */
    CPU_M_ROUND           = 3, /* todo */
    CPU_M_POLARITY_INVERT = 4  /* todo */
} MachineMode;

// Wire-bank layout for introspection
enum {
    WIRE_CONTROL_BASE = 0,   /* [0..3]   control nibble         */
    WIRE_RESULT_BASE  = 4,   /* [4..19]  16 result bits         */
    WIRE_CARRY_BASE   = 20,  /* [20..35] 16 carry-chain bits    */
    WIRE_ZERO         = 36,
    WIRE_CARRY_FLAG   = 37,
    WIRE_OVERFLOW     = 38,
    WIRE_COUNT        = 64
};

/* wires */

#define WIRE_RESULT_BASE   0   /* [0..15]  final result[i], post-mux */
#define WIRE_CARRY_BASE   16   /* [16..31] carry_out of full_adder at stage i (ripple) */
#define WIRE_CONTROL_BASE 32   /* [32..35] c0..c3 */
#define WIRE_ZERO         36
#define WIRE_CARRY_FLAG   37
#define WIRE_OVERFLOW     38   /* [39..63] reserved for now*/

/*  Register aliases  */

#define R0 0
#define R1 1
#define R2 2
#define R3 3
#define R4 4
#define R5 5
#define R6 6
#define R7 7

/* frame.h */

#define CPU_MEMORY_SIZE 65536    // Pico 64K frame
#define CPU_NUM_REGISTERS 8      // Pico R0-R7; addresses 0-7
#define CPU_PROGRAM_START 512    // Pico Magic number; all programs start at 0x0200

/* sys.h */

#define CPU_SYS_FN_MAX 256u     // max command length
#define CPU_SYS_WRITE_MAX 64  // max write bytes lenght

enum {                  // error codes returned in R0 (carry flag is set alongside)
    CPU_E_OK    = 0,
    CPU_E_NOSYS = 1,   /* no function registered for this id */
    CPU_E_FAULT = 2,   /* pico address range outside memory  */
    CPU_E_INVAL = 3    /* bad argument                       */
};

enum {                  //sys function table & ids
    CPU_SYS_EMPTY       = 0x00,
    CPU_SYS_PRINT       = 0x01,
    CPU_SYS_SLEEP       = 0x02,
    CPU_SYS_CLEAR       = 0x03,
    CPU_SYS_FLUSH       = 0x04,
    CPU_SYS_REFRESH     = 0x05,
    CPU_SYS_FG_SET      = 0x07,
    CPU_SYS_FG_RESET    = 0x08,
    CPU_SYS_BG_SET      = 0x09,
    CPU_SYS_BG_RESET    = 0x0A,
    CPU_SYS_AUTOFLUSH   = 0x0B,
};

/* SYS colour model: bit 3 = bright, bits 2:0 = ANSI hue */
enum {
    ANSI_BLACK          = 0x0,
    ANSI_RED            = 0x1,
    ANSI_GREEN          = 0x2,
    ANSI_YELLOW         = 0x3,
    ANSI_BLUE           = 0x4,
    ANSI_MAGENTA        = 0x5,
    ANSI_CYAN           = 0x6,
    ANSI_WHITE          = 0x7,
    ANSI_BRIGHT_BLACK   = 0x8,
    ANSI_BRIGHT_RED     = 0x9,
    ANSI_BRIGHT_GREEN   = 0xA,
    ANSI_BRIGHT_YELLOW  = 0xB,
    ANSI_BRIGHT_BLUE    = 0xC,
    ANSI_BRIGHT_MAGENTA = 0xD,
    ANSI_BRIGHT_CYAN    = 0xE,
    ANSI_BRIGHT_WHITE   = 0xF,
};

#endif
