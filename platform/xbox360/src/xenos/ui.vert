#version 450
// ui.vert — overlay/menu vertex shader (v0). Vertices are UiVertex
// (float x, y, u, v; uint32 color), in pixels, Y down; the push constants
// are {sx, sy, -1, 1, 0, 0, 0, 0} as in dkr360's dkr360_ui_draw.
layout(push_constant) uniform Push {
    vec4 scale_off;
    vec4 unused;
} u;
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
out vec2 v_uv;
out vec4 v_color;
void main()
{
    gl_Position = vec4(a_pos.x * u.scale_off.x + u.scale_off.z,
                       a_pos.y * u.scale_off.y + u.scale_off.w, 0.0, 1.0);
    v_uv = a_uv;
    v_color = a_color;
}
