#ifdef SWGBM_VK
layout(set = 0, binding = 0) uniform sampler2D FrameTex;
layout(push_constant) uniform PC { vec4 srcSize; vec4 dstSize; int filterMode; float sharpness; vec2 pad; vec4 uvRect; } pc;
#define srcSize pc.srcSize
#define dstSize pc.dstSize
#define filterMode pc.filterMode
#define sharpness pc.sharpness
#define uvRect pc.uvRect
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
#else
uniform sampler2D FrameTex;
uniform vec4 srcSize;
uniform vec4 dstSize;
uniform int filterMode;
uniform float sharpness;
uniform vec4 uvRect;
in vec2 vUV;
out vec4 outColor;
#endif

vec3 Px(vec2 p) {
    ivec2 q = clamp(ivec2(p), ivec2(0), ivec2(srcSize.xy) - 1);
#ifdef SWGBM_VK
    return texelFetch(FrameTex, q, 0).rgb;
#else
    // GL frame texture is stored bottom-up (rendered by pass 1)
    return texelFetch(FrameTex, ivec2(q.x, int(srcSize.y) - 1 - q.y), 0).rgb;
#endif
}
vec3 Lin(vec2 uv) {
#ifdef SWGBM_VK
    return textureLod(FrameTex, uv, 0.0).rgb;
#else
    return textureLod(FrameTex, vec2(uv.x, 1.0 - uv.y), 0.0).rgb;
#endif
}

#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define saturate(x) clamp(x, 0.0, 1.0)
#include "upscale.inc"
void main() {
    vec2 uv = uvRect.xy + vUV * uvRect.zw;
    if (filterMode == 0) { outColor = vec4(Px(floor(uv * srcSize.xy)), 1.0); return; }
    if (filterMode == 2) { outColor = vec4(Lin(uv), 1.0); return; }
    if (filterMode == 3) {   // pixel art: true scale, 1-pixel AA edges
        vec2 tx = uv * srcSize.xy;
        vec2 sc = dstSize.xy / (srcSize.xy * uvRect.zw);
        vec2 r = max(0.5 - 0.5 / max(sc, vec2(1.0)), vec2(0.0));
        vec2 d = fract(tx) - 0.5;
        vec2 g = (d - clamp(d, -r, r)) / max(1.0 - 2.0 * r, vec2(1e-4)) + 0.5;
        outColor = vec4(Lin((floor(tx) + g) * srcSize.zw), 1.0);
        return;
    }
    if (filterMode >= 4) { outColor = vec4(Upscale(filterMode, uv * srcSize.xy, srcSize.xy * uvRect.zw * dstSize.zw, sharpness), 1.0); return; }
    vec2 texel = uv * srcSize.xy;
    vec2 scale = max(floor(dstSize.xy / (srcSize.xy * uvRect.zw) + 0.001), vec2(1.0));
    vec2 fl = floor(texel);
    vec2 cd = fract(texel) - 0.5;
    vec2 rr = 0.5 - 0.5 / scale;
    vec2 f = (cd - clamp(cd, -rr, rr)) * scale + 0.5;
    outColor = vec4(Lin((fl + f) * srcSize.zw), 1.0);
}
