// The calculations this mod puts into the engine for large battles against the engine's own
// (largebattle.h): the same result for special values and millions of random ones. Both must
// agree in every bit, or network games with players without the mod would go out of sync.
#include "../../src/ddraw/largebattle.h"
#include <windows.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <vector>
using namespace swgbm::LargeBattle;

static uint64_t g_r = 88172645463325252ull;
static uint64_t Rnd() { g_r ^= g_r << 13; g_r ^= g_r >> 7; g_r ^= g_r << 17; return g_r; }

// The engine's 0x4B0CA0, with the number of kinds as a full number, as Expanding Fronts has it.
static uint8_t* EngineGround(uint8_t* page, const float* zero, const uint8_t* kind, const int* number) {
    const uint8_t code[] = {0x8B, 0x54, 0x24, 0x04, 0x56, 0x33, 0xF6, 0x33, 0xC9, 0xD9, 0x02, 0xD8, 0x1D, 0, 0, 0, 0, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x0A,
                            0x33, 0xC0, 0x8A, 0x81, 0, 0, 0, 0, 0x0B, 0xF0, 0x41, 0x83, 0xC2, 0x04, 0x3B, 0x0D, 0, 0, 0, 0, 0x7C, 0xDB, 0x8B, 0xC6, 0x5E, 0xC2, 0x04, 0x00};
    memcpy(page, code, sizeof(code)); memcpy(page + 13, &zero, 4); memcpy(page + 28, &kind, 4); memcpy(page + 40, &number, 4);
    return page;
}

static bool GroundTest(uint8_t* page) {
    static const float zero = 0;
    static uint8_t kind[256];
    static float speed[256];
    static int number;
    const auto engine = (uint32_t(__stdcall*)(const float*))EngineGround(page, &zero, kind, &number);
    const uint32_t special[] = {0, 0x80000000, 1, 0x80000001, 0x007FFFFF, 0x7F7FFFFF, 0x7F800000, 0x7F800001, 0x7FC00000, 0x7FFFFFFF, 0xFF800000, 0xFFC00000, 0xFFFFFFFF, 0x3F800000, 0xBF800000};
    long n = 0;
    long long old = 0, now = 0;
    LARGE_INTEGER a, b, c, f;
    QueryPerformanceFrequency(&f);
    for (int round = 0; round < 200000; round++) {
        number = 1 + Rnd() % 255;
        const int mostly = Rnd() % 4;                    // few places, many, or none
        for (int i = 0; i < 256; i++) {
            const uint64_t r = Rnd();
            uint32_t v = r % 8 == 0 ? special[r >> 8 & 0xFF] : (uint32_t)(r >> 32);
            if ((r >> 8 & 0xFF) >= 15 && r % 8 == 0) v = 0;
            if (r >> 16 & mostly) v = 0;
            memcpy(&speed[i], &v, 4);
            kind[i] = (uint8_t)(1 << (r >> 24 & 7));
        }
        QueryPerformanceCounter(&a);
        const uint32_t x = engine(speed);
        QueryPerformanceCounter(&b);
        const uint32_t y = Ground(speed, kind, number);
        QueryPerformanceCounter(&c);
        old += b.QuadPart - a.QuadPart; now += c.QuadPart - b.QuadPart; n++;
        if (x != y) { printf("FAIL: ground %d kinds: %x, the engine says %x\n", number, y, x); return false; }
    }
    printf("ok kinds of ground: %ld lists, the same as the engine; %.0f ns instead of %.0f\n", n, now * 1e9 / f.QuadPart / n, old * 1e9 / f.QuadPart / n);
    return true;
}

// Both pieces of code run in a frame like the engine's: ebp - 490h ... ebp + 30h, esi: the search.
struct Way { int32_t frame[0x500 / 4]; int32_t edi; bool operator==(const Way&) const = default; };
static int32_t* At(Way& w, int offset) { return &w.frame[(0x4A0 + offset) / 4]; }
static void Run(const void* code, Way& w, const void* search) {
    asm volatile("pushal; movl %[w], %%ebp; call *%%eax; popal" : : "a"(code), "S"(search), [w] "d"(At(w, 0)) : "cc", "memory");
    w.edi = *(int32_t*)((uint8_t*)search + 4);            // kept by the code below
}

