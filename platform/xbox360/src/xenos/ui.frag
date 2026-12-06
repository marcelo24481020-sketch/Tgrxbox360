#version 450
// ui.frag — overlay/menu pixel shader (v0): textured quad, alpha blended.
layout(binding = 0) uniform sampler2D tex0;
in vec2 v_uv;
in vec4 v_color;
out vec4 o_col;
void main()
{
    o_col = texture(tex0, v_uv) * v_color;
}
