// Which pixels of a text's box are still the text's (Kept), and the pixel rows that the text
// layer works with. Apart from textoverlay.cpp so that tools/test/textkept.cpp can compare it
// with a simple version. Item: see textoverlay.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace swgbm { namespace TextBox {

// Pixel rows. Texts are copied and compared in every frame, so these have no
// branches: the compiler makes 16 pixels at a time of them.
// (Written with ?: the compiler loads only one of the two, and does one at a time.)
inline uint8_t Pick(bool first, uint8_t a, uint8_t b) { return first ? a : b; }
inline void PutWhere(const uint8_t* __restrict m, uint8_t* __restrict d, const uint8_t* __restrict s, int n) {
    for (int i = 0; i < n; i++) d[i] = Pick(m[i], s[i], d[i]);
}
// A new text (mask m) over an earlier one. keep: 1 where that is still there.
// What is under the new letters is what was under the earlier text's (l, ob):
inline void Uncover(const uint8_t* __restrict m, const uint8_t* __restrict keep, const uint8_t* __restrict l, uint8_t* __restrict inherited,
             uint8_t* __restrict bg, const uint8_t* __restrict ob, int n) {
    for (int i = 0; i < n; i++) {
        const uint8_t take = (m[i] != 0) & keep[i] & l[i] & (inherited[i] ^ 1);
        bg[i] = Pick(take, ob[i], bg[i]);
        inherited[i] |= take;
    }
}
inline void Clear(const uint8_t* __restrict m, uint8_t* __restrict l, int n) {
    for (int i = 0; i < n; i++) l[i] &= m[i] == 0;
}
// ...the earlier text's expected content is the new pixels there (over: in another colour)...
inline void Follow(const uint8_t* __restrict m, const uint8_t* __restrict keep, const uint8_t* __restrict after, uint8_t* __restrict expect,
            uint8_t* __restrict over, uint8_t ink, int n) {
    for (int i = 0; i < n; i++) {
        const uint8_t hit = (m[i] != 0) & keep[i];
        expect[i] = Pick(hit, after[i], expect[i]);
        over[i] = Pick(hit, after[i] != ink, over[i]);
    }
}
// ...and where it was no longer there, it is lost for good.
inline void Lose(const uint8_t* __restrict m, const uint8_t* __restrict keep, uint8_t* __restrict lost, int n) {
    for (int i = 0; i < n; i++) lost[i] |= (m[i] != 0) & (keep[i] ^ 1);
}
// The picture under copied letters (m: 2 = b has it, else it was there before).
inline void Under(const uint8_t* __restrict m, uint8_t* __restrict d, const uint8_t* __restrict b, const uint8_t* __restrict before, int n) {
    for (int i = 0; i < n; i++) d[i] = Pick(m[i] == 2, b[i], Pick(m[i], before[i], d[i]));
}
inline void Known(const uint8_t* __restrict m, uint8_t* __restrict bg, uint8_t* __restrict inherited, const uint8_t* __restrict known, int n) {
    for (int i = 0; i < n; i++) { bg[i] = Pick(m[i] >= 2, known[i], bg[i]); inherited[i] = m[i] >= 2; }
}
// A copied text's letters: 2, or 1 where the picture under them is transparent.
inline void CopyMask(const uint8_t* __restrict l, const uint8_t* __restrict b, uint8_t* __restrict m, uint8_t keyed, uint8_t lo, uint8_t hi, int n) {
    for (int i = 0; i < n; i++) m[i] = Pick(l[i], 2 - (keyed & (b[i] >= lo) & (b[i] <= hi)), 0);
}
inline bool Any(const uint8_t* m, int n) {
    uint8_t some = 0;
    for (int i = 0; i < n; i++) some |= m[i];
    return some != 0;
}
inline bool AnyEqual(const uint8_t* __restrict l, const uint8_t* __restrict a, const uint8_t* __restrict b, int n) {   // where l is 1
    uint8_t some = 0;
    for (int i = 0; i < n; i++) some |= l[i] & (a[i] == b[i]);
    return some != 0;
}
inline int Count(const uint8_t* m, size_t n) {   // of a mask of ones
    int c = 0;
    for (size_t i = 0; i < n; i++) c += m[i];
    return c;
}

