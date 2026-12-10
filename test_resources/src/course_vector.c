#include "course_rvv.h"
#include "io.h"
#include "rvv_test.h"

static uint32_t reference_dot(const int32_t *a, const int32_t *b, size_t n) {
    uint32_t result = 0;
    for (size_t i = 0; i < n; ++i)
        result += (uint32_t)a[i] * (uint32_t)b[i];
    return result;
}

static int verify_dots(void) {
    enum { LENGTH = 37 };
    int32_t a[LENGTH], b[LENGTH];
    if (rvv_dot_product_i32(NULL, NULL, 0) != 0) {
        print_str("dot FAIL n=0\n");
        return 0;
    }
    for (int set = 0; set < 2; ++set) {
        for (int i = 0; i < LENGTH; ++i) {
            a[i] = set == 0 ? i - 18 : (i % 2 == 0 ? INT32_MIN : INT32_MAX);
            b[i] = (i * 7 % 17) - 8;
        }
        for (int n = 1; n <= LENGTH; ++n) {
            uint32_t actual = rvv_dot_product_i32(a, b, (size_t)n);
            uint32_t expected = reference_dot(a, b, (size_t)n);
            if (actual != expected) {
                printf("dot FAIL set=%d n=%d actual=%08x expected=%08x\n",
                       set, n, actual, expected);
                return 0;
            }
        }
    }
    print_str("RVV DOT PASS (75 cases)\n");
    return 1;
}

static int verify_gemm(int test, const int32_t a[4][4], const int32_t b[4][4]) {
    uint32_t actual[4][4];
    rvv_gemm4_i32(actual, a, b);
    for (size_t row = 0; row < 4; ++row) {
        for (size_t col = 0; col < 4; ++col) {
            uint32_t expected = 0;
            for (size_t k = 0; k < 4; ++k)
                expected += (uint32_t)a[row][k] * (uint32_t)b[k][col];
            if (actual[row][col] != expected) {
                printf("gemm FAIL test=%d row=%d col=%d actual=%08x expected=%08x\n",
                       test, (int)row, (int)col, actual[row][col], expected);
                return 0;
            }
        }
    }
    return 1;
}

int main(void) {
    static const int32_t a[4][4] = {
        {4, -3, 10, 0}, {2, 1, -7, -2}, {0, 3, 2, 1}, {-8, 2, 1, 9},
    };
    static const int32_t b[4][4] = {
        {1, -5, 9, 2}, {0, 0, 0, 0}, {-1, 2, 1, 5}, {6, 0, 3, -2},
    };
    static const int32_t identity[4][4] = {
        {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1},
    };
    static const int32_t wide[4][4] = {
        {INT32_MIN, 0, INT32_MAX, -17}, {INT32_MAX, -1, 0, 9},
        {-2, INT32_MIN, 19, 4}, {7, -3, INT32_MIN, INT32_MAX},
    };
    rvv_enable();
    if (verify_dots() &&
        verify_gemm(1, a, b) && verify_gemm(2, b, a) &&
        verify_gemm(3, a, identity) && verify_gemm(4, wide, wide)) {
        print_str("RVV GEMM PASS (4 matrices, 64 entries)\n");
        print_str("COURSE RVV PASS\n");
    } else {
        print_str("COURSE RVV FAIL\n");
    }
    PowerOff();
}
