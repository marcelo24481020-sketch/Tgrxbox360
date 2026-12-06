#version 450
// rcp.vert — vertex shader of the TGR Xenos renderer (v0).
// Vertices already arrive in clip space (RdrVtx x/w, y/w in -1..1), so this
// is a passthrough, except for the Y flip: N64 clip space is Y-up, the
// Xenos framebuffer is Y-down. TODO: confirm the flip on the first Xenia
// capture (if the picture is upside down, remove the minus).
//
// The Push block is declared here (same as in rcp.frag) so the constants the
// C++ side uploads are visible in both stages; the vertex stage uses none
// of it.
struct Tile {
    vec4 org;
    ivec4 size;
    ivec4 wrap;
    ivec4 cl;
};
layout(push_constant) uniform Push {
    ivec4 cc[4];
    vec4 prim;
    vec4 env;
    vec4 fog;
    vec4 blendc;
    float plod;
    float scale;
    float k4;
    float k5;
    float pad0;
    float pad1;
    int cycle;
    int filt;
    int fog_blend;
    int alpha_cmp;
    int ntex;
    int balpha;
    int lodn;
    int seed;
    vec2 fb;
    Tile tile[2];
} u;

layout(location = 0) in vec4 a_pos;
layout(location = 1) in vec2 a_st;
layout(location = 2) in vec4 a_rgba;
out vec2 v_st;
out vec4 v_rgba;
void main()
{
    gl_Position = vec4(a_pos.x, -a_pos.y, a_pos.z, a_pos.w);
    v_st = a_st;
    v_rgba = a_rgba;
}
