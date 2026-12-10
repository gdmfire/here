#include "io.h"
#include <stddef.h>

#define MTIME (*(volatile uint64_t *)0x0200bff8UL)
#define MTIMECMP (*(volatile uint64_t *)0x02004000UL)
#define MACHINE_TIMER ((1UL << 63) | 7)
#define U_ECALL 8
#define ILLEGAL_INSTRUCTION 2
#define USER_STATUS (1UL << 7)  /* MPIE=1, MPP=U */
#define QUANTUM 1000

enum { PUT_CHAR, SLEEP, SPAWN, EXIT };
enum { EMPTY, READY, SLEEPING, FINISHED };
enum { WORKER_A, WORKER_B, FAULT, FATAL, TASK_COUNT, IDLE = TASK_COUNT };

struct context {
    uintptr_t x[32];
    uintptr_t status, pc;
};

_Static_assert(sizeof(struct context) == 272, "trap assembly frame size");
_Static_assert(offsetof(struct context, status) == 256, "mstatus offset");
_Static_assert(offsetof(struct context, pc) == 264, "mepc offset");

static struct task {
    struct context context;
    uint64_t wake_time;
    unsigned state, preemptions;
} tasks[TASK_COUNT + 1];

static _Alignas(16) uint8_t user_stack[TASK_COUNT + 1][4096];
static _Alignas(16) uint8_t machine_stack[8192];
static unsigned current, cursor = TASK_COUNT - 1;
static unsigned switches, wakeups, exits, recovered, terminated;

extern void monitor_trap_entry(void);
extern _Noreturn void monitor_enter(struct context *);
extern const char monitor_illegal[], monitor_fatal[];

static uintptr_t service(uintptr_t operation, uintptr_t argument) {
    register uintptr_t a0 asm("a0") = argument;
    register uintptr_t a7 asm("a7") = operation;
    asm volatile ("ecall" : "+r"(a0) : "r"(a7) : "memory");
    return a0;
}

static _Noreturn void task_exit(uintptr_t status) {
    service(EXIT, status);
    __builtin_unreachable();
}

static void work(void) {
    // Register state must survive multiple involuntary task switches.
    uintptr_t iterations = 40000;
    asm volatile ("1: addi %0, %0, -1\n\tbnez %0, 1b" : "+r"(iterations));
}

static void worker_a(void) {
    service(PUT_CHAR, 'A');
    if (service(SPAWN, FAULT) != FAULT)
        task_exit(1);
    work();
    service(SLEEP, 3 * QUANTUM);
    service(PUT_CHAR, 'a');
    task_exit(0);
}

static void worker_b(void) {
    service(PUT_CHAR, 'B');
    work();
    service(PUT_CHAR, 'b');
    task_exit(0);
}

static void fault_task(void) {
    asm volatile (
        ".globl monitor_illegal\n"
        "monitor_illegal: .word 0x300022f3" ::: "t0", "memory");
    service(PUT_CHAR, 'R');
    task_exit(0);
}

static void fatal_task(void) {
    asm volatile (
        ".globl monitor_fatal\n"
        "monitor_fatal: .word 0x300022f3" ::: "t0", "memory");
    task_exit(1);
}

static void idle(void) {
    for (;;)
        asm volatile ("wfi");
}

static void (*const entries[])(void) = {worker_a, worker_b, fault_task, fatal_task, idle};

static void start(unsigned id) {
    struct task *task = &tasks[id];
    task->context.x[2] = (uintptr_t)(user_stack[id] + sizeof(user_stack[id]));
    asm ("mv %0, gp" : "=r"(task->context.x[3]));
    task->context.status = USER_STATUS;
    task->context.pc = (uintptr_t)entries[id];
    task->state = READY;
}

static _Noreturn void fail_monitor(const char *message) {
    printf("\nMONITOR FAIL: %s\n", message);
    PowerOff();
    __builtin_unreachable();
}

