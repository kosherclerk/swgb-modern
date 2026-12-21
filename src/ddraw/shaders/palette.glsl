#ifdef SWGBM_VK
layout(set = 0, binding = 0) uniform usampler2D IndexTex;
layout(set = 0, binding = 1) uniform sampler2D PaletteTex;
layout(location = 0) out vec4 outColor;
#define FRAGPOS ivec2(gl_FragCoord.xy)
#else
uniform usampler2D IndexTex;
uniform sampler2D PaletteTex;
uniform int frameH;
out vec4 outColor;
#define FRAGPOS ivec2(int(gl_FragCoord.x), frameH - 1 - int(gl_FragCoord.y))
#endif
void main() {
    uint idx = texelFetch(IndexTex, FRAGPOS, 0).r;
    outColor = vec4(texelFetch(PaletteTex, ivec2(int(idx), 0), 0).rgb, 1.0);
}
