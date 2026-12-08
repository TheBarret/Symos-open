#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <lib/mem.h>
#include <core/version.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <ext/pico/pico.h>
#include <ext/pico/adder.h>
#include <ext/pico/sys.h>
#include <ext/pico/globals.h>
#include <core/services/logger.h>


/* Definition of the single global instance (declared extern in header) */
Machine g_machine;

/* Internal helpers */


/* Encode a 4-bit opcode LSB-first into a control-bit array. */
static void op_to_control(ALUOp op, bit control[4])
{
    const uint8_t val = (uint8_t)op & 0x0F;
    for (int i = 0; i < 4; ++i) {
        control[i] = ((val >> i) & 1u) ? BIT_ONE : BIT_ZERO;
    }
}

static inline uint8_t bit_to_u8(bit b) { return b.v ? 1u : 0u; }
static inline bit     u8_to_bit(uint8_t v) { return (bit){ v ? 1u : 0u }; }

/* Default wire-bank contents (all logic-zero). */
static void clear_wires(bit *wires, size_t n)
{
    for (size_t i = 0; i < n; ++i) wires[i] = BIT_ZERO;
}


/* Lifecycle */

void cpu_init(Machine* state)
{
    if (!state) return;

    memset(state, 0, sizeof *state);
    frame_init(&state->bus);

    state->pc                   = CPU_PROGRAM_START;
    state->cycle_count          = 0;
    state->halted               = 0;
    state->mode                 = CPU_M_NORMAL;
    state->saturation_enabled   = 0;
    state->signed_mode          = 0;

    clear_wires(state->alu_wires, WIRE_COUNT);
    clear_wires(state->bus_lines, 16);
}

void cpu_reset(Machine* state)
{
    cpu_init(state);
}

int cpu_load(Machine* state, const uint16_t* program, size_t count)
{
    if (!state || !program) return 0;
    return frame_load(&state->bus, program, count);
}


/* Execution */

int cpu_step(Machine* state)
{
    if (!state || state->halted) return 0;

    const uint16_t instruction = frame_read(&state->bus, state->pc);
    state->pc++;
    state->cycle_count++;

    /* Format: [15:12]=opcode, [11:8]=dest, [7:4]=src1, [3:0]=src2 */
    const ALUOp  op   = (ALUOp)((instruction >> 12) & 0x0F);
    const uint16_t dest = (instruction >> 8) & 0x0F;
    const uint16_t src1 = (instruction >> 4) & 0x0F;
    const uint16_t src2 = instruction & 0x0F;

    if (op == ALU_OP_SYS) {
        if ((instruction >> 8) & 0x0F) return 0;   /* malformed */
        return cpu_sys_call(state, (uint8_t)(instruction & 0xFF));
    }
    return cpu_alu_op(state, src1, src2, dest, op);
}

uint64_t cpu_run(Machine* state, uint64_t max_cycles)
{
    if (!state) return 0;

    uint64_t executed = 0;
    while (executed < max_cycles && !state->halted) {
        if (!cpu_step(state)) break;
        executed++;
    }
    return executed;
}

void cpu_halt(Machine* state)
{
    if (state) state->halted = 1;
}


/* ALU bridge */


int cpu_alu_op(Machine* state, uint16_t src1, uint16_t src2,
                   uint16_t dest, ALUOp op)
{
    if (!state) return 0;
    bit control[4];
    op_to_control(op, control);
    return frame_alu_op(&state->bus, src1, src2, dest, control);
}


/* Memory & registers */


int cpu_write(Machine* state, uint16_t addr, uint16_t value)
{
    if (!state) return 0;
    return frame_write(&state->bus, addr, value);
}

uint16_t cpu_read(const Machine* state, uint16_t addr)
{
    if (!state) return 0;
    return frame_read(&state->bus, addr);
}

uint16_t cpu_get_register(const Machine* state, uint8_t reg)
{
    if (!state || reg >= CPU_NUM_REGISTERS) return 0;
    return frame_read(&state->bus, reg);
}

int cpu_set_register(Machine* state, uint8_t reg, uint16_t value)
{
    if (!state || reg >= CPU_NUM_REGISTERS) return 0;
    return frame_write(&state->bus, reg, value);
}


/* Flags & wires */


