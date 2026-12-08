#ifndef EXT_PICO_PROGRAM_H
#define EXT_PICO_PROGRAM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <ext/pico/bit.h>
#include <ext/pico/frame.h>
#include <ext/pico/globals.h>

typedef struct {
    frame_bus bus;
    uint16_t  pc;
    uint64_t  cycle_count;
    uint8_t   halted;

    bit       alu_wires[WIRE_COUNT];
    bit       bus_lines[16];

    uint8_t   mode;
    uint8_t   saturation_enabled;
    uint8_t   signed_mode;
} Machine;

/* Single global instance — declared here, DEFINED in program.c */
extern Machine g_machine;

/*  Assembly-style macros (return 1 on success, 0 on failure)  */
#define ADD(a,b,d)   cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_ADD_VAL)
#define SUB(a,b,d)   cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_SUB_VAL)
#define AND(a,b,d)   cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_AND_VAL)
#define OR(a,b,d)    cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_OR_VAL)
#define XOR(a,b,d)   cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_XOR_VAL)
#define NAND(a,b,d)  cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_NAND_VAL)
#define NOR(a,b,d)   cpu_alu_op(&g_machine, (a), (b), (d), ALU_OP_NOR_VAL)
#define NOT(a,d)     cpu_alu_op(&g_machine, (a), (a), (d), ALU_OP_NOT_VAL)
#define SHL(a,d)     cpu_alu_op(&g_machine, (a), (a), (d), ALU_OP_SHL_VAL)
#define SHR(a,d)     cpu_alu_op(&g_machine, (a), (a), (d), ALU_OP_SHR_VAL)
#define CMP(a,b)     cpu_alu_op(&g_machine, (a), (b), 0,   ALU_OP_CMP_VAL)
#define SYSCALL(id)  cpu_sys_call(&g_machine, (id))
#define LI(r,v)      cpu_set_register(&g_machine, (r), (v))
#define MOV(d,s)     cpu_alu_op(&g_machine, (s), (s), (d), ALU_OP_PASS_A_VAL)

#define FLAGS_Z()    cpu_get_zero_flag(&g_machine)
#define FLAGS_C()    cpu_get_carry_flag(&g_machine)
#define FLAGS_V()    cpu_get_overflow_flag(&g_machine)

#define SYS_CLEAR()       cpu_sys_call(&g_machine, CPU_SYS_CLEAR)
#define SYS_FLUSH()       cpu_sys_call(&g_machine, CPU_SYS_FLUSH)
#define SYS_REFRESH()     cpu_sys_call(&g_machine, CPU_SYS_REFRESH)
#define SYS_FG_SET()      cpu_sys_call(&g_machine, CPU_SYS_FG_SET)
#define SYS_FG_RESET()    cpu_sys_call(&g_machine, CPU_SYS_FG_RESET)
#define SYS_BG_SET()      cpu_sys_call(&g_machine, CPU_SYS_BG_SET)
#define SYS_BG_RESET()    cpu_sys_call(&g_machine, CPU_SYS_BG_RESET)
#define SYS_AUTOFLUSH()   cpu_sys_call(&g_machine, CPU_SYS_AUTOFLUSH)

/*  Lifecycle  */
void    cpu_init(Machine* state);
void    cpu_reset(Machine* state);
int     cpu_load(Machine* state, const uint16_t* program, size_t count);

/*  Execution  */
int      cpu_step(Machine* state);
uint64_t cpu_run(Machine* state, uint64_t max_cycles);
void     cpu_halt(Machine* state);

/*  ALU bridge  */
int     cpu_alu_op(Machine* state, uint16_t src1, uint16_t src2,
                   uint16_t dest, ALUOp op);
int     cpu_alu_op_traced(Machine* state, uint16_t src1, uint16_t src2,
                          uint16_t dest, ALUOp op);

/*  Memory & registers  */
int      cpu_write(Machine* state, uint16_t addr, uint16_t value);
uint16_t cpu_read(const Machine* state, uint16_t addr);
uint16_t cpu_get_register(const Machine* state, uint8_t reg);
int      cpu_set_register(Machine* state, uint8_t reg, uint16_t value);

/*  Flags & wires  */
uint8_t  cpu_get_zero_flag(const Machine* state);
uint8_t  cpu_get_carry_flag(const Machine* state);
uint8_t  cpu_get_overflow_flag(const Machine* state);
uint8_t  cpu_get_wire(const Machine* state, uint8_t index);

/*  Mode  */
void        cpu_set_mode(Machine* state, MachineMode mode);
MachineMode cpu_get_mode(const Machine* state);

/*  Debug  */
void        cpu_snapshot(const Machine* state,
                             uint16_t* memory_copy,
                             uint16_t* registers_copy,
                             uint16_t* flags);
void        cpu_dump(Machine* state, uint16_t start, uint16_t end);
const char* cpu_op_to_string(ALUOp op);


/* in the ALU bridge section */
int cpu_sys_call(Machine* state, uint8_t id);

/*  Shell front-end  */
int cmd_pico_init(const struct cmd_args *a);
int cmd_pico_evaluate(const struct cmd_args *a);

#endif /* EXT_PICO_PROGRAM_H */