// The redrawn letters have their font's own spacing: in a long line they can be
// several pixels away from the game's, in what is a gap between its words. So what
// is unchanged all the way from one part that is still there to the next (or to the
// end of the box) belongs to the text too, also letters of which too little is left
// to tell by themselves; and the gap goes on a little above and below (beside a tall
// letter).
template <class Item> void Bridge(const Item& it, const std::vector<uint8_t>& equal, std::vector<uint8_t>& keep) {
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
    static std::vector<uint8_t> left;        // how far it still goes on, for each column
    for (int down = 0; down < 2; down++) {
        left.assign(w, 0);
        for (int n = 0; n < h; n++) {
            const size_t row = (size_t)(down ? n : h - 1 - n) * w;
            uint8_t* __restrict g = &gap[row]; uint8_t* __restrict l = left.data();
            const uint8_t* __restrict k = &keep[row]; const uint8_t* __restrict e = &equal[row]; const uint8_t* __restrict t = &it.letter[row];
            for (int x = 0; x < w; x++) {
                const uint8_t on = (l[x] != 0) & (k[x] == 0) & (e[x] != 0) & (t[x] == 0) & (g[x] != 1);
                l[x] = Pick(g[x] == 1, 4, Pick(on, l[x] - 1, 0));
                g[x] = Pick(on, 2, g[x]);
            }
        }
    }
    for (size_t i = 0; i < keep.size(); i++) keep[i] |= gap[i] != 0;
}

