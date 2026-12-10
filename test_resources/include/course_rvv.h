#pragma once

#include <stddef.h>
#include <stdint.h>

// Return the low 32 bits of the signed INT32 dot product.
static inline uint32_t rvv_dot_product_i32(const int32_t *a, const int32_t *b, size_t n) {
    uint32_t sum = 0;
    while (n != 0) {
        size_t vl, vlmax, shift;
        uint32_t part;
        // Initialize the inactive lanes before multiplying with tail-undisturbed
        // policy. Reduce all VLMAX lanes with shifts 1, 2, 4, ... into lane zero.
        asm volatile (
            "li %[vlmax], -1\n\t"
            "vsetvli %[vlmax], %[vlmax], e32, m1, ta, ma\n\t"
            "vmv.v.i v10, 0\n\t"
            "vsetvli %[vl], %[n], e32, m1, tu, ma\n\t"
            "vle32.v v8, (%[a])\n\t"
            "vle32.v v9, (%[b])\n\t"
            "vmul.vv v10, v8, v9\n\t"
            "vsetvli zero, %[vlmax], e32, m1, ta, ma\n\t"
            "li %[shift], 1\n\t"
            "1: bgeu %[shift], %[vlmax], 2f\n\t"
            "vslidedown.vx v11, v10, %[shift]\n\t"
            "vadd.vv v10, v10, v11\n\t"
            "slli %[shift], %[shift], 1\n\t"
            "j 1b\n\t"
            "2: vmv.x.s %[part], v10"
            : [vl] "=&r"(vl), [vlmax] "=&r"(vlmax), [shift] "=&r"(shift),
              [part] "=r"(part)
            : [a] "r"(a), [b] "r"(b), [n] "r"(n)
            : "v8", "v9", "v10", "v11", "memory");
        sum += part;
        a += vl;
        b += vl;
        n -= vl;
    }
    return sum;
}

// Row-major 4x4 matrices. Each result is the low 32 bits of the signed sum.
static inline void rvv_gemm4_i32(
    uint32_t result[4][4], const int32_t a[4][4], const int32_t b[4][4]) {
    for (size_t row = 0; row < 4; ++row) {
        for (size_t col = 0; col < 4;) {
            size_t vl;
            asm volatile (
                "vsetvli %[vl], %[remaining], e32, m1, ta, ma\n\t"
                "vmv.v.i v8, 0\n\t"
                "vle32.v v9, (%[b0])\n\t"
                "vmacc.vx v8, %[a0], v9\n\t"
                "vle32.v v9, (%[b1])\n\t"
                "vmacc.vx v8, %[a1], v9\n\t"
                "vle32.v v9, (%[b2])\n\t"
                "vmacc.vx v8, %[a2], v9\n\t"
                "vle32.v v9, (%[b3])\n\t"
                "vmacc.vx v8, %[a3], v9\n\t"
                "vse32.v v8, (%[out])"
                : [vl] "=&r"(vl)
                : [remaining] "r"(4 - col), [out] "r"(&result[row][col]),
                  [a0] "r"(a[row][0]), [a1] "r"(a[row][1]),
                  [a2] "r"(a[row][2]), [a3] "r"(a[row][3]),
                  [b0] "r"(&b[0][col]), [b1] "r"(&b[1][col]),
                  [b2] "r"(&b[2][col]), [b3] "r"(&b[3][col])
                : "v8", "v9", "memory");
            col += vl;
        }
    }
}
