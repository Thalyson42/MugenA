#version 450
// P8 V8.2 (D-055): the RGB565 screen buffer, nearest filtering, as gles_present.c does.
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
void main()
{
    o_color = vec4(texture(u_tex, v_uv).rgb, 1.0);
}