// Which pixels of a text's box (cur, row pitch cp) are still the text's?
// Returns All when nothing changed, None when no letter is left, else Part with
// keep[] = 1 for them. A single pixel can match by chance (the black of a shadow
// and of unexplored map), so it starts from letter pixels whose whole
// surroundings are as drawn. A letter in the colour of the picture under it (an
// outline over unexplored map) proves nothing by itself: it counts beside a
// later text's pixels (the text it outlines). From there it goes on over matching pixels: along
// the letters, and up to 3 px into the picture around them (where the redrawn
// letters may reach).
enum class Still { None, Unseen, Part, All };   // Unseen: unchanged, but an outline on its own colour with no text over it (yet)
// What is left of a text counts only while it has some letter pixels. A single black one
// matches every black line of the panel. The game copies what is under the cursor to and fro,
// so such a rest was found again wherever the cursor went: 2800 of them after 45 minutes,
// and 20 pictures per second. (whole: the caller knows that nothing is missing.)
constexpr int kFewest = 12;
// Is every letter pixel, with the eight around it, still as it was drawn?
template <class Item> bool Untouched(const Item& it, const uint8_t* cur, int cp) {
    const int w = it.w, h = it.h;
    for (int y = 0; y < h; y++) {
        const uint8_t* row = &it.letter[(size_t)y * w];
        for (const uint8_t* l = row; (l = (const uint8_t*)memchr(l, 1, row + w - l)); ) {
            const int x = (int)(l++ - row);
            for (int yy = y ? y - 1 : 0; yy <= y + 1 && yy < h; yy++)
                for (int xx = x ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) {
                    const size_t i = (size_t)yy * w + xx;
                    if (cur[(size_t)yy * cp + xx] != it.expect[i] || (!it.lost.empty() && it.lost[i])) return false;
                }
            if (l == row + w) break;
        }
    }
    return true;
}
// Only the first or the last column of the box has changed? Then all others are still the text's
// (keep). In Expanding Fronts' technology tree, the strip that is drawn after scrolling is a column
// wider than the way the picture was moved. A name's end that came in just before has often only two
// or three pixels beside that column. Not recognized, they counted as the picture under the whole
// name that is drawn next, and white dots stayed. (few: then nothing else may be missing.)
template <class Item> bool SideChanged(const Item& it, const uint8_t* cur, int cp, std::vector<uint8_t>& keep, bool few) {
    const int w = it.w, h = it.h;
    if (w < 3 || !it.look->d.ink) return false;       // black ones are found by chance
    for (int left = 1; left >= 0; left--) {
        bool same = true;
        for (int y = 0; y < h && same; y++) same = !memcmp(cur + (size_t)y * cp + left, &it.expect[(size_t)y * w + left], w - 1);
        if (!same) continue;
        keep.assign((size_t)w * h, 1);
        for (int y = 0; y < h; y++) keep[(size_t)y * w + (left ? 0 : w - 1)] = 0;
        bool seen = false;
        for (size_t i = 0; i < keep.size(); i++) {
            if (!it.lost.empty() && it.lost[i]) { if (few && keep[i]) return false; keep[i] = 0; }
            seen = seen || (keep[i] && it.letter[i] && it.bg[i] != it.expect[i]);
        }
        return seen;
    }
    return false;
}
template <class Item> Still Kept(const Item& it, const uint8_t* cur, int cp, std::vector<uint8_t>& keep, bool whole = false) {
    const int w = it.w, h = it.h;
    const bool rest = !whole && (it.piece || !it.lost.empty());
    // A name in the technology tree that comes in at the edge brings its end first, often a few
    // pixels. Such a piece counts as long as all its letters and what is right beside them are as
    // drawn. What is left of a text that something covers has a gap there.
    const bool few = rest && it.letters < kFewest;
    if (few && (!it.look->d.ink || !Untouched(it, cur, cp))) return SideChanged(it, cur, cp, keep, true) ? Still::Part : Still::None;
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
    if (SideChanged(it, cur, cp, keep, few)) return Still::Part;
    // The game clears a small surface and draws its text there again in every frame:
    // then no letter pixel is as drawn, and that is quickly seen.
    bool some = false;
    for (int y = 0; y < h && !some; y++) some = AnyEqual(&it.letter[(size_t)y * w], cur + (size_t)y * cp, &it.expect[(size_t)y * w], w);
    if (!some) return Still::None;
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
    static std::vector<uint8_t> starts;
    starts.resize((size_t)w * h);
    static std::vector<uint8_t> hit;
    hit.resize(w);
    for (int y = 0; y < h; y++) {
        const uint8_t* __restrict a = &fine[(size_t)y * fw];
        const uint8_t* __restrict b = a + fw;
        const uint8_t* __restrict c = b + fw;
        const uint8_t* __restrict q = &equal[(size_t)y * w];
        const uint8_t* __restrict l = &it.letter[(size_t)y * w];
        uint8_t* __restrict o = &starts[(size_t)y * w];
        for (int x = 0; x < w; x++) {
            o[x] = l[x] & q[x] & a[x] & a[x + 1] & a[x + 2] & b[x] & b[x + 2] & c[x] & c[x + 1] & c[x + 2];
        }
    }
    if (!memchr(starts.data(), 1, starts.size())) return Still::None;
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
    // How many pixels around each one have changed, and how many of these are black now?
    static std::vector<uint8_t> other, black, vis, reach, threeO, threeB;
    const size_t fn = (size_t)fw * (h + 2);
    other.assign(fn, 0); black.assign(fn, 0); vis.assign(fn, 0); reach.assign(fn, 0); threeO.assign(fn, 0); threeB.assign(fn, 0);
    for (int y = 0; y < h; y++) {
        const uint8_t* __restrict c = cur + (size_t)y * cp;
        const uint8_t* __restrict q = &equal[(size_t)y * w];
        uint8_t* __restrict o = &threeO[(size_t)(y + 1) * fw];
        uint8_t* __restrict b = &threeB[(size_t)(y + 1) * fw];
        for (int x = 0; x < w; x++) hit[x] = q[x] ^ 1;
        const uint8_t* d = hit.data();
        for (int x = 0; x < w; x++) o[x] = d[x];                      // the sum of three beside each other
        for (int x = 0; x < w; x++) o[x + 1] += d[x];
        for (int x = 0; x < w; x++) o[x + 2] += d[x];
        for (int x = 0; x < w; x++) hit[x] &= c[x] == 0;
        for (int x = 0; x < w; x++) b[x] = d[x];
        for (int x = 0; x < w; x++) b[x + 1] += d[x];
        for (int x = 0; x < w; x++) b[x + 2] += d[x];
    }
    // Which pixels may belong to the text? Those as drawn. But a letter's pixel with most
    // around it changed is a stroke that matches by chance, and so is a black one beside
    // black (an outline on empty map). reach: 5 = may, 0 = may not.
    const uint8_t free = dimmed;
    for (int y = 0; y < h; y++) {
        const size_t at = (size_t)(y + 1) * fw, row = (size_t)y * w;
        for (std::vector<uint8_t>* v : {&other, &black}) {
            const uint8_t* __restrict s = (v == &other ? threeO : threeB).data() + at - fw;
            uint8_t* __restrict o = v->data() + at;
            for (int x = 0; x < fw; x++) o[x] = s[x] + s[x + fw] + s[x + 2 * fw];
        }
        const uint8_t* __restrict o = &other[at + 1]; const uint8_t* __restrict b = &black[at + 1];
        const uint8_t* __restrict q = &equal[row]; const uint8_t* __restrict l = &it.letter[row];
        const uint8_t* __restrict e = &it.expect[row]; const uint8_t* __restrict g = &it.bg[row];
        uint8_t* __restrict v = &vis[at + 1]; uint8_t* __restrict r = &reach[at + 1];
        for (int x = 0; x < w; x++) {
            v[x] = l[x] & (g[x] != e[x]);
            r[x] = Pick(q[x] & ((l[x] ^ 1) | free | ((o[x] <= 4) & ((e[x] != 0) | (b[x] <= 1)))), 5, 0);
        }
    }
    // Which of the starts are surely the text's? reach becomes 1 there.
    static std::vector<uint8_t> same, content, later, beside, near3;
    same.assign(fn, 0); content.resize(fn); later.assign(fn, 0); beside.assign(fn, 0); near3.assign(fn, 0);
    for (int y = 0; y < h; y++) {
        const size_t at = (size_t)(y + 1) * fw + 1, row = (size_t)y * w;
        memcpy(&same[at], &equal[row], w); memcpy(&content[at], &it.expect[row], w);
        if (!it.over.empty()) for (int x = 0; x < w; x++) later[at + x] = it.over[row + x] & equal[row + x];
    }
    static std::vector<uint8_t> proof, text;
    proof.resize(w); text.resize(w);
    const int around[8] = {-fw - 1, -fw, -fw + 1, -1, 1, fw - 1, fw, fw + 1};
    for (int y = 0; y < h; y++) {
        const size_t at = (size_t)(y + 1) * fw + 1;
        uint8_t* __restrict s = &starts[(size_t)y * w];
        if (!memchr(s, 1, w)) continue;
        uint8_t* __restrict p = proof.data(); uint8_t* __restrict q = text.data();
        const uint8_t* __restrict e = &content[at];
        memset(p, 0, w); memset(q, 0, w);
        for (const int step : around) {
            const uint8_t* __restrict n = &same[at + step]; const uint8_t* __restrict c = &content[at + step]; const uint8_t* __restrict o = &later[at + step];
            for (int x = 0; x < w; x++) { p[x] += n[x] & (c[x] != e[x]); q[x] |= o[x]; }
        }
        const uint8_t* __restrict o = &later[at]; const uint8_t* __restrict d = &other[at]; const uint8_t* __restrict v = &vis[at];
        uint8_t* __restrict r = &reach[at];
        // the game darkens boxes and fog by blacking out every other pixel (d)
        for (int x = 0; x < w; x++) {
            const uint8_t sure = s[x] & (free | (((d[x] == 0) | (e[x] != 0)) & (d[x] <= 4) & Pick(v[x], p[x] >= 3, q[x] | o[x])));
            r[x] = Pick(sure, 1, r[x]);
        }
    }
    // From there it goes on over all that may be: along the letters, and up to 3 pixels from
    // them. reach becomes the distance to the letters + 1. At first whole rows at a time: most
    // letters are found above, so that only the picture around them is missing...
    static std::vector<int> todo[4];
    for (int level = 1; level <= 4; level++) {    // 4: letters that are now beside something found
        for (int y = 0; y < h; y++) {
            const uint8_t* __restrict r = &reach[(size_t)(y + 1) * fw]; uint8_t* __restrict m = &beside[(size_t)(y + 1) * fw];
            if (level < 4) for (int x = 0; x < fw; x++) m[x] = r[x] == level;
            else for (int x = 0; x < fw; x++) m[x] = (uint8_t)(r[x] - 1) < 4;
            uint8_t* __restrict three = &near3[(size_t)(y + 1) * fw];
            for (int x = 1; x <= w; x++) three[x] = m[x - 1] | m[x] | m[x + 1];
        }
        for (int y = 0; y < h; y++) {
            const size_t at = (size_t)(y + 1) * fw;
            const uint8_t* __restrict m = &near3[at - fw];
            const uint8_t* __restrict v = &vis[at]; uint8_t* __restrict r = &reach[at];
            if (level < 4) { for (int x = 1; x <= w; x++) r[x] = Pick((m[x] | m[x + fw] | m[x + 2 * fw]) & (v[x] ^ 1) & (r[x] == 5), level + 1, r[x]); continue; }
            uint8_t more = 0;
            uint8_t* __restrict o = &beside[at];
            for (int x = 1; x <= w; x++) more |= o[x] = (m[x] | m[x + fw] | m[x + 2 * fw]) & v[x] & (r[x] == 5);
            if (more) for (int x = 1; x <= w; x++) if (o[x]) todo[0].push_back((int)at + x);
        }
    }
    for (const int i : todo[0]) reach[i] = 1;
    for (int d = 0; d < 4;) {                     // ...then the rest one by one, the nearest first
        if (todo[d].empty()) { d++; continue; }
        const int from = todo[d].back();
        todo[d].pop_back();
        if (reach[from] != d + 1) continue;
        bool letter = false;
        for (const int step : around) {
            const int n = from + step, to = vis[n] ? 0 : d + 1;
            if (reach[n] <= to + 1) continue;
            reach[n] = (uint8_t)(to + 1);
            todo[to].push_back(n);
            letter |= !to;
        }
        if (letter) d = 0;
    }
    keep.resize((size_t)w * h);
    int n = 0;                                    // letter pixels found
    for (int y = 0; y < h; y++) {
        const uint8_t* __restrict r = &reach[(size_t)(y + 1) * fw + 1];
        const uint8_t* __restrict l = &it.letter[(size_t)y * w];
        uint8_t* __restrict k = &keep[(size_t)y * w];
        for (int x = 0; x < w; x++) { k[x] = (uint8_t)(r[x] - 1) < 4; n += k[x] & l[x]; }
    }
    if (!memchr(keep.data(), 1, keep.size())) return Still::None;
    if (((rest && !few) || !it.look->d.ink) && n < kFewest) return Still::None;   // a few pixels are found by chance, most of all black ones
    Bridge(it, equal, keep);
    return Still::Part;
}

}}