uint8_t cpu_get_zero_flag(const Machine* state)
{
    return state ? bit_to_u8(state->bus.flags.zero) : 0;
}
uint8_t cpu_get_carry_flag(const Machine* state)
{
    return state ? bit_to_u8(state->bus.flags.carry) : 0;
}
uint8_t cpu_get_overflow_flag(const Machine* state)
{
    return state ? bit_to_u8(state->bus.flags.overflow) : 0;
}
uint8_t cpu_get_wire(const Machine* state, uint8_t index)
{
    if (!state || index >= WIRE_COUNT) return 0;
    return bit_to_u8(state->alu_wires[index]);
}


/* Modes */


void cpu_set_mode(Machine* state, MachineMode mode)
{
    if (!state) return;
    state->mode = (uint8_t)mode;
}

MachineMode cpu_get_mode(const Machine* state)
{
    return state ? (MachineMode)state->mode : CPU_M_NORMAL;
}


/* Snapshots */


void cpu_snapshot(const Machine* state,
                      uint16_t* memory_copy,
                      uint16_t* registers_copy,
                      uint16_t* flags)
{
    if (!state) return;

    if (memory_copy) {
        memcpy(memory_copy, state->bus.memory, sizeof state->bus.memory);
    }
    if (registers_copy) {
        for (int i = 0; i < CPU_NUM_REGISTERS; ++i) {
            registers_copy[i] = frame_read(&state->bus, (uint16_t)i);
        }
    }
    if (flags) {
        flags[0] = bit_to_u8(state->bus.flags.zero);
        flags[1] = bit_to_u8(state->bus.flags.carry);
        flags[2] = bit_to_u8(state->bus.flags.overflow);
    }
}


/* Traced ALU execution (gate-level introspection)*/


static void trace_carry_chain(uint16_t a_val, uint16_t b_val,
                              bit carry_in, bit wires_out[BIT_WORD_WIDTH])
{
    bit A[BIT_WORD_WIDTH], B[BIT_WORD_WIDTH];
    uint16_to_bits(a_val, A, BIT_WORD_WIDTH);
    uint16_to_bits(b_val, B, BIT_WORD_WIDTH);

    bit carry = carry_in;
    for (size_t i = 0; i < BIT_WORD_WIDTH; ++i) {
        full_adder_result fa = full_adder(A[i], B[i], carry);
        wires_out[i] = fa.carry_out;
        carry        = fa.carry_out;
    }
}

int cpu_alu_op_traced(Machine* state, uint16_t src1, uint16_t src2,
                          uint16_t dest, ALUOp op)
{
    if (!state) return 0;

    /* Capture operands before execution (dest may alias src1/src2). */
    const uint16_t a_val = frame_read(&state->bus, src1);
    const uint16_t b_val = frame_read(&state->bus, src2);

    bit control[4];
    op_to_control(op, control);

    if (!frame_alu_op(&state->bus, src1, src2, dest, control)) return 0;

    /* Control bits */
    for (int i = 0; i < 4; ++i) {
        state->alu_wires[WIRE_CONTROL_BASE + i] = control[i];
    }

    /* Result bits */
    bit result_bits[BIT_WORD_WIDTH];
    uint16_to_bits(frame_read(&state->bus, dest), result_bits, BIT_WORD_WIDTH);
    for (int i = 0; i < BIT_WORD_WIDTH; ++i) {
        state->alu_wires[WIRE_RESULT_BASE + i] = result_bits[i];
    }

    /* Carry-chain bits — only meaningful for ADD/SUB/CMP. */
    if (op == ALU_OP_ADD || op == ALU_OP_SUB || op == ALU_OP_CMP) {
        const bit      carry_in = (op == ALU_OP_ADD) ? BIT_ZERO : BIT_ONE;
        const uint16_t b_operand =
            (op == ALU_OP_ADD) ? b_val : (uint16_t)~b_val;
        bit carry_wires[BIT_WORD_WIDTH];
        trace_carry_chain(a_val, b_operand, carry_in, carry_wires);
        for (int i = 0; i < BIT_WORD_WIDTH; ++i) {
            state->alu_wires[WIRE_CARRY_BASE + i] = carry_wires[i];
        }
    } else {
        for (int i = 0; i < BIT_WORD_WIDTH; ++i) {
            state->alu_wires[WIRE_CARRY_BASE + i] = BIT_ZERO;
        }
    }

    /* flags, straight from result */
    state->alu_wires[WIRE_ZERO]       = state->bus.flags.zero;
    state->alu_wires[WIRE_CARRY_FLAG] = state->bus.flags.carry;
    state->alu_wires[WIRE_OVERFLOW]   = state->bus.flags.overflow;

    return 1;
}

