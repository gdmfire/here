#pragma once

#include <stdint.h>

// uintptr_t covers every byte lane: four on RV32, eight on RV64.
static inline uintptr_t padd8(uintptr_t a, uintptr_t b) {
    uintptr_t result;
    asm volatile (".insn r 0x0b, 1, 0, %0, %1, %2"
                  : "=r"(result) : "r"(a), "r"(b));
    return result;
}

static inline uintptr_t psub8(uintptr_t a, uintptr_t b) {
    uintptr_t result;
    asm volatile (".insn r 0x0b, 2, 0, %0, %1, %2"
                  : "=r"(result) : "r"(a), "r"(b));
    return result;
}
