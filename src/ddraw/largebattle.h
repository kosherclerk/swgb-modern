// Large battles: some of the engine's slowest calculations made faster ([Fixes] LargeBattles).
#pragma once
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
namespace swgbm { namespace LargeBattle {
void Apply();

// The calculations, here so that tools/test/largebattle.cpp can compare them with the engine's own.

// Which kinds of ground may a unit stand on? speed: one number for each kind, above 0 if it
// may; kind: the bits of each. All bits that apply. A number above 0 is one above 0 as a whole
// number too, and up to 7F800000h; what lies beyond is not a number, and the engine leaves it out.
inline uint32_t Ground(const float* speed, const uint8_t* kind, int count) {
    const __m128i zero = _mm_setzero_si128(), most = _mm_set1_epi32(0x7F800000);
    __m128i all = zero;
    int i = 0;
    for (; i + 4 <= count; i += 4) {
        const __m128i v = _mm_loadu_si128((const __m128i*)(speed + i));
        const __m128i yes = _mm_andnot_si128(_mm_cmpgt_epi32(v, most), _mm_cmpgt_epi32(v, zero));
        int32_t four;
        memcpy(&four, kind + i, 4);
        const __m128i bytes = _mm_unpacklo_epi8(_mm_cvtsi32_si128(four), zero);
        all = _mm_or_si128(all, _mm_and_si128(yes, _mm_unpacklo_epi16(bytes, zero)));
    }
    all = _mm_or_si128(all, _mm_srli_si128(all, 8));
    all = _mm_or_si128(all, _mm_srli_si128(all, 4));
    uint32_t bits = (uint32_t)_mm_cvtsi128_si32(all);
    for (; i < count; i++) {
        int32_t v;
        memcpy(&v, speed + i, 4);
        if (v > 0 && v <= 0x7F800000) bits |= kind[i];
    }
    return bits;
}

// A unit that stands higher, or has a cliff between itself and its target, does more damage
// (0x55DA10, called by 0x55BBC0). Computer players ask this for every target they could choose,
// again and again. The engine walks along the line in steps of half a tile, and for each new
// tile it calls a function (0x55D8D0) for the tile and its two neighbours. That one looks for a
// cliff among the things on the tile, and compares the line's direction with the cliff's. Here,
// it is called only for the rare tiles that have a cliff.
template <class T> inline T Field(const void* p, int offset) { T v; memcpy(&v, (const uint8_t*)p + offset, sizeof(T)); return v; }
using CliffCheck = int(__thiscall*)(const void* unit, const void* target, int x, int y, float fromX, float fromY, float toX, float toY, const void* map, const void* except, float* angle, int* count);
struct Place { float x, y, z; };                          // unit + 48h
inline bool HasCliff(const uint8_t* tile) {
    const int things = tile[0xD];
    const auto list = Field<const uint8_t* const*>(tile, 0x14);
    for (int i = 0; i < things; i++) if (Field<int16_t>(Field<const uint8_t*>(list[i], 0x14), 0x1E) == 0x16) return true;
    return false;
}
constexpr int Side(int k) { return k == 0 ? 0 : k == 1 ? -1 : 1; }       // the tile itself, then its neighbours, in the engine's order
// -1: something unusual, ask the engine
inline int Higher(const void* unit, const void* target, CliffCheck check) {
    const auto a = Field<Place>(unit, 0x48), b = Field<Place>(target, 0x48);
    if (a.z > b.z) return 1;
    // long double: the engine's own floating-point unit, with the precision it is set to
    const long double dx = (long double)b.x - a.x, dy = (long double)b.y - a.y;
    const long double ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, longer = ax < ay ? ay : ax;
    if (!(ax < 4096 && ay < 4096)) return -1;
    const int steps = 2 * (int)(double)longer;
    if (steps <= 0) return 0;
    const float sx = (float)(dx / steps), sy = (float)(dy / steps);
    const bool flat = (sx < 0 ? -sx : sx) > (sy < 0 ? -sy : sy);
    const int nx = flat ? 0 : 1, ny = flat ? 1 : 0;       // the neighbours: across the line
    const void* map = Field<const void*>(Field<const void*>(Field<const void*>(unit, 0x18), 0x8C), 0x34);
    const auto rows = Field<const uint8_t* const*>(map, 0xBF18);
    const int w = Field<int>(map, 8), h = Field<int>(map, 0xC);
    auto inside = [&](const Place& p) { return p.x >= 2 && p.y >= 2 && p.x < w - 3 && p.y < h - 3; };
    const bool easy = inside(a) && inside(b);             // the whole line and its neighbours are on the map
    static const uint8_t nothing[32] = {};
    float px = a.x, py = a.y, angle = -1;
    int lastX = -999, lastY = -999, count = 0;
    for (int i = 0; i < steps; i++) {
        px += sx; py += sy;
        const int x = (int)px, y = (int)py;
        if (x == lastX && y == lastY) continue;
        lastX = x; lastY = y;
        const uint8_t* tiles[3];
        if (easy) {
            tiles[0] = rows[y] + x * 32;
            tiles[1] = flat ? rows[y - 1] + x * 32 : tiles[0] - 32;
            tiles[2] = flat ? rows[y + 1] + x * 32 : tiles[0] + 32;
        } else for (int k = 0; k < 3; k++) {
            const int side = Side(k), tx = x + side * nx, ty = y + side * ny;
            tiles[k] = tx < 0 || ty < 0 || ty >= h || tx >= w ? nothing : rows[ty] + tx * 32;
        }
        if (!(tiles[0][0xD] | tiles[1][0xD] | tiles[2][0xD])) continue;
        for (int k = 0; k < 3; k++) {
            const int side = Side(k);
            if (HasCliff(tiles[k]) && check(unit, target, x + side * nx, y + side * ny, a.x, a.y, b.x, b.y, map, nullptr, &angle, &count)) break;
        }
    }
    return count > 0;
}
// Is the code still the one this was made from? Addresses in it (their places in `skip`) don't count.
inline uint32_t CodeSum(const uint8_t* code, int from, int to, const int16_t* skip) {
    uint32_t h = 2166136261u;
    for (int i = from; i < to; i++) { if (i == *skip) { skip++; i += 3; continue; } h = (h ^ code[i]) * 16777619u; }
    return h;
}
inline constexpr int16_t kLineAddresses[] = {0x53, 0x60, 0x90, 0xC3, 0xE0, 0x19B, 0x1A6, 0x7FFF}, kCheckAddresses[] = {0x9E, 0xAD, 0xCA, 0xD9, 0xEB, 0xFA, 0x7FFF};
inline bool SameLine(const uint8_t* code) { return CodeSum(code, 6, 0x2D6, kLineAddresses) == 0xA490D3B5; }
inline bool SameCheck(const uint8_t* code) { return CodeSum(code, 0, 0x138, kCheckAddresses) == 0xA3280ADA; }

// Finding a way (0x4BD6A0). For each of the 8 tiles around one, the engine works out three
// distances: from the tile to its neighbour, from the tile to the goal and from the
// neighbour to the goal. The first has only two values, and the second is there already, from
// before the loop. -1: the address of the table for diagonal steps, taken from the engine.
inline constexpr int16_t kDistances[208] = {
    0x53, 0x51, 0x52, 0x8B, 0x45, 0xF8, 0x8B, 0x5D, 0xFC, 0x8B, 0x4D, 0xC4, 0x8B, 0x55, 0xC8,       // tile to neighbour
    0x3B, 0xC1, 0x7D, 0x01, 0x91, 0x3B, 0xDA, 0x7D, 0x02, 0x87, 0xDA, 0x2B, 0xC1, 0x2B, 0xDA, 0x3B, 0xC3, 0x7C, 0x05, 0x2B, 0xC3, 0x93, 0xEB, 0x02, 0x2B, 0xD8,
    0x25, 0xFF, 0x00, 0x00, 0x00, 0xC1, 0xE3, 0x04, 0x8B, 0x04, 0x85, -1, -1, -1, -1, 0x03, 0xC3, 0x89, 0x45, 0x8C, 0x5A, 0x59, 0x5B,
    0x8B, 0x45, 0xA4, 0x8B, 0xBC, 0x86, 0x18, 0xFE, 0x00, 0x00,                                     // the way so far
    0x53, 0x51, 0x52, 0x8B, 0x45, 0x10, 0x8B, 0x5D, 0x14, 0x8B, 0x4D, 0xC4, 0x8B, 0x55, 0xC8,       // tile to goal
    0x3B, 0xC1, 0x7D, 0x01, 0x91, 0x3B, 0xDA, 0x7D, 0x02, 0x87, 0xDA, 0x2B, 0xC1, 0x2B, 0xDA, 0x3B, 0xC3, 0x7C, 0x05, 0x2B, 0xC3, 0x93, 0xEB, 0x02, 0x2B, 0xD8,
    0x25, 0xFF, 0x00, 0x00, 0x00, 0xC1, 0xE3, 0x04, 0x8B, 0x04, 0x85, -1, -1, -1, -1, 0x03, 0xC3, 0x89, 0x85, 0x7C, 0xFF, 0xFF, 0xFF, 0x5A, 0x59, 0x5B,
    0x53, 0x51, 0x52, 0x8B, 0x45, 0x10, 0x8B, 0x5D, 0x14, 0x8B, 0x4D, 0xF8, 0x8B, 0x55, 0xFC,       // neighbour to goal
    0x3B, 0xC1, 0x7D, 0x01, 0x91, 0x3B, 0xDA, 0x7D, 0x02, 0x87, 0xDA, 0x2B, 0xC1, 0x2B, 0xDA, 0x3B, 0xC3, 0x7C, 0x05, 0x2B, 0xC3, 0x93, 0xEB, 0x02, 0x2B, 0xD8,
    0x25, 0xFF, 0x00, 0x00, 0x00, 0xC1, 0xE3, 0x04, 0x8B, 0x04, 0x85, -1, -1, -1, -1, 0x03, 0xC3, 0x89, 0x85, 0x70, 0xFF, 0xFF, 0xFF, 0x5A, 0x59, 0x5B};
inline constexpr int kDistanceTable = 52;      // where the table's address is in it
inline constexpr int16_t kFastDistances[] = {
    0x8B, 0x45, 0xF8, 0x8B, 0x55, 0xFC,        // mov eax,[neighbour x]; mov edx,[neighbour y]
    0x33, 0x45, 0xC4, 0x33, 0x55, 0xC8,        // xor eax,[tile x]; xor edx,[tile y]
    0x83, 0xE0, 0x01, 0x83, 0xE2, 0x01,        // and eax,1; and edx,1: one apart?
    0x89, 0xC1, 0x21, 0xD1, 0x31, 0xD0,        // both: ecx (diagonal); one of them: eax (straight)
    0xC1, 0xE0, 0x04, 0x03, 0x04, 0x8D, -1, -1, -1, -1,    // shl eax,4; add eax,[table+ecx*4]
    0x89, 0x45, 0x8C,                          // tile to neighbour
    0x8B, 0x45, 0xA4, 0x8B, 0xBC, 0x86, 0x18, 0xFE, 0x00, 0x00,                             // the way so far
    0x8B, 0x8D, 0x78, 0xFF, 0xFF, 0xFF, 0x89, 0x8D, 0x7C, 0xFF, 0xFF, 0xFF,                 // tile to goal: copied
    0x8B, 0x4D, 0x10, 0x8B, 0x45, 0x14, 0x2B, 0x4D, 0xF8, 0x2B, 0x45, 0xFC,                 // goal - neighbour
    0x89, 0xCA, 0xC1, 0xFA, 0x1F, 0x31, 0xD1, 0x29, 0xD1, 0x99, 0x31, 0xD0, 0x29, 0xD0,     // both without their sign
    0x89, 0xCA, 0x29, 0xC2, 0x39, 0xC1, 0x0F, 0x4C, 0xC1,                                   // edx: difference, eax: the smaller one
    0x89, 0xD1, 0xC1, 0xF9, 0x1F, 0x31, 0xCA, 0x29, 0xCA,                                   // the difference without its sign
    0x0F, 0xB6, 0xC0, 0xC1, 0xE2, 0x04, 0x03, 0x14, 0x85, -1, -1, -1, -1,                   // shl edx,4; add edx,[table+eax*4]
    0x89, 0x95, 0x70, 0xFF, 0xFF, 0xFF};       // neighbour to goal
// The fast one with the table's address, and a jump over what is left of the old one.
inline void MakeDistances(uint8_t (&code)[208], uint32_t table) {
    memset(code, 0x90, sizeof(code));
    int n = 0, part = 0;
    for (const int16_t b : kFastDistances) code[n++] = b >= 0 ? (uint8_t)b : (uint8_t)(table >> 8 * (part++ & 3));
    code[n] = 0xEB; code[n + 1] = (uint8_t)(sizeof(code) - n - 2);
}
} }
