// Large battles: some of the engine's slowest calculations made faster ([Fixes] LargeBattles).
#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>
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
// Where on the map cliffs are: a bit for each tile, 1 if there is one on it or beside it. Most
// lines are nowhere near one, and don't need to look at the tiles then.
struct Cliffs {
    const void* rows = nullptr; int w = 0, h = 0, change = 0, stride = 0; bool any = false;
    std::vector<uint32_t> bits;
    void Find(const void* map, int changes) {
        rows = Field<const void*>(map, 0xBF18); w = Field<int>(map, 8); h = Field<int>(map, 0xC); change = changes;
        stride = w / 32 + 1; any = false;
        bits.assign((size_t)stride * h, 0);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (!HasCliff(((const uint8_t* const*)rows)[y] + x * 32)) continue;
            any = true;
            for (int v = std::max(0, y - 1); v <= std::min(h - 1, y + 1); v++)
                for (int u = std::max(0, x - 1); u <= std::min(w - 1, x + 1); u++) bits[(size_t)v * stride + u / 32] |= 1u << (u & 31);
        }
    }
    bool Fits(const void* map, int changes) const { return change == changes && rows == Field<const void*>(map, 0xBF18) && w == Field<int>(map, 8) && h == Field<int>(map, 0xC); }
    bool Near(int x, int y) const { return bits[(size_t)y * stride + (x >> 5)] >> (x & 31) & 1; }
};
inline const void* MapOf(const void* unit) { return Field<const void*>(Field<const void*>(Field<const void*>(unit, 0x18), 0x8C), 0x34); }
constexpr int Side(int k) { return k == 0 ? 0 : k == 1 ? -1 : 1; }       // the tile itself, then its neighbours, in the engine's order
// -1: something unusual, ask the engine
inline int Higher(const void* unit, const void* target, CliffCheck check, const Cliffs& cliffs) {
    const auto a = Field<Place>(unit, 0x48), b = Field<Place>(target, 0x48);
    if (a.z > b.z) return 1;
    // long double: the engine's own floating-point unit, with the precision it is set to
    const long double dx = (long double)b.x - a.x, dy = (long double)b.y - a.y;
    const long double ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, longer = ax < ay ? ay : ax;
    if (!(ax < 4096 && ay < 4096)) return -1;
    const int steps = 2 * (int)(double)longer;
    if (steps <= 0 || !cliffs.any) return 0;
    const float sx = (float)(dx / steps), sy = (float)(dy / steps);
    const bool flat = (sx < 0 ? -sx : sx) > (sy < 0 ? -sy : sy);
    const int nx = flat ? 0 : 1, ny = flat ? 1 : 0;       // the neighbours: across the line
    const void* map = MapOf(unit);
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
            if (!cliffs.Near(x, y)) continue;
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

// The next three compare many distances. The engine does it with the old floating-point unit,
// where each comparison costs a jump that the processor often guesses wrong.
inline float X(const void* p, int offset) { return Field<float>(p, offset); }
// The enemies that can reach a place (0x591580). A computer player's units ask for it before
// they choose a target: a look at every enemy it knows, hundreds in a large battle.
struct Ids { int32_t* id; int32_t count, unknown, room; };
using Enemy = int(__thiscall*)(const void* player, int other);
using Reach = long double(__thiscall*)(const void* thing);
using Gap = long double(__thiscall*)(const void* thing, float x, float y, float z);
// Things are found by their number: those of the map from 0 up, others below 0.
struct Things {
    const uint8_t* const* list; const uint8_t* const* below; int count, countBelow;
    explicit Things(const void* world) : list(Field<const uint8_t* const*>(world, 0xAC)), below(Field<const uint8_t* const*>(world, 0xB8)), count(Field<int>(world, 0xB4)), countBelow(Field<int>(world, 0xC0)) {}
    const uint8_t* At(int id) const {
        if (id >= 0) return id < count && list ? list[id] : nullptr;
        return -id < countBelow && id != INT32_MIN ? below[-id] : nullptr;
    }
};
// gap: 0x551C60, reach: 0x446090. false: the list needs more room, which only the engine can make.
inline bool Threats(const void* computer, float x, float y, Ids* out, Gap exactGap, const void* usualReach) {
    out->count = 0;
    const int known = Field<int>(computer, 0x348);
    if (known <= 0) return true;
    const auto player = Field<const void*>(Field<const void*>(computer, 0x100), 0xF0);
    const auto enemy = Field<Enemy>(Field<const void*>(player, 0), 0x20);
    const Things things(Field<const void*>(player, 0x8C));
    const auto entry = Field<const uint8_t*>(computer, 0x34C);
    int8_t isEnemy[256];
    memset(isEnemy, -1, sizeof(isEnemy));
    auto ahead = [&](int i) { return i < known ? things.At(Field<int>(entry, i * 0x2C)) : nullptr; };
    for (int i = 0; i < known; i++) {
        // Most of the time is waiting for memory: ask for the things a few steps before they are needed.
        if (i + 12 < known) { const int id = Field<int>(entry, (i + 12) * 0x2C); if ((unsigned)id < (unsigned)things.count) _mm_prefetch((const char*)(things.list + id), _MM_HINT_T0); }
        if (const uint8_t* t = ahead(i + 7)) { _mm_prefetch((const char*)t + 0x14, _MM_HINT_T0); _mm_prefetch((const char*)t + 0x4C, _MM_HINT_T0); }
        if (const uint8_t* t = ahead(i + 3)) { const char* type = (const char*)Field<const void*>(t, 0x14); _mm_prefetch(type + 0x3C, _MM_HINT_T0); _mm_prefetch(type + 0x144, _MM_HINT_T0); }
        const uint8_t* e = entry + i * 0x2C;
        int8_t& hostile = isEnemy[e[0xB]];
        if (hostile < 0) hostile = enemy(player, e[0xB]) != 0;
        if (!hostile) continue;
        const uint8_t* t = things.At(Field<int>(e, 0));
        if (!t || t[0x58] > 2 || !(X(t, 0x3C) >= 1.0f)) continue;            // not alive
        const auto way = Field<Reach>(Field<const void*>(t, 0), 0x194);
        const auto type = Field<const void*>(t, 0x14);
        const long double exact = (const void*)way == usualReach ? X(type, 0x144) : way(t);
        const float reach = (float)exact;
        // Nearly all are far out of reach. That is seen without the exact distance (both sides of
        // the comparison are at most some thousandths off, on a map of 480 tiles).
        const float ax = X(t, 0x48) - x, ay = X(t, 0x4C) - y;
        const float dx = (ax < 0 ? -ax : ax) - X(type, 0x3C), dy = (ay < 0 ? -ay : ay) - X(type, 0x40), most = reach + 0.0625f;
        if ((dx > most) | (dy > most)) if (reach < 4096 && reach >= 0 && dx < 4096 && dy < 4096) continue;
        const float gap = (float)exactGap(t, x, y, 0);
        if (!(exact >= gap)) continue;
        const int id = Field<int>(t, 0x10);
        bool there = false;
        for (int k = 0; k < out->count && k < out->room && !there; k++) there = out->id[k] == id;
        if (there) continue;
        if (out->count > out->room - 1) return false;
        out->id[out->count++] = id;
    }
    return true;
}
inline constexpr int16_t kNone[] = {0x7FFF}, kThreatAddresses[] = {0x82, 0x7FFF};
inline bool SameThreats(const uint8_t* code) { return CodeSum(code, 5, 0x17E, kThreatAddresses) == 0x2DC43BDC; }
inline bool SameLookup(const uint8_t* number, const uint8_t* find) { return CodeSum(number, 0, 0x19, kNone) == 0xECCD8FF4 && CodeSum(find, 0, 0x46, kNone) == 0x6FB02602; }
inline bool SameReach(const uint8_t* code) { static const uint8_t is[] = {0x8B, 0x41, 0x14, 0xD9, 0x80, 0x44, 0x01, 0x00, 0x00, 0xC3}; return !memcmp(code, is, sizeof(is)); }

// The things of one square of the map that a move or a shot could touch (0x4B22B0).
struct Bounds { float right, left, bottom, top; };                          // 0x6AD988, 98C, 990, 994: of the way
using Touches = bool(__thiscall*)(const void* space, const void* item);
inline bool Candidates(const void* space, int square, const Bounds& way, const void** found, int* count, int most, const int32_t* only, int onlyCount) {
    if (*count >= most) return false;
    const uint8_t* s = (const uint8_t*)space;
    const uint8_t* list = Field<const uint8_t*>(s, 0x94) + square * 12;
    for (int i = 0; i < Field<int>(list, 4); i++) {
        const auto items = Field<const uint8_t* const*>(list, 0);
        if (i + 3 < Field<int>(list, 4)) _mm_prefetch((const char*)items[i + 3] + 4, _MM_HINT_T0);
        const uint8_t* it = items[i];
        if (!(it[6] & 1)) continue;
        if (s[0x1ED] && it[6] & 0x10) {
            int k = 0;
            while (k < onlyCount && only[k] != Field<int>(it, 0x18)) k++;
            if (k >= onlyCount) continue;
        }
        float a = X(it, 0x20 + 4 * it[0x1E]), b = X(it, 0x20 + 4 * it[0x1C]), c = X(it, 0x20 + 4 * it[0x1F]), d = X(it, 0x20 + 4 * it[0x1D]);
        if (s[0x1EE]) { const float more = X(s, 0x1F0); a += more; b -= more; c += more; d -= more; }
        if (!((!(way.left > a)) & (way.right >= b) & (!(way.top > c)) & (way.bottom >= d))) continue;
        if (s[0x1D4]) {
            const auto left = Field<const int32_t*>(s, 0x1DC);
            const int n = Field<int>(s, 0x1D8);
            int k = 0;
            while (k < n && left[k] != Field<int>(it, 0x18)) k++;
            if (k < n) continue;
        }
        const int group = Field<int>(s, 0x200);
        if (group != -2) if (const void* owner = Field<const void*>(it, 8))
            if (Field<int(__thiscall*)(const void*, int)>(Field<const void*>(owner, 0), 0x354)(owner, group)) continue;
        const uint8_t kind = it[4];
        if (kind != 2 && kind != 3 && kind != 5) continue;
        if (!Field<Touches>(Field<const void*>(s, 0), kind == 5 ? 0x98 : 0x94)(s, it)) continue;
        found[(*count)++] = it;
        if (*count >= most) return true;
    }
    return true;
}
inline constexpr int16_t kCandidateAddresses[] = {0xA0, 0xAD, 0xBA, 0xC7, 0xD7, 0xE3, 0xE9, 0xF5, 0xFB, 0x107, 0x10D, 0x119, 0x11F, 0x125, 0x136, 0x13C, 0x14D, 0x153, 0x164, 0x16A, 0x7FFF};
inline bool SameCandidates(const uint8_t* code) { return CodeSum(code, 5, 0x22E, kCandidateAddresses) == 0x302916D9; }

// The groups that units move in are in a list, about 4000 in a large battle. A unit looks for
// its group by number (0x624610), and the engine walks along the list for it: nearly each step
// waits for memory. Here, a table leads to it. The table follows the three functions that add
// or remove one group. Everything else that changes the list also changes how many there are
// (map + 1E8h) or the number for the next one (1ECh), and then the table is made again: a number
// is never used twice, so the two together don't come back with other groups.
struct Group { Group* next; Group* before; int32_t id; };
class Groups {
public:
    // false: ask the engine
    bool Find(const uint8_t* map, int32_t id, Group*& found) {
        found = nullptr;
        if (id == -1) return true;                                          // "no group"
        if (!Current(map)) Read(map);
        if (!usable_) return false;
        found = slots_[At(id)].group;
        return true;
    }
    void Forget() { map_ = nullptr; }
    // engine: the engine's own function, which adds a group at the end and returns it
    template <class F> Group* Add(const uint8_t* map, F engine) {
        const bool known = Current(map);
        Group* g = engine();
        if (!known || !g || !usable_ || (size_t)(count_ + 1) * 2 > slots_.size() || slots_[At(g->id)].group) Forget();
        else { slots_[At(g->id)] = {g->id, g}; Note(map); }
        return g;
    }
    // ...and the one that removes this group
    template <class F> int Remove(const uint8_t* map, Group* g, F engine) {
        const bool known = Current(map) && usable_ && (!g || Take(g));
        const int done = engine();
        if (known) Note(map); else Forget();
        return done;
    }
private:
    struct Slot { int32_t id; Group* group; };
    const void* map_ = nullptr; const Group *first_ = nullptr, *last_ = nullptr;
    int32_t count_ = 0, following_ = 0;
    bool usable_ = false;                                                   // false: two groups have the same number
    std::vector<Slot> slots_; int shift_ = 0;                               // at most half full, a power of 2
    static const Group* List(const uint8_t* map) { return (const Group*)(map + 0x1B4); }
    bool Current(const uint8_t* m) const { return map_ == m && count_ == Field<int>(m, 0x1E8) && following_ == Field<int>(m, 0x1EC) && first_ == List(m)->next && last_ == List(m)->before; }
    void Note(const uint8_t* m) { map_ = m; count_ = Field<int>(m, 0x1E8); following_ = Field<int>(m, 0x1EC); first_ = List(m)->next; last_ = List(m)->before; }
    size_t Home(int32_t id) const { return (uint32_t)id * 0x9E3779B1u >> shift_; }
    size_t At(int32_t id) const {                                           // where it is, or the free place for it
        size_t s = Home(id);
        while (slots_[s].group && slots_[s].id != id) s = (s + 1) & (slots_.size() - 1);
        return s;
    }
    void Read(const uint8_t* m) {
        Note(m);
        size_t n = 0;
        for (const Group* g = first_; g != List(m); g = g->next) n++;
        shift_ = 32 - std::max<int>(8, std::bit_width(n * 3));              // some room for more
        slots_.assign((size_t)1 << (32 - shift_), Slot{});
        usable_ = true;
        for (const Group* g = first_; g != List(m); g = g->next) {
            Slot& s = slots_[At(g->id)];
            if (s.group) usable_ = false; else s = {g->id, const_cast<Group*>(g)};
        }
    }
    bool Take(const Group* g) {
        size_t s = At(g->id);
        if (slots_[s].group != g) return false;
        // what comes after it moves up, or it would no longer be found
        for (size_t n = s;;) {
            n = (n + 1) & (slots_.size() - 1);
            if (!slots_[n].group) break;
            const size_t home = Home(slots_[n].id);
            if (((n - home) & (slots_.size() - 1)) >= ((n - s) & (slots_.size() - 1))) { slots_[s] = slots_[n]; s = n; }
        }
        slots_[s] = {};
        return true;
    }
};

// Colors of the palette change (0x472390): animated water and shields do it all the time. Each
// change goes into nine tables of shades, and the engine writes each value 256 times to the
// same place: neither the place nor the value changes in the loop at 0x4724AF. Once is enough.
// The number is 4 bytes after the start of this code (0x4724A7).
constexpr int16_t kShades[] = {0xC7, 0x44, 0x24, 0x10, 0x00, 0x01, 0x00, 0x00, 0x8B, 0x1A, 0x8A, 0x1C, 0x18, 0x88, 0x19, 0x8B, 0x5C, 0x24, 0x10, 0x4B, 0x89, 0x5C, 0x24, 0x10, 0x75, 0xEE};
constexpr int kShadesTimes = 4;

// The outline around some points (0x4A76E0), for units that go around each other: always the
// next point in the direction that turns the most. As the engine, with fewer jumps.
struct Point { float x, y; };
struct Outline { int32_t count; Point* points; int32_t room; void* more; float left, top, right, bottom; };
inline constexpr int kMostPoints = 128;
// Adds the points to the outline. scratch: room for all of them. false: not enough room in the outline itself.
int Around(Point* left, int count, Point* out, float (&box)[4]);
inline bool Extend(Outline* o, const Point* given, int count, Point* scratch) {
    if (count <= 0 || o->count < 0 || o->count + count > o->room || o->count + count > kMostPoints) return false;
    memcpy(scratch, o->points, (size_t)o->count * sizeof(Point));
    int n = o->count;
    for (int i = 0; i < count; i++) {
        bool there = false;
        for (int k = 0; k < o->count && !there; k++) there = !(std::fabs(given[i].x - scratch[k].x) >= 1e-7f) && !(std::fabs(given[i].y - scratch[k].y) >= 1e-7f);
        if (!there) scratch[n++] = given[i];
    }
    if (!n) return false;
    float box[4];
    o->count = Around(scratch, n, o->points, box);
    memcpy(&o->left, box, sizeof(box));
    return true;
}
// The angle of a line in degrees, or nearly: 0 to 360, but quick to work out. The game sets its
// floating-point unit to 64 bits (0x61EE1F), and the angles decide between corners that are
// nearly in one line. So they need long double, which takes the same steps in the same unit.
template <class T> inline T Direction(float dx, float dy) {
    const T sum = (T)std::fabs(dy) + std::fabs(dx);
    const T part = sum > 0 ? dy / sum : (T)0;
    return (std::signbit(dx) ? 2 - part : std::signbit(dy) ? part + 4 : part) * 90;
}
inline constexpr int16_t kOutlineAddresses[] = {0x8, 0x1F, 0x41, 0x47, 0x52, 0x87, 0xA1, 0xC4, 0xE1, 0xEC, 0x152, 0x1B2, 0x1B8, 0x1D0, 0x1EB, 0x269, 0x27D, 0x2B9, 0x2F4, 0x303, 0x317,
                                             0x329, 0x32F, 0x33B, 0x348, 0x428, 0x437, 0x44B, 0x45B, 0x461, 0x469, 0x476, 0x4BB, 0x7FFF};
inline bool SameOutline(const uint8_t* code) { return CodeSum(code, 6, 0x4DE, kOutlineAddresses) == 0xCAA4E702; }
// left: the points not used yet, the last `count` of them; changed on the way. Returns how many are in out.
inline int Around(Point* left, int count, Point* out, float (&box)[4]) {
    Point first = left[0];
    int at = 0;
    for (int i = 0; i < count; i++) {                       // the lowest one, then the one furthest right
        const Point& p = left[i];
        if (!(p.y >= first.y) || !(p.y > first.y || p.x > first.x)) continue;
        first = p; at = i;
    }
    box[0] = box[2] = left[at].x; box[1] = box[3] = left[at].y;
    long double turned = 0;                                    // the direction it came from
    for (int n = 0;;) {
        const Point here = out[n++] = left[at];
        if (!(box[0] < here.x)) box[0] = here.x;
        if (!(here.y > box[1])) box[1] = here.y;
        if (!(box[2] > here.x)) box[2] = here.x;
        if (!(here.y < box[3])) box[3] = here.y;
        count--;
        if (at < count) left[at] = left[count];
        if (!count) return n;
        float best = -1, far_ = -1, angle = 0;
        int next = -1;
        auto turn = [&](const Point& p, float& straight) {
            const long double d = Direction<long double>(p.x - here.x, p.y - here.y);
            straight = (float)d;
            const long double all = d + turned;
            return all > 360 ? all - 360 : all;
        };
        auto distance = [&](const Point& p) { const long double x = (long double)here.x - p.x, y = (long double)here.y - p.y; return y * y + x * x; };
        // First all of them roughly, then exactly those that could be the best one.
        float guess[kMostPoints], most = 0;
        const float about = (float)turned;
        for (int i = 0; i < count; i++) {
            const float all = Direction<float>(left[i].x - here.x, left[i].y - here.y) + about;
            guess[i] = all > 360 ? all - 360 : all;
        }
        for (int i = 0; i < count; i++) most = guess[i] > most ? guess[i] : most;
        for (int i = 0; i < count; i++) {
            if (guess[i] < most - 0.002f && guess[i] > 0.002f && most < 359.998f) continue;
            float straight;
            const long double a = turn(left[i], straight);
            if (!(a >= best)) continue;
            const long double d = distance(left[i]);
            if (a > best) best = (float)a; else if (!(d > far_)) continue;
            far_ = (float)d; angle = straight; next = i;
        }
        if (next < 0) return n;
        if (n > 1) {                                        // back at the first one?
            float straight;
            const long double a = turn(first, straight);
            if (a > best || (a == best && distance(first) > far_)) return n;
        }
        turned = 360.0L - angle;
        at = next;
    }
}
} }
