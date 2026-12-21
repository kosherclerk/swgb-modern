#ifdef SWGBM_VK
layout(location = 0) out vec2 vUV;
#define VID gl_VertexIndex
#else
out vec2 vUV;
#define VID gl_VertexID
#endif
void main() {
    vec2 uv = vec2((VID << 1) & 2, VID & 2);
#ifdef SWGBM_VK
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
#else
    gl_Position = vec4(uv * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
#endif
    vUV = uv;
}
