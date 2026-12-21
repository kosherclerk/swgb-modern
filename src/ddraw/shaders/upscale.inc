// ---- Upscalers shared by all GPU renderers. HLSL spelling; the GLSL side maps
// it with macros. Px(p) = colour of a whole game pixel (clamped at the edges).
// p = position in game pixels, scale = screen pixels per game pixel.

// Catmull-Rom weights of the four pixels around a position
float4 CubicW(float t) {
    float t2 = t * t, t3 = t2 * t;
    return float4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1.0, -1.5 * t3 + 2.0 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2);
}
float3 Bicubic(float2 p) {
    float2 b = floor(p - 0.5), f = p - 0.5 - b;
    float4 wx = CubicW(f.x), wy = CubicW(f.y);
    float3 sum = float3(0.0, 0.0, 0.0);
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) sum += Px(b + float2(float(x) - 1.0, float(y) - 1.0)) * wx[x] * wy[y];
    return saturate(sum);
}

float Lanczos3W(float x) {
    x = abs(x);
    if (x < 1e-4) return 1.0;
    if (x >= 3.0) return 0.0;
    float a = 3.14159265 * x;
    return 3.0 * sin(a) * sin(a / 3.0) / (a * a);
}
// Lanczos over 6x6 pixels, held within the four nearest ones (no halos)
float3 Lanczos(float2 p) {
    float2 b = floor(p - 0.5), f = p - 0.5 - b;
    float3 sum = float3(0.0, 0.0, 0.0), lo = float3(1.0, 1.0, 1.0), hi = float3(0.0, 0.0, 0.0);
    float total = 0.0;
    for (int y = -2; y <= 3; y++) {
        float wy = Lanczos3W(float(y) - f.y);
        for (int x = -2; x <= 3; x++) {
            float w = wy * Lanczos3W(float(x) - f.x);
            float3 c = Px(b + float2(float(x), float(y)));
            sum += c * w; total += w;
            if (x >= 0 && x <= 1 && y >= 0 && y <= 1) { lo = min(lo, c); hi = max(hi, c); }
        }
    }
    return clamp(sum / total, lo, hi);
}

// AMD FidelityFX Super Resolution 1 (MIT licence), its algorithm written for
// single pixel reads. Edge-adaptive upscale (EASU): a Lanczos-like kernel
// turned and stretched along the edge found in the 12 nearest pixels.
void EasuSet(inout float2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
    float dirX = d - b, lenX = max(abs(d - c), abs(c - b));
    lenX = saturate(abs(dirX) / max(lenX, 1e-5));
    float dirY = e - a, lenY = max(abs(e - c), abs(c - a));
    lenY = saturate(abs(dirY) / max(lenY, 1e-5));
    dir += float2(dirX, dirY) * w;
    len += (lenX * lenX + lenY * lenY) * w;
}
void EasuTap(inout float3 sum, inout float total, float2 off, float2 dir, float2 len, float lob, float clp, float3 c) {
    float2 v = float2(dot(off, dir), dot(off, float2(-dir.y, dir.x))) * len;
    float d2 = min(dot(v, v), clp);
    float wb = 0.4 * d2 - 1.0, wa = lob * d2 - 1.0;
    wb = 1.5625 * wb * wb - 0.5625;
    float w = wb * wa * wa;
    sum += c * w; total += w;
}
float L2(float3 c) { return c.g + 0.5 * (c.r + c.b); }
float3 Easu(float2 p) {
    float2 q = floor(p - 0.5), f = p - 0.5 - q;
    float3 cb = Px(q + float2(0.0, -1.0)), cc = Px(q + float2(1.0, -1.0));
    float3 ce = Px(q + float2(-1.0, 0.0)), cf = Px(q), cg = Px(q + float2(1.0, 0.0)), ch = Px(q + float2(2.0, 0.0));
    float3 ci = Px(q + float2(-1.0, 1.0)), cj = Px(q + float2(0.0, 1.0)), ck = Px(q + float2(1.0, 1.0)), cl = Px(q + float2(2.0, 1.0));
    float3 cn = Px(q + float2(0.0, 2.0)), co = Px(q + float2(1.0, 2.0));
    float b = L2(cb), c = L2(cc), e = L2(ce), ff = L2(cf), g = L2(cg), h = L2(ch), i = L2(ci), j = L2(cj), k = L2(ck), l = L2(cl), n = L2(cn), o = L2(co);
    float2 dir = float2(0.0, 0.0);
    float len = 0.0;
    EasuSet(dir, len, (1.0 - f.x) * (1.0 - f.y), b, e, ff, g, j);
    EasuSet(dir, len, f.x * (1.0 - f.y), c, ff, g, h, k);
    EasuSet(dir, len, (1.0 - f.x) * f.y, ff, i, j, k, n);
    EasuSet(dir, len, f.x * f.y, g, j, k, l, o);
    float d2 = dot(dir, dir);
    if (d2 < 1.0 / 32768.0) dir = float2(1.0, 0.0); else dir = dir / sqrt(d2);
    len = len * 0.5; len = len * len;
    float stretch = 1.0 / max(abs(dir.x), abs(dir.y));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 - 0.29 * len, clp = 1.0 / lob;
    float3 sum = float3(0.0, 0.0, 0.0);
    float total = 0.0;
    EasuTap(sum, total, float2(0.0, -1.0) - f, dir, len2, lob, clp, cb); EasuTap(sum, total, float2(1.0, -1.0) - f, dir, len2, lob, clp, cc);
    EasuTap(sum, total, float2(-1.0, 1.0) - f, dir, len2, lob, clp, ci); EasuTap(sum, total, float2(0.0, 1.0) - f, dir, len2, lob, clp, cj);
    EasuTap(sum, total, float2(0.0, 0.0) - f, dir, len2, lob, clp, cf); EasuTap(sum, total, float2(-1.0, 0.0) - f, dir, len2, lob, clp, ce);
    EasuTap(sum, total, float2(1.0, 1.0) - f, dir, len2, lob, clp, ck); EasuTap(sum, total, float2(2.0, 1.0) - f, dir, len2, lob, clp, cl);
    EasuTap(sum, total, float2(2.0, 0.0) - f, dir, len2, lob, clp, ch); EasuTap(sum, total, float2(1.0, 0.0) - f, dir, len2, lob, clp, cg);
    EasuTap(sum, total, float2(1.0, 2.0) - f, dir, len2, lob, clp, co); EasuTap(sum, total, float2(0.0, 2.0) - f, dir, len2, lob, clp, cn);
    return clamp(sum / total, min(min(cf, cg), min(cj, ck)), max(max(cf, cg), max(cj, ck)));
}
// Contrast-limited sharpening (RCAS) of the picture's own next screen pixels
float3 Rcas(float3 e, float3 b, float3 d, float3 f, float3 h, float amount) {
    float3 mn = min(min(b, d), min(f, h)), mx = max(max(b, d), max(f, h));
    float3 hitMin = min(mn, e) / max(4.0 * mx, 1e-4), hitMax = (1.0 - max(mx, e)) / min(4.0 * mn - 4.0, -1e-4);
    float3 lobes = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(lobes.r, max(lobes.g, lobes.b)), 0.0)) * amount;
    return saturate(((b + d + f + h) * lobe + e) / (4.0 * lobe + 1.0));
}

