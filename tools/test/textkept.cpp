// Which pixels of a text are still there? The text layer's own calculation (textkept.h) against
// the simple one it replaced, which looks at one pixel after the other: random boxes with
// letters, covered, darkened or erased in several ways. Both must say the same for each pixel.
// An argument tests long boxes like the hint at the bottom of the screen.
#include "../../src/ddraw/textkept.h"
#include <cstdio>
#include <memory>
#include <x86intrin.h>
using namespace swgbm;

struct Look { struct { int ink = 0; } d; };
struct Item {
    int w = 0, h = 0, letters = 0; bool piece = false;
    std::vector<uint8_t> letter, lost, over, expect, bg;
    std::shared_ptr<Look> look;
};

namespace Simple {
// The redrawn letters have their font's own spacing: in a long line they can be
// several pixels away from the game's, in what is a gap between its words. So what
// is unchanged all the way from one part that is still there to the next (or to the
// end of the box) belongs to the text too, also letters of which too little is left
// to tell by themselves; and the gap goes on a little above and below (beside a tall
// letter).
void Bridge(const Item& it, const std::vector<uint8_t>& equal, std::vector<uint8_t>& keep) {
    const int w = it.w, h = it.h;
    static std::vector<uint8_t> gap;
    gap.assign(keep.size(), 0);
    for (int y = 0; y < h; y++) {
        const size_t row = (size_t)y * w;
        if (!memchr(&keep[row], 1, w)) continue;
        int from = 0;                        // first pixel of the gap; -1: something else in it
        for (int x = 0; x < w; x++) {
            if (keep[row + x]) { if (from >= 0) memset(&gap[row + from], 1, x - from); from = x + 1; }
            else if (!equal[row + x]) from = -1;
        }
        if (from >= 0) memset(&gap[row + from], 1, w - from);
    }
    for (int x = 0; x < w; x++)
        for (int down = 0; down < 2; down++)
            for (int n = 0, left = 0; n < h; n++) {
                const size_t i = (size_t)(down ? n : h - 1 - n) * w + x;
                if (gap[i] == 1) left = 4;
                else if (left > 0 && !keep[i] && equal[i] && !it.letter[i]) { left--; gap[i] = 2; }
                else left = 0;
            }
    for (size_t i = 0; i < keep.size(); i++) keep[i] |= gap[i] != 0;
}

// Which pixels of a text's box (cur, row pitch cp) are still the text's?
// Returns All when nothing changed, None when no letter is left, else Part with
// keep[] = 1 for them. A single pixel can match by chance (the black of a shadow
// and of unexplored map), so it starts from letter pixels whose whole
// surroundings are as drawn. A letter in the colour of the picture under it (an
// outline over unexplored map) proves nothing by itself: it counts beside a
// later text's pixels (the text it outlines). From there it goes on from there over matching pixels: along
// the letters, and up to 3 px into the picture around them (where the redrawn
// letters may reach).
enum class Still { None, Unseen, Part, All };   // Unseen: unchanged, but an outline on its own colour with no text over it (yet)
// What is left of a text counts only while it has some letter pixels. A single black one
// matches every black line of the panel. The game copies what is under the cursor to and fro,
// so such a rest was found again wherever the cursor went: 2800 of them after 45 minutes,
// and 20 pictures per second. (whole: the caller knows that nothing is missing.)
constexpr int kFewest = 12;
Still Kept(const Item& it, const uint8_t* cur, int cp, std::vector<uint8_t>& keep, bool whole = false) {
    const int w = it.w, h = it.h;
    const bool rest = !whole && (it.piece || !it.lost.empty());
    const bool few = rest && it.letters < kFewest;
    auto sideChanged = [&] {                   // only the first or the last column changed
        if (w >= 3 && it.look->d.ink) for (int side : {0, w - 1}) {
            bool same = true, seen = false, gap = false;
            for (int i = 0; i < w * h; i++) same = same && (i % w == side || cur[(size_t)(i / w) * cp + i % w] == it.expect[i]);
            if (!same) continue;
            keep.assign((size_t)w * h, 0);
            for (int i = 0; i < w * h; i++) if (i % w != side) {
                if (!it.lost.empty() && it.lost[i]) { gap = true; continue; }
                keep[i] = 1; seen = seen || (it.letter[i] && it.bg[i] != it.expect[i]);
            }
            return seen && !(few && gap);
        }
        return false;
    };
    if (few) {
        if (!it.look->d.ink) return Still::None;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (!it.letter[(size_t)y * w + x]) continue;
            for (int yy = std::max(0, y - 1); yy <= std::min(h - 1, y + 1); yy++) for (int xx = std::max(0, x - 1); xx <= std::min(w - 1, x + 1); xx++) {
                const size_t i = (size_t)yy * w + xx;
                if (cur[(size_t)yy * cp + xx] != it.expect[i] || (!it.lost.empty() && it.lost[i])) return sideChanged() ? Still::Part : Still::None;
            }
        }
    }
    bool all = true;
    for (int y = 0; y < h && all; y++) all = !memcmp(cur + (size_t)y * cp, &it.expect[(size_t)y * w], w);
    auto visible = [&](size_t i) { return it.letter[i] && it.bg[i] != it.expect[i]; };
    if (all) {
        bool seen = false, other = false;    // a text on nothing but its own colour is not to be seen
        for (size_t i = 0; i < it.letter.size() && !(seen && other); i++) {
            const bool over = !it.over.empty() && it.over[i];
            seen = seen || over || visible(i);
            other = other || over || it.expect[i] != (uint8_t)it.look->d.ink;
        }
        return !seen ? Still::Unseen : other ? Still::All : Still::None;
    }
    if (sideChanged()) return Still::Part;
    // The game clears a small surface and draws its text there again in every frame:
    // then no letter pixel is as drawn, and that is quickly seen.
    bool some = false;
    for (int y = 0; y < h && !some; y++) some = TextBox::AnyEqual(&it.letter[(size_t)y * w], cur + (size_t)y * cp, &it.expect[(size_t)y * w], w);
    if (!some) return Still::None;
    static std::vector<uint8_t> reach;        // distance to the letters + 1 (0: not reached)
    static std::vector<int> todo, starts;
    // Most calls end here while the camera moves: the old frame's texts are
    // looked for in the new picture. So the first test, whether everything
    // around a letter pixel is as drawn or blacked out, runs on whole rows (the
    // compiler makes 16 or 32 pixels at a time of it), with a border of ones.
    static std::vector<uint8_t> equal, fine;
    const int fw = w + 2;
    equal.resize((size_t)w * h);
    fine.assign((size_t)fw * (h + 2), 1);
    for (int y = 0; y < h; y++) {
        const uint8_t* __restrict c = cur + (size_t)y * cp;
        const uint8_t* __restrict e = &it.expect[(size_t)y * w];
        uint8_t* __restrict q = &equal[(size_t)y * w];
        uint8_t* __restrict f = &fine[(size_t)(y + 1) * fw + 1];
        for (int x = 0; x < w; x++) { q[x] = c[x] == e[x]; f[x] = (c[x] == e[x]) | ((c[x] == 0) & (e[x] != 0)); }
        if (it.lost.empty()) continue;
        const uint8_t* __restrict l = &it.lost[(size_t)y * w];
        for (int x = 0; x < w; x++) { const uint8_t there = l[x] == 0; q[x] &= there; f[x] &= there; }
    }
    starts.clear();
    static std::vector<uint8_t> hit;
    hit.resize(w);
    for (int y = 0; y < h; y++) {
        const uint8_t* __restrict a = &fine[(size_t)y * fw];
        const uint8_t* __restrict b = a + fw;
        const uint8_t* __restrict c = b + fw;
        const uint8_t* __restrict q = &equal[(size_t)y * w];
        const uint8_t* __restrict l = &it.letter[(size_t)y * w];
        uint8_t* __restrict o = hit.data();
        uint8_t some = 0;
        for (int x = 0; x < w; x++) {
            o[x] = l[x] & q[x] & a[x] & a[x + 1] & a[x + 2] & b[x] & b[x + 2] & c[x] & c[x + 1] & c[x + 2];
            some |= o[x];
        }
        if (some) for (int x = 0; x < w; x++) if (o[x]) starts.push_back(y * w + x);
    }
    if (starts.empty()) return Still::None;
    // A tooltip's box is darkened in every frame, over its old text too, by
    // blacking out every other pixel. Black letters (a shadow) look like that
    // black. But when nothing else changed in the whole box and enough of the
    // picture is still to be seen, they are the text's. Not recognised, they
    // would count as the picture under the next text and stay behind as dots.
    bool dimmed = false;
    if (!it.look->d.ink) {
        size_t seen = 0;
        dimmed = true;
        for (int y = 0; y < h && dimmed; y++) {
            dimmed = !memchr(&fine[(size_t)(y + 1) * fw + 1], 0, w);
            for (int x = 0; x < w; x++) seen += equal[(size_t)y * w + x] && it.expect[(size_t)y * w + x];
        }
        dimmed = dimmed && seen * 8 >= (size_t)w * h;
    }
    reach.assign((size_t)w * h, 0);
    todo.clear();
    auto same = [&](int x, int y) { return equal[(size_t)y * w + x] != 0; };
    for (const int i : starts) {
        const int x = i % w, y = i / w;
        int dark = 0, proof = 0, text = 0;
        for (int yy = std::max(0, y - 1); yy <= std::min(h - 1, y + 1); yy++)
            for (int xx = std::max(0, x - 1); xx <= std::min(w - 1, x + 1); xx++) {
                const size_t k = (size_t)yy * w + xx;
                if (same(xx, yy)) { proof += it.expect[k] != it.expect[i]; text += !it.over.empty() && it.over[k]; }
                else dark++;   // the game darkens boxes and fog by blacking out every other pixel
            }
        if (dimmed || ((!dark || it.expect[i]) && dark <= 4 && (visible(i) ? proof >= 3 : text > 0))) { reach[i] = 1; todo.push_back(i); }
    }
    if (todo.empty()) return Still::None;
    for (size_t n = 0; n < todo.size(); n++) {      // nearest first, but letters start again at 1
        const int i = todo[n], x = i % w, y = i / w, d = reach[i];
        for (int yy = std::max(0, y - 1); yy <= std::min(h - 1, y + 1); yy++)
            for (int xx = std::max(0, x - 1); xx <= std::min(w - 1, x + 1); xx++) {
                const size_t k = (size_t)yy * w + xx;
                const int to = visible(k) ? 1 : d + 1;
                if (to > 4 || (reach[k] && reach[k] <= to) || !same(xx, yy)) continue;
                if (it.letter[k]) {   // most around it changed: a stroke that matches by chance
                    int other = 0, black = 0;
                    for (int v = std::max(0, yy - 1); v <= std::min(h - 1, yy + 1); v++)
                        for (int u = std::max(0, xx - 1); u <= std::min(w - 1, xx + 1); u++)
                            if (!same(u, v)) { other++; black += !cur[(size_t)v * cp + u]; }
                    if (!it.expect[k] && black > 1 && !dimmed) continue;   // a black outline on black: empty map
                    if (other > 4 && !dimmed) continue;
                }
                reach[k] = (uint8_t)to; todo.push_back((int)k);
            }
    }
    if ((rest && !few) || !it.look->d.ink) {   // a few pixels are found by chance, most of all black ones
        int n = 0;
        for (size_t i = 0; i < reach.size(); i++) n += reach[i] && it.letter[i];
        if (n < kFewest) return Still::None;
    }
    keep.resize(reach.size());
    for (size_t i = 0; i < reach.size(); i++) keep[i] = reach[i] != 0;
    Bridge(it, equal, keep);
    return Still::Part;
}
}