/* Debug */

void cpu_dump(Machine* state, uint16_t start, uint16_t end)
{
    if (state) frame_dump(&state->bus, start, end);
}

const char* cpu_op_to_string(ALUOp op)
{
    switch (op) {
        case ALU_OP_ADD:    return "ADD";
        case ALU_OP_SUB:    return "SUB";
        case ALU_OP_AND:    return "AND";
        case ALU_OP_OR:     return "OR";
        case ALU_OP_XOR:    return "XOR";
        case ALU_OP_NAND:   return "NAND";
        case ALU_OP_NOR:    return "NOR";
        case ALU_OP_NOT:    return "NOT";
        case ALU_OP_PASS_A: return "PASS_A";
        case ALU_OP_PASS_B: return "PASS_B";
        case ALU_OP_SHL:    return "SHL";
        case ALU_OP_SHR:    return "SHR";
        case ALU_OP_ROL:    return "ROL";
        case ALU_OP_ROR:    return "ROR";
        case ALU_OP_CMP:    return "CMP";
        case ALU_OP_SYS:    return "SYS";
        default:                return "UNDEFINED";
    }
}
/* Shell runtimes examples */
/*
int cmd_pico_fb_color_0(const struct cmd_args *a)
{
    (void)a;
    cpu_reset(&g_machine);
    LI(R0, ANSI_BLACK);
    SYS_FG_SET();
    LI(R0, ANSI_WHITE);
    SYS_BG_SET();
    SYS_CLEAR();
    return CMD_OK;
}
int cmd_pico_fb_color_1(const struct cmd_args *a)
{
    (void)a;
    cpu_reset(&g_machine);
    LI(R0, ANSI_WHITE);
    SYS_FG_SET();
    LI(R0, ANSI_BLACK);
    SYS_BG_SET();
    SYS_CLEAR();
    return CMD_OK;
}
SYM_COMMAND(col0, "", "Set white color theme", cmd_pico_fb_color_0);
SYM_COMMAND(col1, "", "Set black color theme", cmd_pico_fb_color_1);

*/

/* extension greeter */

static int pico_init(void) {
    /* announce in log */
    log_write("    pico_init(pc=0x%04u,mode=%u,wires=%u)\n",
             (unsigned)CPU_PROGRAM_START, (unsigned)CPU_M_NORMAL, (unsigned)WIRE_COUNT);
    cpu_init(&g_machine);

    /* sys.h extensions */
    struct { uint8_t id; cpu_sys_fn fn; const char *name; } tbl[] = {
        { CPU_SYS_PRINT,        system_write, "print" },
        { CPU_SYS_SLEEP,        system_sleep, "sleep" },
        { CPU_SYS_FG_SET,    system_fb_fg_set, "fbfgs" },
        { CPU_SYS_FG_RESET,  system_fb_fg_reset, "fbfgr" },
        { CPU_SYS_BG_SET,    system_fb_bg_set, "fbbgs" },
        { CPU_SYS_BG_RESET,  system_fb_bg_reset, "fbbgr" },
        { CPU_SYS_AUTOFLUSH, system_fb_autoflush, "fbaf" },
        { CPU_SYS_CLEAR,     system_fb_clear, "fbc" },
        { CPU_SYS_FLUSH,     system_fb_flush, "fbf" },
        { CPU_SYS_REFRESH,   system_fb_refresh, "fbr" },
    };
    for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++) {
        if (!cpu_sys_register(tbl[i].id, tbl[i].fn)) {
            log_write("    warning, %u (%s) already registered\n", tbl[i].id, tbl[i].name);
            klog_error("pico_init() duplicate found in `SYS` table\n");
        }
    }
    return 0;
}
SYM_EXTENSION(cpu16, pico_init, EXT_PRIO_SERVICE);
