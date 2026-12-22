// The software renderer's pixel loops: scaling with the same formulas as the
// shaders (scale.glsl), and drawing the text layer over the picture.
#pragma once
#include "../renderer.h"
#include <algorithm>
#include <math.h>
#include <string.h>
#include <emmintrin.h>

namespace swgbm {

// Which two source pixels each output pixel lies between, and how far (0-256)
// it is towards the second.
struct ScaleAxis {
    std::vector<int> a, b;
    std::vector<uint16_t> w;
    bool whole = true;    // every output pixel is one source pixel
    bool twice = false;   // and every source pixel makes two

    void Build(int n, int src, float from, float to, Filter filter) {
        a.resize(n); b.resize(n); w.resize(n);
        whole = true;
        const double span = (double)(to - from) * src, scale = n / std::max(span, 1e-6);
        const double steps = filter == Filter::PixelArt ? std::max(scale, 1.0) : std::max(floor(scale + 0.001), 1.0);
        const double flat = 0.5 - 0.5 / steps;
        for (int i = 0; i < n; i++) {
            const double t = from * (double)src + (i + 0.5) * span / n, cell = floor(t);
            double p = t - 0.5;
            if (filter == Filter::Nearest) p = cell;
            else if (filter != Filter::Bilinear) {
                const double d = t - cell - 0.5;
                p = cell + (d - std::max(-flat, std::min(flat, d))) * steps;
            }
            const int at = (int)floor(p), f = (int)((p - at) * 256 + 0.5);
            a[i] = std::max(0, std::min(src - 1, at + (f == 256)));
            b[i] = std::max(0, std::min(src - 1, at + 1));
            w[i] = f == 256 || a[i] == b[i] ? 0 : (uint16_t)f;
            if (!w[i]) b[i] = a[i];
            else whole = false;
        }
        twice = whole && n == 2 * src && from == 0 && to == 1;
    }
    // Output [first, last) that uses source [s0, s1).
    void Uses(int s0, int s1, int& first, int& last) const {
        first = (int)(std::lower_bound(b.begin(), b.end(), s0) - b.begin());
        last = (int)(std::lower_bound(a.begin(), a.end(), s1) - a.begin());
    }
};

// Scales one row of colours across.
inline void ScaleRow(uint32_t* d, const uint32_t* s, const ScaleAxis& x, int x0, int x1) {
    if (x.whole) {
        int i = x0;
        if (x.twice) {   // 1920x1080 on a 4K screen
            if ((i & 1) && i < x1) *d++ = s[x.a[i++]];
            for (; i + 8 <= x1; i += 8, d += 8) {
                const __m128i v = _mm_loadu_si128((const __m128i*)(s + x.a[i]));
                _mm_storeu_si128((__m128i*)d, _mm_unpacklo_epi32(v, v));
                _mm_storeu_si128((__m128i*)(d + 4), _mm_unpackhi_epi32(v, v));
            }
        }
        for (; i < x1; i++) *d++ = s[x.a[i]];
        return;
    }
    const __m128i zero = _mm_setzero_si128();
    for (int i = x0; i < x1; i++, d++) {
        const int w = x.w[i];
        if (!w) { *d = s[x.a[i]]; continue; }
        const __m128i a = _mm_unpacklo_epi8(_mm_cvtsi32_si128((int)s[x.a[i]]), zero);
        const __m128i b = _mm_unpacklo_epi8(_mm_cvtsi32_si128((int)s[x.b[i]]), zero);
        const __m128i v = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(a, _mm_set1_epi16((short)(256 - w))), _mm_mullo_epi16(b, _mm_set1_epi16((short)w))), 8);
        *d = (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(v, v));
    }
}

// Mixes two rows; w (0-256) is the second's share.
inline void MixRows(uint32_t* d, const uint32_t* a, const uint32_t* b, int w, int n) {
    if (!w) { memcpy(d, a, (size_t)n * 4); return; }
    const __m128i zero = _mm_setzero_si128(), wa = _mm_set1_epi16((short)(256 - w)), wb = _mm_set1_epi16((short)w);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        const __m128i p = _mm_loadu_si128((const __m128i*)(a + i)), q = _mm_loadu_si128((const __m128i*)(b + i));
        const __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(p, zero), wa), _mm_mullo_epi16(_mm_unpacklo_epi8(q, zero), wb));
        const __m128i hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(p, zero), wa), _mm_mullo_epi16(_mm_unpackhi_epi8(q, zero), wb));
        _mm_storeu_si128((__m128i*)(d + i), _mm_packus_epi16(_mm_srli_epi16(lo, 8), _mm_srli_epi16(hi, 8)));
    }
    for (; i < n; i++) {
        uint32_t v = 0;
        for (int c = 0; c < 32; c += 8) v |= ((((a[i] >> c) & 255) * (256 - w) + ((b[i] >> c) & 255) * w) >> 8) << c;
        d[i] = v;
    }
}

// Draws a row of premultiplied colours over a row of the picture; false if the
// row is empty.
inline bool BlendRow(uint32_t* d, const uint32_t* s, int n) {
    const __m128i zero = _mm_setzero_si128(), full = _mm_set1_epi16(255), half = _mm_set1_epi16(128);
    auto under = [&](__m128i px, __m128i top) {   // px * (255 - alpha of top) / 255
        const __m128i a = _mm_shufflehi_epi16(_mm_shufflelo_epi16(top, 0xFF), 0xFF);
        const __m128i v = _mm_add_epi16(_mm_mullo_epi16(px, _mm_sub_epi16(full, a)), half);
        return _mm_srli_epi16(_mm_add_epi16(v, _mm_srli_epi16(v, 8)), 8);
    };
    bool drawn = false;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        const __m128i t = _mm_loadu_si128((const __m128i*)(s + i));
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(t, zero)) == 0xFFFF) continue;
        drawn = true;
        const __m128i p = _mm_loadu_si128((const __m128i*)(d + i));
        const __m128i lo = under(_mm_unpacklo_epi8(p, zero), _mm_unpacklo_epi8(t, zero));
        const __m128i hi = under(_mm_unpackhi_epi8(p, zero), _mm_unpackhi_epi8(t, zero));
        _mm_storeu_si128((__m128i*)(d + i), _mm_adds_epu8(t, _mm_packus_epi16(lo, hi)));
    }
    for (; i < n; i++) {
        if (!s[i]) continue;
        drawn = true;
        const __m128i t = _mm_cvtsi32_si128((int)s[i]);
        const __m128i v = under(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)d[i]), zero), _mm_unpacklo_epi8(t, zero));
        d[i] = (uint32_t)_mm_cvtsi128_si32(_mm_adds_epu8(t, _mm_packus_epi16(v, v)));
    }
    return drawn;
}

} // namespace swgbm
