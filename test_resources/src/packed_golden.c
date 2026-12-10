#include "custom_ops.h"
#include "io.h"

static uintptr_t reference(uintptr_t a, uintptr_t b, int subtract) {
    uintptr_t result = 0;
    for (unsigned shift = 0; shift < 8 * sizeof(result); shift += 8) {
        int x = (a >> shift) & 255;
        int y = (b >> shift) & 255;
        int lane = (x + (subtract ? 256 - y : y)) % 256;
        result |= (uintptr_t)lane << shift;
    }
    return result;
}

static uintptr_t random_word(uint64_t *state) {
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return (uintptr_t)*state;
}

static int check(const char *op, int index, uintptr_t a, uintptr_t b,
                 uintptr_t actual, uintptr_t expected) {
    if (actual == expected)
        return 0;
    printf("%s FAIL case %d a=%llx b=%llx actual=%llx expected=%llx\n",
           op, index, (unsigned long long)a, (unsigned long long)b,
           (unsigned long long)actual, (unsigned long long)expected);
    return 1;
}

static int check_pair(int index, uintptr_t a, uintptr_t b) {
    int errors = check("padd8", index, a, b, padd8(a, b), reference(a, b, 0));
    return errors + check("psub8", index, a, b, psub8(a, b), reference(a, b, 1));
}

int main(void) {
    static const uintptr_t cases[][2] = {
        {0, 0}, {UINTPTR_MAX, UINTPTR_MAX}, {0, UINTPTR_MAX},
        {0x01020304, 0x05060708}, {0xff01fe02, 0x01ff02fe},
        {0x0100, 1}, {0x01ff, 1},
        {(uintptr_t)0xff80ff0100ff0000ULL, (uintptr_t)0x01810100ff010001ULL},
    };
    enum { RANDOM_CASES = 512 };
    const int boundary_cases = sizeof(cases) / sizeof(cases[0]);
    int errors = 0;
    for (int i = 0; i < boundary_cases; ++i)
        errors += check_pair(i, cases[i][0], cases[i][1]);
    uint64_t state = 0x6a09e667f3bcc909ULL;
    for (int i = 0; i < RANDOM_CASES; ++i) {
        uintptr_t a = random_word(&state);
        uintptr_t b = random_word(&state);
        errors += check_pair(boundary_cases + i, a, b);
    }
    if (errors == 0)
        printf("PACKED GOLDEN PASS (%d comparisons)\n", 2 * (boundary_cases + RANDOM_CASES));
    else
        printf("PACKED GOLDEN FAIL (%d mismatches)\n", errors);
    PowerOff();
}
