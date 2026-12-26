// The number conversion this mod puts into the engine against the engine's own (ftol.h):
// the same result, rounding mode and registers for special values and millions of random ones.
#include "../../src/ddraw/ftol.h"
#include <windows.h>
#include <pmmintrin.h>
#include <chrono>
#include <cstdio>
#include <cstring>
using namespace swgbm;
struct Out { uint32_t eax, edx, ecx, ebx, esp; uint16_t control, status; bool operator==(const Out&) const = default; };
static Out Run(const void* f, const uint8_t (&value)[10], uint16_t mode) {
    Out o{}; uint32_t before, after;
    asm volatile("fninit; fldcw %[m]; fldt %[v]; movl $0x1234567, %%ecx; movl %%esp, %[b]; call *%[f]; movl %%esp, %[a]; fnstsw %[s]; fnstcw %[c]; fninit"
                 : "=a"(o.eax), "=d"(o.edx), "=c"(o.ecx), [b] "=m"(before), [a] "=m"(after), [s] "=m"(o.status), [c] "=m"(o.control)
                 : [f] "S"(f), [m] "m"(mode), [v] "m"(value) : "cc", "memory");
    o.esp = after - before;
    o.status &= 0x38FF & ~0x0200;   // place in the stack and what went wrong; C0-C3 are not used after a conversion
    return o;
}
int main() {
    auto* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    memcpy(page, kFtol, sizeof(kFtol)); memcpy(page + 64, kFastFtol, sizeof(kFastFtol));
    long n = 0;
    auto same = [&](long double v, const uint8_t* raw = nullptr) {
        uint8_t b[10]; memcpy(b, raw ? raw : (const uint8_t*)&v, 10);
        for (uint16_t mode : {0x027F, 0x037F, 0x007F, 0x067F, 0x0A7F, 0x0E7F}) {   // precision and rounding
            const Out x = Run(page, b, mode), y = Run(page + 64, b, mode); n++;
            if (x == y) continue;
            printf("FAIL: %.17g, mode %x: %08x%08x and %08x%08x, control %x %x, status %x %x, stack %d %d\n", (double)v, mode, x.edx, x.eax, y.edx, y.eax, x.control, y.control, x.status, y.status, x.esp, y.esp);
            return false;
        }
        return true;
    };
    for (long double v : {0.0L, -0.0L, 0.5L, -0.5L, 0.9999999999L, 1.5L, -1.5L, 2.5L, 2147483647.5L, -2147483648.5L, 4294967296.0L, 9223372036854775807.0L, 9223372036854775808.0L, -9223372036854775808.0L, 1e30L, -1e30L,
                          (long double)__builtin_inf(), -(long double)__builtin_inf(), (long double)__builtin_nan("")}) if (!same(v)) return 1;
    uint64_t r = 88172645463325252ull; auto rnd = [&] { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return r; };
    const auto t = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t < std::chrono::seconds(2)) {
        for (int i = 0; i < 1000; i++) {
            const uint64_t a = rnd(), b = rnd();
            float f; memcpy(&f, &a, 4); uint8_t raw[10]; memcpy(raw, &a, 8); raw[7] |= 0x80;
            const uint16_t e = (uint16_t)((16383 - 4 + b % 72) | (b >> 40 & 0x8000)); memcpy(raw + 8, &e, 2);   // from 1/16 to beyond 64 bits
            if (!same((long double)(int64_t)a / (1ll << (b % 62))) || !same(f) || !same(0, raw)) return 1;
        }
    }
    printf("ok number conversion: %ld values, the same as the engine's own\n", n);
}
