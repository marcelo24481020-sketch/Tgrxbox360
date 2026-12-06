#version 450
// rcp.frag — pixel shader of the TGR Xenos renderer (v0).
// Evaluates the RDP colour combiner (cycle 1) from uniforms, in the shape
// of brally's rdr_gl.c U-block. The combiner inputs are RDR_CC_*
// (rdr.h): 0 COMBINED, 1 TEXEL0, 2 TEXEL1, 3 PRIM, 4 SHADE, 5 ENV,
// 6 ONE, 7 ZERO, 8 NOISE, 9 KEYCENTER, 10 KEYSCALE.
//
// v0 limits (logged by the C++ side, never a crash):
//   - cycle 2 is NOT evaluated: the result is cycle 1's.
//   - LOD (lodn > 0): texel 0 is used for every level.
//   - fog_blend and alpha_compare: ignored.
//   - tile transform: origin/scale + clamp/mirror/mask below; the exact
//     formula is a TODO to check against rdr_gl.c's fragment shader.
//   - NOISE/KEYCENTER/KEYSCALE inputs read as zero (noise8 exists in
//     rdr_gl.c if a game actually uses NOISE).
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

layout(binding = 0) uniform sampler2D tex0;
layout(binding = 1) uniform sampler2D tex1;
in vec2 v_st;
in vec4 v_rgba;
out vec4 o_col;

float noise8(vec2 p, int sd)
{
    uint h = uint(p.x) * 1973u + uint(p.y) * 9277u + uint(sd) * 26699u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 255u) / 255.0;
}

// One tile's wrap/clamp on a texel coordinate.
vec2 tile_uv(vec2 st, int i)
{
    Tile t = u.tile[i];
    vec2 uv = (st - t.org.xy) * t.org.zw;
    // mask: wrap period in texels (0: clamp to the image); mirror folds it.
    vec2 m = vec2(float(t.wrap.z), float(t.wrap.w));
    vec2 mirrored = uv;
    if (m.x > 0.0) {
        float q = mod(uv.x, 2.0 * m.x);
        mirrored.x = q > m.x ? 2.0 * m.x - q : q;
        if (t.wrap.x == 0) mirrored.x = mod(uv.x, m.x);
    }
    if (m.y > 0.0) {
        float q = mod(uv.y, 2.0 * m.y);
        mirrored.y = q > m.y ? 2.0 * m.y - q : q;
        if (t.wrap.y == 0) mirrored.y = mod(uv.y, m.y);
    }
    vec2 clamped = clamp(mirrored, vec2(0.0), vec2(float(t.size.x) - 1.0, float(t.size.y) - 1.0));
    return clamped / vec2(float(t.size.x), float(t.size.y));
}

vec4 cc_input(int sel, vec4 texel0, vec4 texel1, vec4 combined)
{
    if (sel == 0) return combined;
    if (sel == 1) return texel0;
    if (sel == 2) return texel1;
    if (sel == 3) return u.prim;
    if (sel == 4) return v_rgba;
    if (sel == 5) return u.env;
    if (sel == 6) return vec4(1.0);
    if (sel == 7) return vec4(0.0);
    if (sel == 8) return vec4(noise8(gl_FragCoord.xy, u.seed));
    return vec4(0.0);
}

float cc_input_a(int sel, vec4 texel0, vec4 texel1, vec4 combined)
{
    if (sel == 11) return combined.a;
    if (sel == 12) return texel0.a;
    if (sel == 13) return texel1.a;
    if (sel == 14) return u.prim.a;
    if (sel == 15) return v_rgba.a;
    if (sel == 16) return u.env.a;
    if (sel == 17) return u.plod;
    if (sel == 18) return u.plod;
    if (sel == 19) return u.k4;
    if (sel == 20) return u.k5;
    return 0.0;
}

void main()
{
    vec4 texel0 = vec4(0.0);
    vec4 texel1 = vec4(0.0);
    if (u.ntex > 0) texel0 = texture(tex0, tile_uv(v_st, 0));
    if (u.ntex > 1) texel1 = texture(tex1, tile_uv(v_st, 1));
    vec4 combined = vec4(0.0);
    // Cycle 1: (A - B) * C + D, colour and alpha.
    vec4 A = cc_input(u.cc[0][0], texel0, texel1, combined);
    vec4 B = cc_input(u.cc[0][1], texel0, texel1, combined);
    vec4 C = cc_input(u.cc[0][2], texel0, texel1, combined);
    vec4 D = cc_input(u.cc[0][3], texel0, texel1, combined);
    combined.rgb = (A.rgb - B.rgb) * C.rgb + D.rgb;
    float Aa = cc_input_a(u.cc[2][0], texel0, texel1, combined);
    float Ba = cc_input_a(u.cc[2][1], texel0, texel1, combined);
    float Ca = cc_input_a(u.cc[2][2], texel0, texel1, combined);
    float Da = cc_input_a(u.cc[2][3], texel0, texel1, combined);
    combined.a = (Aa - Ba) * Ca + Da;
    // TODO: cycle 2 (u.cc[1]/u.cc[3] with combined as input), LOD,
    // fog_blend, alpha_compare — see GAP_ANALYSIS.md §3.
    o_col = clamp(combined, 0.0, 1.0);
}
