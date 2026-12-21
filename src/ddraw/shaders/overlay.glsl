#ifdef SWGBM_VK
layout(set = 0, binding = 0) uniform sampler2D OverlayTex;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
#else
uniform sampler2D OverlayTex;
in vec2 vUV;
out vec4 outColor;
#endif
void main() { outColor = textureLod(OverlayTex, vUV, 0.0); }
