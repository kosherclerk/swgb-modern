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
        static Cliffs cliffs;
        cliffs.Find(map, part);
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
                const int x = Higher(a, b, (CliffCheck)check, cliffs);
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

// The rest is compared with functions from the program as well. They have no parts that search for
// them here: their addresses are those of The Clone Campaigns' battlegrounds_x1.exe.
static uint8_t* g_exe = nullptr;
static uint8_t* Engine(uint32_t address) { return g_exe + (address - 0x400000); }
static void PutBytes(uint8_t* p, const auto& v) { memcpy(p, &v, sizeof(v)); }
// Where the program isn't at its own address: changes the addresses of data in a function.
static void Move(uint32_t from, uint32_t to) {
    DWORD was;
    VirtualProtect(Engine(from), to - from, PAGE_EXECUTE_READWRITE, &was);
    if (g_exe == (uint8_t*)0x400000) return;                               // nothing to move, but ShadeTest writes there
    for (uint32_t a = from; a + 4 <= to; a++) {
        const uint32_t v = Field<uint32_t>(Engine(a), 0);
        if (v < 0x654000 || v >= 0x7C0000 || v == 0x6A2024) continue;     // 0x6A2024: parts of two instructions at 0x591617
        PutBytes(Engine(a), (uint32_t)(uintptr_t)Engine(v));
        a += 3;
    }
}
static double Now() { return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static constexpr uint32_t kPrecisions[] = {_PC_64, _PC_53, _PC_24};     // the game uses the first one
static const float kOdd[] = {NAN, INFINITY, -INFINITY, -0.0f, 0.0f, FLT_MIN / 4, 1.0f, 0.99999994f};
static float Quarter(int most) { return (float)(Rnd() % (most * 4)) / 4; }           // often exactly at the limit
static float Any(int most) { return (float)(Rnd() % ((uint64_t)most * 65536)) / 65536; }

static long double __thiscall OwnReach(const void* thing) { return Field<float>(thing, 0x5C) * 1.1L; }
static bool ThreatTest() {
    if (!SameThreats(Engine(0x591580)) || !SameLookup(Engine(0x413850), Engine(0x623DB0)) || !SameReach(Engine(0x446090))) { printf("FAIL: enemies in reach: the engine's code is another one\n"); return false; }
    Move(0x591580, 0x5916FE); Move(0x551C60, 0x551D01);
    constexpr int N = 900;
    static uint8_t computer[0x400], between[0x100], player[0x100], world[0x100], relation[256], things[N][0x60], types[40][0x150], entries[N][0x2C];
    static const uint8_t *list[N], *below[N];
    static const void *usual[0x100], *own[0x100], *playerTable[0x10];
    usual[0x194 / 4] = Engine(0x446090); own[0x194 / 4] = (void*)&OwnReach; playerTable[0x20 / 4] = Engine(0x4C0410);
    PutBytes(computer + 0x100, (void*)between); PutBytes(between + 0xF0, (void*)player); PutBytes(player, (void*)playerTable); PutBytes(player + 0x8C, (void*)world); PutBytes(player + 0xE0, (void*)relation);
    PutBytes(computer + 0x34C, (void*)entries); PutBytes(world + 0xAC, (void*)list); PutBytes(world + 0xB8, (void*)below);
    const auto engine = (void(__thiscall*)(const void*, float, float, float, Ids*))Engine(0x591580);
    static int32_t a[N], b[N];
    long n = 0, found = 0, asked = 0;
    double old = 0, now = 0;
    for (int round = 0; round < 3000; round++) {
        const int known = round % 50 == 0 ? 0 : 1 + Rnd() % (N - 1);
        PutBytes(computer + 0x348, known); PutBytes(player + 0xA0, (int)(Rnd() % 10)); PutBytes(world + 0x48, (int16_t)(8 + Rnd() % 3));
        PutBytes(world + 0xB4, (int)(N - Rnd() % 20)); PutBytes(world + 0xC0, (int)(N - Rnd() % 20));
        for (uint8_t& v : relation) v = Rnd() % 4 ? 3 : (uint8_t)(Rnd() % 4);
        for (auto& t : types) { PutBytes(t + 0x3C, Quarter(3)); PutBytes(t + 0x40, Quarter(3)); PutBytes(t + 0x144, Rnd() % 30 ? Quarter(14) : kOdd[Rnd() % 8]); }
        for (int i = 0; i < N; i++) {
            uint8_t* t = things[i];
            PutBytes(t, (void*)(Rnd() % 10 ? usual : own)); PutBytes(t + 0x10, (int)(Rnd() % 20 ? i : Rnd() % N)); PutBytes(t + 0x14, (void*)types[Rnd() % 40]);
            PutBytes(t + 0x3C, Rnd() % 8 ? Any(200) : kOdd[Rnd() % 8]); PutBytes(t + 0x48, Rnd() % 200 ? (Rnd() % 2 ? Quarter(60) : Any(240)) : kOdd[Rnd() % 8]); PutBytes(t + 0x4C, Rnd() % 200 ? (Rnd() % 2 ? Quarter(60) : Any(240)) : kOdd[Rnd() % 8]);
            t[0x58] = Rnd() % 6 ? 2 : (uint8_t)(Rnd() % 8); PutBytes(t + 0x5C, Quarter(12));
            list[i] = Rnd() % 30 ? t : nullptr; below[i] = Rnd() % 30 ? things[Rnd() % N] : nullptr;
            const int id = Rnd() % 12 ? (int)(Rnd() % N) : (int)(Rnd() % (2 * N + 40)) - N - 20;
            PutBytes(entries[i], id); entries[i][0xB] = (uint8_t)(Rnd() % 50 ? Rnd() % 11 : Rnd());
        }
        _controlfp(kPrecisions[round % 3], _MCW_PC);
        for (int k = 0; k < 20; k++) {
            const float x = Quarter(60), y = Quarter(60);
            Ids o{a, -1, 7, N}, m{b, -1, 7, N};
            double t = Now();
            engine(computer, x, 1234, y, &o);
            old += Now() - t; t = Now();
            const bool all = Threats(computer, x, y, &m, (Gap)Engine(0x551C60), Engine(0x446090));
            now += Now() - t;
            n++; asked += known; found += o.count;
            if (!all || o.count != m.count || memcmp(a, b, (size_t)o.count * 4)) { _controlfp(_PC_53, _MCW_PC); printf("FAIL: enemies in reach: round %d: %d, the engine says %d\n", round, m.count, o.count); return false; }
            if (o.count) { Ids few{b, 0, 7, o.count - 1}; if (Threats(computer, x, y, &few, (Gap)Engine(0x551C60), Engine(0x446090)) || few.count > few.room) { printf("FAIL: enemies in reach: more than there is room for\n"); return false; } }
        }
        _controlfp(_PC_53, _MCW_PC);
    }
    printf("ok enemies in reach: %ld times, %ld enemies looked at, %ld in reach, the same as the engine; %.1f ns for each instead of %.1f\n", n, asked, found, now / asked, old / asked);
    return true;
}

static uint32_t g_touched;
static bool __thiscall TouchA(const void*, const void* item) { g_touched = g_touched * 31 + Field<int>(item, 0x18); return Field<uint8_t>(item, 0x1B) & 1; }
static bool __thiscall TouchB(const void*, const void* item) { g_touched = g_touched * 37 + Field<int>(item, 0x18); return Field<uint8_t>(item, 0x1B) & 2; }
static int __thiscall SameGroup(const void* owner, int group) { return Field<int>(owner, 4) == group; }
static bool SquareTest() {
    if (!SameCandidates(Engine(0x4B22B0))) { printf("FAIL: things in the way: the engine's code is another one\n"); return false; }
    Move(0x4B22B0, 0x4B24DE);
    constexpr int N = 400;
    static uint8_t space[0x210], items[N][0x40], owners[8][8], squares[4][12];
    static const uint8_t* list[4][64];
    static const void *table[0x40], *ownerTable[0xE0];
    table[0x94 / 4] = (void*)&TouchA; table[0x98 / 4] = (void*)&TouchB; ownerTable[0x354 / 4] = (void*)&SameGroup;
    PutBytes(space, (void*)table); PutBytes(space + 0x94, (void*)squares);
    for (int i = 0; i < 8; i++) { PutBytes(owners[i], (void*)ownerTable); PutBytes(owners[i] + 4, i % 4); }
    const auto engine = (bool(__thiscall*)(const void*, int, int, int*, const void**, int, const int32_t*, int))Engine(0x4B22B0);
    auto* const way = (Bounds*)Engine(0x6AD988);
    long n = 0, looked = 0, found = 0;
    double old = 0, now = 0;
    for (int round = 0; round < 60000; round++) {
        if (round % 50 == 0) {
            for (auto& i : items) {
                for (uint8_t& v : i) v = (uint8_t)Rnd();
                i[4] = (uint8_t)(Rnd() % 7); i[6] = (uint8_t)(Rnd() % 6 ? i[6] | 1 : i[6]); PutBytes(i + 8, (void*)(Rnd() % 3 ? owners[Rnd() % 8] : nullptr));
                i[0x18] = (uint8_t)(Rnd() % 60); i[0x19] = i[0x1A] = 0;
                for (int k = 0; k < 4; k++) i[0x1C + k] = (uint8_t)(Rnd() % 8);
                for (int k = 0; k < 8; k++) PutBytes(i + 0x20 + 4 * k, Rnd() % 100 ? Quarter(12) : kOdd[Rnd() % 8]);
            }
            for (int q = 0; q < 4; q++) { PutBytes(squares[q], (void*)list[q]); PutBytes(squares[q] + 4, (int)(Rnd() % 65)); for (auto& i : list[q]) i = items[Rnd() % N]; }
        }
        space[0x1ED] = Rnd() % 2; space[0x1EE] = Rnd() % 2; space[0x1D4] = Rnd() % 2; PutBytes(space + 0x1F0, Rnd() % 2 ? Quarter(2) : Any(2)); PutBytes(space + 0x200, (int)(Rnd() % 5) - 2);
        static int32_t only[8], without[8];
        for (int32_t& v : only) v = Field<int>(items[Rnd() % N], 0x18);
        for (int32_t& v : without) v = Field<int>(items[Rnd() % N], 0x18);
        PutBytes(space + 0x1D8, (int)(Rnd() % 9)); PutBytes(space + 0x1DC, (void*)without);
        const float x = Quarter(12), y = Quarter(12);
        *way = {x + Quarter(4), x, y + Quarter(4), y};
        if (Rnd() % 100 == 0) ((float*)way)[Rnd() % 4] = kOdd[Rnd() % 8];
        const int most = Rnd() % 4 ? 64 : Rnd() % 6, had = Rnd() % 3, square = Rnd() % 4, onlyCount = Rnd() % 9;
        const void *a[70] = {}, *b[70] = {};
        int na = had, nb = had;
        _controlfp(kPrecisions[round % 3], _MCW_PC);
        g_touched = 0;
        double t = Now();
        const bool ra = engine(space, square, 5, &na, a, most, only, onlyCount);
        old += Now() - t;
        const uint32_t touched = g_touched;
        g_touched = 0; t = Now();
        const bool rb = Candidates(space, square, *way, b, &nb, most, only, onlyCount);
        now += Now() - t;
        _controlfp(_PC_53, _MCW_PC);
        n++; looked += Field<int>(squares[square], 4); found += na - had;
        if (ra != rb || na != nb || touched != g_touched || memcmp(a, b, sizeof(a))) { printf("FAIL: things in the way: round %d: %d, the engine says %d\n", round, nb, na); return false; }
    }
    printf("ok things in the way: %ld squares with %ld things, %ld found, the same as the engine; %.1f ns for each instead of %.1f\n", n, looked, found, now / looked, old / looked);
    return true;
}

static bool OutlineTest() {
    if (!SameOutline(Engine(0x4A76E0))) { printf("FAIL: outlines: the engine's code is another one\n"); return false; }
    Move(0x4A76E0, 0x4A7BBE);
    static Point engineScratch[512], scratch[512], pa[256], pb[256];
    PutBytes(Engine(0x6AD980), (void*)engineScratch); PutBytes(Engine(0x6AD984), 512);
    const auto engine = (void(__thiscall*)(Outline*, const Point*, int))Engine(0x4A76E0);
    long n = 0, corners = 0;
    double old = 0, now = 0;
    for (int round = 0; round < 400000; round++) {
        Outline a{0, pa, 256}, b{0, pb, 256};
        const int how = Rnd() % 5;
        for (int part = 1 + Rnd() % 6; part--;) {
            Point given[12];
            const int count = part % 3 ? 4 : 1 + Rnd() % 12;
            const float x = Quarter(20), y = Quarter(20), w = Quarter(3) + .25f, h = Quarter(3) + .25f;
            for (int i = 0; i < count; i++) switch (how) {
                case 0: given[i] = {Quarter(3), Quarter(3)}; break;                            // many the same, or in one line
                case 1: given[i] = {Any(200), Any(200)}; break;
                case 2: given[i] = {-Any(3), (float)(int)(Rnd() % 3) - 1}; break;
                default: given[i] = {i & 1 ? x + w : x - w, i & 2 ? y + h : y - h}; break;      // boxes, as the game has them
            }
            _controlfp(kPrecisions[round % 4 % 3], _MCW_PC);
            double t = Now();
            engine(&a, given, count);
            old += Now() - t; t = Now();
            const bool done = Extend(&b, given, count, scratch);
            now += Now() - t;
            _controlfp(_PC_53, _MCW_PC);
            n++; corners += a.count;
            if (done && a.count == b.count && !memcmp(pa, pb, (size_t)a.count * sizeof(Point)) && !memcmp(&a.left, &b.left, 16)) continue;
            printf("FAIL: outlines: round %d: %d corners, the engine says %d\n", round, b.count, a.count);
            return false;
        }
    }
    printf("ok outlines: %ld with %ld corners, the same as the engine; %.0f ns instead of %.0f\n", n, corners, now / n, old / n);
    return true;
}

// Groups against the engine's search, with groups coming and going like in a battle, and
// with changes that the table isn't told about.
static bool GroupTest() {
    auto engine = (Group*(__thiscall*)(const uint8_t*, int32_t))Engine(0x624610);
    static uint8_t map[0x200];
    static Group all[6000];
    auto* list = (Group*)(map + 0x1B4);
    int32_t &count = *(int32_t*)(map + 0x1E8), &following = *(int32_t*)(map + 0x1EC);
    std::vector<Group*> spare;
    for (Group& g : all) spare.push_back(&g);
    auto clear = [&] { for (Group* g = list->next; g && g != list; g = g->next) spare.push_back(g); list->next = list->before = list; count = 0; following = 1; };
    auto add = [&]() -> Group* {
        if (spare.empty()) return nullptr;
        const size_t k = (uint32_t)Rnd() % spare.size();
        Group* g = spare[k]; spare[k] = spare.back(); spare.pop_back();
        *g = {list, list->before, following++}; list->before->next = g; list->before = g; count++;
        return g;
    };
    auto remove = [&](Group* g) { g->next->before = g->before; g->before->next = g->next; count--; spare.push_back(g); return 1; };
    Groups table;
    clear();
    long long looked = 0, there = 0; double mine = 0, theirs = 0;
    for (int step = 0; step < 300000; step++) {
        const int what = (int)(Rnd() % 1000), most = step / 50000 % 2 ? 300 : 5000;
        auto any = [&] { Group* g = list->next; for (int k = (int)(Rnd() % 40); k && g != list; k--) g = g->next; return g; };
        if (what < 480 || (count < most && what < 700)) table.Add(map, add);
        else if (what < 900) { if (Group* g = any(); g != list) table.Remove(map, g, [&] { return remove(g); }); }
        else if (what < 902) add();                                                            // not told
        else if (what < 904) { if (Group* g = any(); g != list) remove(g); }                   // not told
        else if (what == 904 && step % 7 == 0) clear();
        else if (what == 905) { if (Group* g = any(); g != list) { table.Forget(); g->id = following + 5; following += 6; } }     // read from a file
        const int32_t id = (uint32_t)Rnd() % 4 ? following - 1 - (int32_t)((uint32_t)Rnd() % (count + 5)) : list->next == list ? -1 : any()->id;
        Group* g = nullptr;
        const uint64_t t0 = __rdtsc();
        const bool sure = table.Find(map, id, g);
        const uint64_t t1 = __rdtsc();
        Group* right = engine(map, id);
        theirs += (double)(__rdtsc() - t1); mine += (double)(t1 - t0);
        looked++; there += right != nullptr;
        if (!sure || g != right) { printf("groups: number %d in step %d: %p, the engine says %p\n", id, step, (void*)g, (void*)right); return false; }
    }
    printf("ok groups by number: %lld searches, %lld found, the same as the engine; %.0f cycles instead of %.0f\n", looked, there, mine / looked, theirs / looked);
    return there > looked / 4;
}

// The engine's palette function, as it is and with its loop shortened (kShades)
static bool ShadeTest() {
    Move(0x472390, 0x47253B);
    auto change = (void(__thiscall*)(void*, int from, int count, const uint8_t* colors))Engine(0x472390);
    static uint8_t palette[0x500], colors[1024], shades[9][0x8000], before[2304];
    for (int i = 0; i < 9; i++) for (uint8_t& b : shades[i]) b = (uint8_t)Rnd();
    const uint8_t* tables[9];
    for (int i = 0; i < 9; i++) tables[i] = shades[i];
    PutBytes(Engine(0x7A1C38), (const uint8_t**)tables);
    PutBytes(Engine(0x7A1C78), 1u);
    uint8_t *times = Engine(0x4724A7) + kShadesTimes, *out = Engine(0x7A1338);
    double cycles[2] = {};
    for (int round = 0; round < 2000; round++) {
        for (uint8_t& c : colors) c = (uint8_t)Rnd();
        const int from = (int)(Rnd() % 256), count = (int)(Rnd() % (257 - from));
        for (int b = 0; b < 2304; b++) out[b] = (uint8_t)b;
        for (int now = 0; now < 2; now++) {
            PutBytes(times, now ? 1u : 256u);
            const uint64_t t = __rdtsc();
            change(palette, from, count, colors);
            cycles[now] += (double)(__rdtsc() - t);
            if (now && memcmp(before, out, 2304)) { printf("shades: %d colors from %d are different\n", count, from); return false; }
            memcpy(before, out, 2304);
            if (!now) for (int b = 0; b < 2304; b++) out[b] = (uint8_t)b;
        }
    }
    printf("ok shades: 2000 changes of the palette, the same as the engine; %.0f cycles instead of %.0f\n", cycles[1] / 2000, cycles[0] / 2000);
    return true;
}

static bool EngineTests(const char* program) {
    g_exe = (uint8_t*)LoadLibraryExA(program, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!g_exe) { printf("ok the others: left out, there is no %s here\n", program); return true; }
    return ThreatTest() && SquareTest() && OutlineTest() && GroupTest() && ShadeTest();
}

int main(int argc, char** argv) {
    const char* program = argc > 1 ? argv[1] : "../Game/battlegrounds_x1.exe";
    auto* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    return GroundTest(page) && WayTest(page + 2048) && LineTest(program) && EngineTests(program) ? 0 : 1;
}