static uint64_t g_r = 88172645463325252ull;
static uint32_t R() { g_r ^= g_r << 13; g_r ^= g_r >> 7; g_r ^= g_r << 17; return (uint32_t)(g_r >> 20); }
static void Put(Item& o, int w, int h, const std::vector<uint8_t>& letter, const std::vector<uint8_t>& lost, const std::vector<uint8_t>& over, const std::vector<uint8_t>& expect, const std::vector<uint8_t>& bg, int letters, bool piece) {
    o.w = w; o.h = h; o.letter = letter; o.lost = lost; o.over = over; o.expect = expect; o.bg = bg; o.letters = letters; o.piece = piece;
}
int main(int argc, char** argv) {
    const bool wide = argc > 1;
    long n = 0, kind[4] = {}; double told[4] = {}, tnew[4] = {}; long area = 0;
    for (int round = 0; round < (wide ? 6000 : 60000); round++) {
        const int w = wide ? 505 : 1 + R() % (round % 20 ? 150 : 600), h = wide ? 17 : 1 + R() % 24, ink = R() % 3 ? R() % 4 * 60 : 0, colors = 1 + R() % 5;
        const size_t s = (size_t)w * h;
        std::vector<uint8_t> letter(s), bg(s), expect(s), lost, over, cur(s);
        const int empty = R() % 3;                                    // unexplored map: black
        for (size_t i = 0; i < s; i++) bg[i] = empty == 0 || (empty == 1 && i % w > (size_t)w / 2) ? 0 : (uint8_t)(R() % colors * 40);
        for (int g = 0; g < w; g += 7) for (int k = 0; k < 3; k++) {     // strokes
            int x = g + R() % 5, y = R() % h; const int dx = (int)(R() % 3) - 1, dy = R() % 2 ? 1 : 0;
            for (int l = 0; l < 9 && x >= 0 && x < w && y < h; l++, x += dx, y += dy) letter[(size_t)y * w + x] = 1;
        }
        expect = bg;
        for (size_t i = 0; i < s; i++) if (letter[i]) expect[i] = (uint8_t)ink;
        if (R() % 3 == 0) { over.assign(s, 0); for (size_t i = 0; i < s; i++) if (R() % 6 == 0) { over[i] = 1; expect[i] = (uint8_t)(R() % 200); if (R() % 4) letter[i] = 0; } }
        if (R() % 3 == 0) { lost.assign(s, 0); const int from = R() % w; for (size_t i = 0; i < s; i++) if ((int)(i % w) > from || R() % 40 == 0) { lost[i] = 1; if (R() % 5) letter[i] = 0; } }
        int letters = 0; for (uint8_t l : letter) letters += l;
        cur = expect;
        const int how = wide ? 2 + 5 * (R() % 2) : R() % 9, few = 1 + R() % 60;
        if (how == 1) for (uint8_t& c : cur) if (R() % few == 0) c = (uint8_t)(R() % colors * 40);
        if (how == 2) for (size_t i = 0; i < s; i++) if ((i % w + i / w) & 1) cur[i] = 0;                          // darkened
        if (how == 3 || how == 4) { const int x0 = R() % w, y0 = R() % h, ww = 1 + R() % w, hh = 1 + R() % h; for (int y = y0; y < std::min(h, y0 + hh); y++) for (int x = x0; x < std::min(w, x0 + ww); x++) if (how == 3 || R() % 2) cur[(size_t)y * w + x] = (uint8_t)(R() % colors * 40); }
        if (how == 5) for (uint8_t& c : cur) c = (uint8_t)(R() % colors * 40);
        if (how == 6) for (int k = 0; k < 6; k++) { const int x0 = R() % w; for (int y = 0; y < h; y++) for (int x = x0; x < std::min(w, x0 + 9); x++) if (R() % 3) cur[(size_t)y * w + x] = 0; }
        if (how == 7) for (size_t i = 0; i < s; i++) if (R() % few == 0) cur[i] = 0;
        if (how == 8) { const int x = R() % 2 ? 0 : w - 1; for (int y = 0; y < h; y++) cur[(size_t)y * w + x] = (uint8_t)(R() % colors * 40); }
        Item a;
        const bool piece = R() % 4 == 0, whole = R() % 3 == 0;
        Put(a, w, h, letter, lost, over, expect, bg, letters, piece);
        a.look = std::make_shared<Look>(); a.look->d.ink = ink;
        std::vector<uint8_t> ka, kb;
        const uint64_t t0 = __rdtsc();
        const auto ra = Simple::Kept(a, cur.data(), w, ka, whole);
        const uint64_t t1 = __rdtsc();
        const auto rb = TextBox::Kept(a, cur.data(), w, kb, whole);
        const uint64_t t2 = __rdtsc();
        n++; kind[(int)ra]++; told[(int)ra] += (double)(t1 - t0); tnew[(int)ra] += (double)(t2 - t1); if ((int)ra == 2) area += (long)s;
        if ((int)ra != (int)rb || (ra == Simple::Still::Part && ka != kb)) { printf("FAIL round %d: %dx%d how %d: %d, was %d\n", round, w, h, how, (int)rb, (int)ra); return 1; }
    }
    printf("ok text boxes: %ld, the same as the simple version (nothing left %ld, not to be seen %ld, a part %ld, all %ld)\n", n, kind[0], kind[1], kind[2], kind[3]);
    printf("   a part: %.1f cycles for each pixel, the simple version %.1f\n", tnew[2] / area, told[2] / area);
    return kind[2] > n / 4 && (wide || kind[0] > n / 10) ? 0 : 1;      // enough of each kind
}
