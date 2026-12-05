#version 450
// P8 V8.3 (D-056): sprite / solid vertex stage. Same maths as the GLES vertex shader of gles_gl.c: the view transform
// (x scale, x offset, y scale, y offset: target pixels -> clip space) arrives as a push constant.
layout(push_constant) uniform PC {
    vec4 view;
    vec4 addMask;      // PalFX add /255 (xyz), mask (w)
    vec4 mulInv;       // PalFX mul /256 (xyz), invert (w)
    vec4 misc;         // colorbal, srcmul
    vec4 color;        // solid colour
} pc;
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec3 a_tc;
layout(location = 0) out vec3 v_tc;
void main()
{
    gl_Position = vec4(a_pos.x * pc.view.x + pc.view.y, a_pos.y * pc.view.z + pc.view.w, 0.0, 1.0);
    v_tc = a_tc;
}
