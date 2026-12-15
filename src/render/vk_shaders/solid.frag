#version 450
// P8 V8.3 (D-056): solid primitives (lines, rectangles): a flat colour from the push constants.
layout(push_constant) uniform PC {
    vec4 view;
    vec4 addMask;
    vec4 mulInv;
    vec4 misc;
    vec4 color;
} pc;
layout(location = 0) in vec3 v_tc;
layout(location = 0) out vec4 o_color;
void main()
{
    o_color = pc.color;
}
