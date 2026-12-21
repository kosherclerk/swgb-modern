Texture2D<uint>   IndexTex   : register(t0);
Texture2D<float4> PaletteTex : register(t1);
Texture2D<float4> FrameTex   : register(t2);
SamplerState LinearSamp      : register(s0);

cbuffer ScaleCB : register(b0) {
    float4 srcSize;   // w,h,1/w,1/h
    float4 dstSize;
    int    filterMode;
    float  sharpness;
    float2 pad;
    float4 uvRect;    // source rectangle (u0, v0, width, height)
};

struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}

float4 PSPalette(VSOut i) : SV_Target {
    int2 p = int2(i.pos.xy);
    uint idx = IndexTex.Load(int3(p, 0));
    return float4(PaletteTex.Load(int3(idx, 0, 0)).rgb, 1);
}

float3 Px(float2 p) { // fetch texel by integer coordinate with clamping
    int2 q = clamp(int2(p), int2(0, 0), int2(srcSize.xy) - 1);
    return FrameTex.Load(int3(q, 0)).rgb;
}

// Overlay layer (videos, HD text, HD menus): premultiplied BGRA, drawn with
// blend ONE / INV_SRC_ALPHA into the overlay's rectangle.
Texture2D<float4> OverlayTex : register(t3);
float4 PSOverlay(VSOut i) : SV_Target {
    return OverlayTex.SampleLevel(LinearSamp, i.uv, 0);
}

#include "upscale.inc"
float4 PSScale(VSOut i) : SV_Target {
    float2 uv = uvRect.xy + i.uv * uvRect.zw;
    if (filterMode == 0) return float4(Px(floor(uv * srcSize.xy)), 1);
    if (filterMode == 2) return float4(FrameTex.SampleLevel(LinearSamp, uv, 0).rgb, 1);
    if (filterMode == 3) {   // pixel art: true scale, 1-pixel AA edges
        float2 tx = uv * srcSize.xy;
        float2 sc = dstSize.xy / (srcSize.xy * uvRect.zw);
        float2 r = max(0.5 - 0.5 / max(sc, 1.0), 0.0);
        float2 d = frac(tx) - 0.5;
        float2 g = (d - clamp(d, -r, r)) / max(1.0 - 2.0 * r, 1e-4) + 0.5;
        return float4(FrameTex.SampleLevel(LinearSamp, (floor(tx) + g) * srcSize.zw, 0).rgb, 1);
    }
    if (filterMode >= 4) return float4(Upscale(filterMode, uv * srcSize.xy, srcSize.xy * uvRect.zw * dstSize.zw, sharpness), 1);
    // sharp bilinear
    float2 texel = uv * srcSize.xy;
    float2 scale = max(floor(dstSize.xy / (srcSize.xy * uvRect.zw) + 0.001), 1.0);   // + epsilon: GPU division is approximate
    float2 fl = floor(texel);
    float2 cd = frac(texel) - 0.5;
    float2 rr = 0.5 - 0.5 / scale;
    float2 f = (cd - clamp(cd, -rr, rr)) * scale + 0.5;
    return float4(FrameTex.SampleLevel(LinearSamp, (fl + f) * srcSize.zw, 0).rgb, 1);
}
