.text
.align 2
.globl monitor_trap_entry
.globl monitor_enter

# struct context contains all 32 GPRs, mstatus, and mepc (272 bytes).
.altmacro
.macro save_gpr n
    sd x\n, \n*8(sp)
.endm
.macro load_gpr n
    ld x\n, \n*8(sp)
.endm

monitor_trap_entry:
    csrrw sp, mscratch, sp
    addi sp, sp, -272
    save_gpr 0
    save_gpr 1
    .set n,3
    .rept 29
        save_gpr %n
        .set n,n+1
    .endr
    csrr t0, mscratch
    sd t0, 16(sp)
    csrr t0, mstatus
    sd t0, 256(sp)
    csrr t0, mepc
    sd t0, 264(sp)
    mv a0, sp
    csrr a1, mcause
    csrr a2, mtval
    call monitor_handle_trap
    addi t0, sp, 272
    j restore_context

monitor_enter:
    csrr t0, mscratch
restore_context:
    csrw mscratch, t0
    mv sp, a0
    ld t0, 256(sp)
    ld t1, 264(sp)
    csrw mstatus, t0
    csrw mepc, t1
    load_gpr 1
    .set n,3
    .rept 29
        load_gpr %n
        .set n,n+1
    .endr
    ld sp, 16(sp)
    mret
