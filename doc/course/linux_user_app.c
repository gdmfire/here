#include <stddef.h>

static long linux_write(const char *data, size_t length) {
    register long a0 asm("a0") = 1;  // stdout
    register const char *a1 asm("a1") = data;
    register size_t a2 asm("a2") = length;
    register long a7 asm("a7") = 64; // Linux write
    asm volatile ("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory");
    return a0;
}

static _Noreturn void linux_exit(long status) {
    register long a0 asm("a0") = status;
    register long a7 asm("a7") = 93;
    asm volatile ("ecall" :: "r"(a0), "r"(a7) : "memory");
    __builtin_unreachable();
}

_Noreturn void _start(void) {
    static const char message[] = "Hello RISC-V Linux User Space!\n";
    size_t offset = 0;
    while (offset < sizeof(message) - 1) {
        long written = linux_write(message + offset, sizeof(message) - 1 - offset);
        if (written <= 0)
            linux_exit(1);
        offset += (size_t)written;
    }
    linux_exit(0);
}