static struct context *schedule(void) {
    uint64_t now = MTIME;
    uint64_t deadline = now + QUANTUM;
    int sleeping = 0;
    for (unsigned id = 0; id < TASK_COUNT; ++id) {
        if (tasks[id].state != SLEEPING)
            continue;
        if (tasks[id].wake_time <= now) {
            tasks[id].state = READY;
            ++wakeups;
        } else {
            sleeping = 1;
            if (deadline > tasks[id].wake_time)
                deadline = tasks[id].wake_time;
        }
    }
    for (unsigned offset = 1; offset <= TASK_COUNT; ++offset) {
        unsigned id = (cursor + offset) % TASK_COUNT;
        if (tasks[id].state == READY) {
            if (id != current)
                ++switches;
            current = cursor = id;
            MTIMECMP = deadline;
            return &tasks[id].context;
        }
    }
    if (sleeping) {
        current = IDLE;
        MTIMECMP = deadline;
        return &tasks[IDLE].context;
    }

    if (exits != TASK_COUNT - 1 || wakeups != 1 || recovered != 1 || terminated != 1 ||
        !tasks[WORKER_A].preemptions || !tasks[WORKER_B].preemptions)
        fail_monitor("missing task exit, timer preemption, wakeup or recovery");
    printf("\nMONITOR PASS switches=%d preempt A=%d B=%d wakes=%d exits=%d recovered=%d terminated=%d\n",
           (int)switches, (int)tasks[WORKER_A].preemptions, (int)tasks[WORKER_B].preemptions,
           (int)wakeups, (int)exits, (int)recovered, (int)terminated);
    PowerOff();
    __builtin_unreachable();
}

struct context *monitor_handle_trap(struct context *frame, uintptr_t cause, uintptr_t val) {
    if ((frame->status & (3UL << 11)) != 0)
        fail_monitor("trap did not come from U-mode");

    struct task *task = &tasks[current];
    for (unsigned reg = 0; reg < 32; ++reg)
        task->context.x[reg] = frame->x[reg];
    task->context.status = frame->status;
    task->context.pc = frame->pc;

    if (cause == MACHINE_TIMER) {
        if (current != IDLE)
            ++task->preemptions;
        return schedule();
    }
    if (cause == U_ECALL) {
        task->context.pc += 4;
        uintptr_t argument = frame->x[10];
        switch (frame->x[17]) {
        case PUT_CHAR:
            uart_putc((char)argument);
            task->context.x[10] = 0;
            break;
        case SPAWN:
            task->context.x[10] = UINTPTR_MAX;
            if (argument < TASK_COUNT && tasks[argument].state == EMPTY) {
                start(argument);
                task->context.x[10] = argument;
            }
            break;
        case SLEEP:
            if (argument != 0) {
                uint64_t now = MTIME;
                task->wake_time = argument > UINT64_MAX - now ? UINT64_MAX : now + argument;
                task->state = SLEEPING;
                task->context.x[10] = 0;
                return schedule();
            }
            task->context.x[10] = 0;
            break;
        case EXIT:
            if (argument != 0)
                fail_monitor("user task reported an error");
            task->state = FINISHED;
            ++exits;
            return schedule();
        default:
            task->context.x[10] = UINTPTR_MAX;
        }
        return &task->context;
    }

    printf("\ntrap task=%d mcause=%llx mepc=%llx mtval=%llx\n", (int)current,
           (unsigned long long)cause, (unsigned long long)frame->pc, (unsigned long long)val);
    if (current == FAULT && cause == ILLEGAL_INSTRUCTION &&
        frame->pc == (uintptr_t)monitor_illegal && val == 0x300022f3) {
        task->context.pc += 4;
        ++recovered;
        return &task->context;
    }
    if (current == FATAL && cause == ILLEGAL_INSTRUCTION &&
        frame->pc == (uintptr_t)monitor_fatal && val == 0x300022f3)
        ++terminated;
    task->state = FINISHED;
    return schedule();
}

int main(void) {
    current = IDLE;
    start(WORKER_A);
    start(WORKER_B);
    start(FATAL);
    start(IDLE);

    asm volatile ("csrw mtvec, %0\n\tcsrw mscratch, %1\n\tcsrs mie, %2"
                  :: "r"(monitor_trap_entry), "r"(machine_stack + sizeof(machine_stack)),
                     "r"(1UL << 7) : "memory");
    monitor_enter(schedule());
}
