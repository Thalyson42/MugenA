#version 450
// P8 V8.3 (D-056): sprite fragment stage, PalFX as the software path does it (PalFx_ApplyColor): desaturate, invert, add,
// multiply. INDEXED: the texture is an 8-bit index (R8) looked up in the 256x1 palette; otherwise RGB/RGBA.
layout(constant_id = 0) const bool INDEXED = false;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(set = 1, binding = 0) uniform sampler2D u_pal;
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
    vec2 uv = v_tc.xy / v_tc.z;
    vec4 c;
    if (INDEXED) {
        float idx = floor(texture(u_tex, uv).r * 255.0 + 0.5);
        if (pc.addMask.w > 0.5 && idx < 0.5) {
            discard;
        }
        c = vec4(texture(u_pal, vec2((idx + 0.5) / 256.0, 0.5)).rgb, 1.0);
    } else {
        c = texture(u_tex, uv);
        if (pc.addMask.w > 0.5 && c.a <= 0.0) {
            discard;
        }
    }
    float grey = dot(c.rgb, vec3(5.0, 7.0, 4.0) / 16.0);
    c.rgb = mix(vec3(grey), c.rgb, pc.misc.x);
    if (pc.mulInv.w > 0.5) {
        c.rgb = vec3(1.0) - c.rgb;
    }
    c.rgb = clamp(clamp(c.rgb + pc.addMask.xyz, 0.0, 1.0) * pc.mulInv.xyz, 0.0, 1.0);
    c.rgb *= pc.misc.y;
    c.a *= pc.misc.y;
    o_color = c;
}
