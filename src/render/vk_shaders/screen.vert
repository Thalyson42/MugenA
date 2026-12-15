#version 450
// P8 V8.2 (D-055): the screen buffer as a quad. No vertex buffer: the 4 corners of a triangle strip come from gl_VertexIndex
// (0: top left, 1: top right, 2: bottom left, 3: bottom right). The letterbox is the viewport set by the renderer.
layout(location = 0) out vec2 v_uv;
void main()
{
    vec2 p = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
    v_uv = p;                                   // row 0 of the image is the top
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