static bool WayTest(uint8_t* page) {
    static int32_t table[256];
    static std::vector<int32_t> search(0xFE18 / 4 + 65536);
    const uint32_t address = (uint32_t)(uintptr_t)table;
    uint8_t *old = page, *now = page + 512;
    for (int i = 0, k = 0; i < 208; i++) old[i] = kDistances[i] >= 0 ? (uint8_t)kDistances[i] : (uint8_t)(address >> 8 * (k++ & 3));
    uint8_t fast[208];
    MakeDistances(fast, address);
    memcpy(now, fast, 208);
    for (uint8_t* p : {old, now}) { const uint8_t end[] = {0x89, 0x7E, 0x04, 0xC3}; memcpy(p + 208, end, 4); }   // mov [esi+4],edi; ret
    static const int step[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}};
    for (int32_t& v : table) v = (int32_t)(Rnd() & 0xFFFF);
    for (int32_t& v : search) v = (int32_t)Rnd();
    // what the engine has there before the loop: the distance from the tile to the goal
    auto far_ = [&](int x, int y, int gx, int gy) { const int a = abs(gx - x), b = abs(gy - y); return table[std::min(a, b) & 255] + abs(a - b) * 16; };
    long n = 0;
    for (long round = 0; round < 3000000; round++) {
        Way a, b;
        if (round % 1000 == 0) for (int32_t& v : a.frame) v = (int32_t)Rnd(); else memset(a.frame, 0x5A, sizeof(a.frame));
        const int size = round & 1 ? 255 : 480, x = Rnd() % size, y = Rnd() % size, gx = Rnd() % size, gy = Rnd() % size, *d = step[Rnd() & 7];
        *At(a, -0x3C) = x; *At(a, -0x38) = y; *At(a, -8) = x + d[0]; *At(a, -4) = y + d[1]; *At(a, 0x10) = gx; *At(a, 0x14) = gy;
        *At(a, -0x5C) = Rnd() & 0xFFFF; *At(a, -0x88) = far_(x, y, gx, gy);
        b = a;
        Run(old, a, search.data()); Run(now, b, search.data()); n++;
        if (!memcmp(&a, &b, sizeof(a))) continue;
        printf("FAIL: way from %d,%d over %d,%d to %d,%d: %d %d %d, the engine says %d %d %d\n", x, y, x + d[0], y + d[1], gx, gy, *At(b, -0x74), *At(b, -0x84), *At(b, -0x90), *At(a, -0x74), *At(a, -0x84), *At(a, -0x90));
        return false;
    }
    // time without the call around it; a new way each time, or the processor learns the old one's jumps by heart
    double ns[3];
    uint8_t* none = page + 1024;
    none[0] = 0xC3;
    std::vector<Way> w(4096);
    for (int k = 0; k < 3; k++) {
        double sum = 0;
        for (int i = 0; i < 60; i++) {
            for (Way& a : w) { const int x = Rnd() % 255, y = Rnd() % 255, *d = step[Rnd() & 7]; *At(a, -0x5C) = Rnd() & 0xFF;
                *At(a, -0x3C) = x; *At(a, -0x38) = y; *At(a, -8) = x + d[0]; *At(a, -4) = y + d[1]; *At(a, 0x10) = Rnd() % 255; *At(a, 0x14) = Rnd() % 255; }
            const auto t = std::chrono::steady_clock::now();
            for (Way& a : w) Run(k == 0 ? old : k == 1 ? now : none, a, search.data());
            sum += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count();
        }
        ns[k] = sum / 60 / w.size();
    }
    printf("ok distances on the way: %ld steps, the same as the engine; %.1f ns instead of %.1f\n", n, ns[1] - ns[2], ns[0] - ns[2]);
    return true;
}

