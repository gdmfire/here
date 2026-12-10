#include "custom_ops.h"
#include "io.h"

int main(void) {
    uintptr_t add = padd8(0x01020304, 0x05060708);
    uintptr_t sub = psub8(0x08070605, 0x04030201);
    if (add == 0x06080a0c && sub == 0x04040404) {
        print_str("PACKED DECODE PASS\n");
    } else {
        print_str("PACKED DECODE FAIL\n");
    }
    PowerOff();
}