// xBR level 2 (after Hyllian's shader, MIT licence): finds the diagonal edge
// that cuts a pixel's corner and fills the corner with the colour behind it.
float Dist(float3 a, float3 b) {
    float3 d = a - b;
    float y = dot(d, float3(0.299, 0.587, 0.114));
    return 48.0 * abs(y) + 7.0 * abs(0.5 * (d.b - y)) + 6.0 * abs(0.5 * (d.r - y));
}
bool Same(float3 a, float3 b) { return Dist(a, b) < 3.0; }
float3 Xbr(float2 p, float scale) {
    float2 q = floor(p), f = p - q - 0.5;
    float3 E = Px(q), res = E;
    // a dither pattern (the fog's checkerboard): neighbours alike, the pixel not
    float3 nb = Px(q + float2(0.0, -1.0));
    if (!Same(E, nb) && Same(nb, Px(q + float2(0.0, 1.0))) && Same(nb, Px(q + float2(1.0, 0.0))) && Same(nb, Px(q + float2(-1.0, 0.0)))) return E;
    float best = 0.0, aa = 0.5 / max(scale, 1.0);
    float2 r = float2(1.0, 0.0), dn = float2(0.0, 1.0);   // right and down, turned for each corner
    for (int n = 0; n < 4; n++) {
        float x = dot(f, r) + 0.5, y = dot(f, dn) + 0.5;
        if (x + y > 1.0 - aa * 2.0) {
            float3 B = Px(q - dn), C = Px(q + r - dn), D = Px(q - r), F = Px(q + r), G = Px(q - r + dn), H = Px(q + dn), I = Px(q + r + dn);
            float3 F4 = Px(q + 2.0 * r), I4 = Px(q + 2.0 * r + dn), H5 = Px(q + 2.0 * dn), I5 = Px(q + r + 2.0 * dn);
            float along = Dist(E, C) + Dist(E, G) + Dist(I, F4) + Dist(I, H5) + 4.0 * Dist(H, F);
            float across = Dist(H, D) + Dist(H, I5) + Dist(F, I4) + Dist(F, B) + 4.0 * Dist(E, I);
            bool corner = (!Same(F, B) && !Same(F, C)) || (!Same(H, D) && !Same(H, G)) ||
                          (Same(E, I) && ((!Same(F, F4) && !Same(F, I4)) || (!Same(H, H5) && !Same(H, I5)))) || Same(E, G) || Same(E, C);
            if (along < across && Dist(E, F) > 0.0 && Dist(E, H) > 0.0 && corner) {
                float fg = Dist(F, G), hc = Dist(H, C);
                float w = smoothstep(1.5 - aa, 1.5 + aa, x + y);
                if (2.0 * fg <= hc && Dist(E, G) > 0.0 && Dist(D, G) > 0.0) w = max(w, smoothstep(1.0 - aa, 1.0 + aa, 0.5 * x + y));
                if (fg >= 2.0 * hc && Dist(E, C) > 0.0 && Dist(B, C) > 0.0) w = max(w, smoothstep(1.0 - aa, 1.0 + aa, x + 0.5 * y));
                float3 to = Dist(E, F) <= Dist(E, H) ? F : H;
                float change = w * (Dist(E, to) + 0.001);
                if (change > best) { best = change; res = lerp(E, to, w); }
            }
        }
        float2 old = r; r = dn; dn = -old;
    }
    return res;
}

// px = one screen pixel in game pixels
float3 Upscale(int mode, float2 p, float2 px, float amount) {
    if (mode == 4) return Bicubic(p);
    if (mode == 5) return Lanczos(p);
    if (mode == 6) {
        float3 e = Easu(p);
        amount *= 0.6;      // more draws maze patterns into grass and water
        if (amount <= 0.0) return e;
        return Rcas(e, Easu(p - float2(0.0, px.y)), Easu(p - float2(px.x, 0.0)), Easu(p + float2(px.x, 0.0)), Easu(p + float2(0.0, px.y)), amount);
    }
    return lerp(Xbr(p, 1.0 / px.x), Easu(p), 0.5);        // 7: xBR's clean edges with FSR's shading
}