// Cliffs between units: the engine's own functions, from the program itself. It is only mapped
// here, not started. Where it isn't at its own address, those in the two functions are changed.
struct Thing { const uint8_t* type; };
static bool LineTest(const char* program) {
    HMODULE exe = LoadLibraryExA(program, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!exe) { printf("ok cliffs between units: left out, there is no %s here\n", program); return true; }
    const uint8_t start[] = {0x83, 0xEC, 0x44, 0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x4C, 0xD9, 0x46, 0x50};
    const uint8_t* base = (const uint8_t*)exe; const uint8_t* line = nullptr;
    const DWORD size = ((const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    for (DWORD i = 0x1000; i + 0x400 < size && !line; i++) if (!memcmp(base + i, start, sizeof(start))) line = base + i;
    const uint8_t* check = line ? line - 0x140 : nullptr;
    if (!line || !SameLine(line) || !SameCheck(check)) { printf("FAIL: cliffs: %s at %p, line %p\n", program, base, line); return false; }
    for (const uint8_t* f : {line, check}) for (const int16_t* at = f == line ? kLineAddresses : kCheckAddresses; *at != 0x7FFF; at++) {
        uint32_t v = Field<uint32_t>(f, *at);
        if (f[*at - 1] == 0xE8 || v - (uint32_t)(uintptr_t)base < size) continue;       // a call counts from its own place
        v += (uint32_t)(uintptr_t)base - 0x400000;
        DWORD was;
        VirtualProtect((void*)(f + *at), 4, PAGE_EXECUTE_READWRITE, &was);
        memcpy((void*)(f + *at), &v, 4);
    }
    // a map with things on its tiles, some of them cliffs
    constexpr int W = 240, H = 200;
    static uint8_t tiles[H][W][32], map[0xBF20], world[0x100], owner[0x100], types[2][0x40], cliffs[25][0x60], other[0x60];
    static const uint8_t *rows[H], *list[H * W][4], *table[0x100];
    auto put = [](uint8_t* p, auto v) { memcpy(p, &v, sizeof(v)); };
    put(types[0] + 0x1E, (int16_t)4); put(types[1] + 0x1E, (int16_t)0x16);
    put(other + 0x14, types[0]);
    for (int i = 0; i < 25; i++) { put(cliffs[i] + 0x14, types[1]); cliffs[i][0x45] = (uint8_t)i; }
    put(map + 8, W); put(map + 0xC, H); put(map + 0xBF18, rows); put(world + 0x34, map); put(owner + 0x8C, world);
    table[0x3E8 / 4] = check;
    static uint8_t a[0x60], b[0x60];
    put(a, table); put(a + 0x18, owner);
    const auto engine = (int(__thiscall*)(const void*, const void*))line;
    long n = 0, yes = 0, cliffy = 0;
    double old = 0, now = 0;
    for (int part = 0; part < 6; part++) {                 // from no cliffs at all to very many
        const int among = part == 0 ? 0 : part == 5 ? 3 : 400 >> part;
        for (int y = 0; y < H; y++) {
            rows[y] = tiles[y][0];
            for (int x = 0; x < W; x++) {
                const uint8_t** l = list[y * W + x];
                const int things = Rnd() % 3 ? 0 : Rnd() % 5;
                for (int i = 0; i < things; i++) l[i] = other;
                if (things && among && Rnd() % among == 0) { l[Rnd() % things] = cliffs[Rnd() % 25]; cliffy++; }
                tiles[y][x][0xD] = (uint8_t)things; put(&tiles[y][x][0x14], l);
            }
        }
        struct Pair { Place from, to; };
        static std::vector<Pair> pairs(100000);
        static std::vector<int8_t> said(100000);
        for (const uint32_t precision : {(uint32_t)_PC_53, (uint32_t)_PC_24, (uint32_t)_PC_64}) {
            for (Pair& p : pairs) {
                const int r = Rnd() % 32, far_ = Rnd() % 4 ? 12 : 200;
                auto one = [&](int most) { return (float)(Rnd() % (most * 4096)) / 4096; };
                p.from = {one(W), one(H), (float)(Rnd() % 8)};
                p.to = {p.from.x + one(far_) - far_ / 2, p.from.y + one(far_) - far_ / 2, r % 8 ? p.from.z + Rnd() % 2 : (float)(Rnd() % 8)};      // also over the edge of the map
                if (r == 9) p.to.x = p.from.x;
                if (r == 10) p.to.y = p.from.y;
                if (r == 11) p.to = p.from;
                if (r == 12) p.to.y = p.from.y + (p.to.x - p.from.x);
                if (r == 13) { p.to.x = floorf(p.to.x) + .5f; p.to.y = floorf(p.to.y) + .5f; p.from.x = floorf(p.from.x) + .5f; p.from.y = floorf(p.from.y) + .5f; }
            }
            _controlfp(precision, _MCW_PC);
            auto t = std::chrono::steady_clock::now();
            for (size_t i = 0; i < pairs.size(); i++) { put(a + 0x48, pairs[i].from); put(b + 0x48, pairs[i].to); said[i] = (int8_t)engine(a, b); }
            old += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count();
            t = std::chrono::steady_clock::now();
            size_t bad = pairs.size();
            for (size_t i = 0; i < pairs.size(); i++) {
                put(a + 0x48, pairs[i].from); put(b + 0x48, pairs[i].to);
                const int x = Higher(a, b, (CliffCheck)check);
                if (x != said[i] && bad == pairs.size()) bad = i;
                yes += x; n++;
            }
            now += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count();
            _controlfp(_PC_53, _MCW_PC);
            if (bad == pairs.size()) continue;
            const Pair& p = pairs[bad];
            printf("FAIL: cliffs: from %f,%f,%f to %f,%f,%f the engine says %d\n", p.from.x, p.from.y, p.from.z, p.to.x, p.to.y, p.to.z, said[bad]);
            return false;
        }
    }
    printf("ok cliffs between units: %ld pairs (%ld yes, %ld tiles with cliffs), the same as the engine; %.0f ns instead of %.0f\n", n, yes, cliffy, now / n, old / n);
    return true;
}

int main(int argc, char** argv) {
    auto* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    return GroundTest(page) && WayTest(page + 2048) && LineTest(argc > 1 ? argv[1] : "../Game/battlegrounds_x1.exe") ? 0 : 1;
}
