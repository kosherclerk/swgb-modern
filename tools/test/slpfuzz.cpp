// Sprite reader safety: decodes valid sprites, then millions of damaged ones,
// under AddressSanitizer. Any read or write outside the data ends the test.
#include "../../src/ddraw/slp.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
using namespace swgbm;
int main(int argc, char** argv) {
    double seconds = argc > 1 ? atof(argv[1]) : 10;
    unsigned r = argc > 2 ? strtoul(argv[2], nullptr, 10) : 1; printf("ok so far, seed %u\n", r); fflush(stdout); auto rnd = [&](unsigned n) { r = r * 1664525u + 1013904223u; return (r >> 8) % n; };
    auto t0 = std::chrono::steady_clock::now(); long n = 0;
    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds) {
        std::vector<SlpFrame> f(1 + rnd(2));
        for (auto& x : f) { x.w = 1 + rnd(90); x.h = 1 + rnd(20); x.hx = x.hy = 0; x.px.resize((size_t)x.w * x.h); for (auto& p : x.px) p = rnd(4) ? (int16_t)rnd(256) : -1; }
        std::string good = SlpEncode(f);
        std::vector<SlpFrame> back;
        if (!SlpDecode((const uint8_t*)good.data(), good.size(), back) || back.size() != f.size() || back[0].px != f[0].px) { printf("FAIL: a valid sprite does not survive encode + decode\n"); return 1; }
        for (int k = 0; k < 40; k++, n++) {
            std::string bad = good; if (rnd(3) == 0) bad.resize(rnd((unsigned)bad.size()) + 1);
            for (unsigned i = 1 + rnd(4); i--;) { size_t at = rnd(2) ? rnd((unsigned)std::min<size_t>(bad.size(), 96)) : rnd((unsigned)bad.size()); bad[at] = (char)(rnd(3) ? rnd(256) : 255); }
            std::unique_ptr<uint8_t[]> exact(new uint8_t[bad.size()]); memcpy(exact.get(), bad.data(), bad.size());   // exact size: one byte too far is caught
            std::vector<SlpFrame> o;
            if (SlpDecode(exact.get(), bad.size(), o)) for (auto& x : o) for (int16_t p : x.px) if (p < -1 || p > 255) { printf("FAIL: color %d is not in the palette\n", p); return 1; }
        }
    }
    printf("ok sprite reader: %ld damaged sprites, no access outside the data\n", n);
}
