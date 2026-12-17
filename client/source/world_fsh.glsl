#version 460

layout (location = 0) in vec3 inWorldPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec2 inUV;

layout (location = 0) out vec4 outColor;

layout (std140, binding = 0) uniform Frame
{
    mat4 viewProj;
    mat4 model;
    vec4 color;
    vec4 params;
} u;

layout (binding = 0) uniform sampler2D texture0;

void main()
{
    vec3 n = normalize(inNormal);
    vec3 lightDir = normalize(vec3(0.42, 0.84, 0.34));
    float ndl = max(dot(n, lightDir), 0.0);
    float hemi = 0.5 + 0.5 * n.y;
    float shade = 0.26 + 0.20 * hemi + 0.62 * ndl;

    vec3 base = u.color.rgb;
    if (u.params.y > 0.5)
    {
        // Simple sandbox floor pattern.
        vec2 cell = floor((inWorldPos.xz + vec2(0.001)) * 0.5);
        float checker = mod(cell.x + cell.y, 2.0);
        base *= mix(0.86, 1.0, checker);
        vec2 fine = abs(fract(inWorldPos.xz * 0.5) - 0.5);
        float line = smoothstep(0.46, 0.495, max(fine.x, fine.y));
        base *= 1.0 - 0.10 * line;
    }

    if (u.params.z > 0.5) {
        vec4 t = texture(texture0, inUV);
        base = t.rgb * u.color.rgb;
    }

    // A little rim light keeps edges readable in the shadowed faces.
    float rim = pow(1.0 - abs(n.y), 1.5) * 0.06;
    vec3 lit = base * shade + base * rim + base * u.params.x;
    outColor = vec4(lit, 1.0);
}
