// ---- Upscalers shared by all GPU renderers. HLSL spelling; the GLSL side maps
// it with macros. Px(p) = colour of a whole game pixel (clamped at the edges).
// p = position in game pixels.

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

float3 Upscale(int mode, float2 p) {
    if (mode == 4) return Bicubic(p);
    return Lanczos(p);   // 5
}
