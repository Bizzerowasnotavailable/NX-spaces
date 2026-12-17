#version 460

layout (location = 0) in vec2 vUV;
layout (location = 1) in vec4 vColor;

layout (location = 0) out vec4 outColor;

layout (binding = 0) uniform sampler2D texture0;

void main()
{
    vec4 t = texture(texture0, vUV);
    float a = t.a * vColor.a;
    // Premultiplied alpha, paired with One / InvSrcAlpha blending.
    outColor = vec4(t.rgb * vColor.rgb * a, a);
}
