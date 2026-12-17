#version 460

layout (location = 0) in vec3 inPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec2 inUV;

layout (location = 0) out vec3 outWorldPos;
layout (location = 1) out vec3 outNormal;
layout (location = 2) out vec2 outUV;

layout (std140, binding = 0) uniform Frame
{
    mat4 viewProj;
    mat4 model;
    vec4 color;
    vec4 params;
} u;

void main()
{
    vec4 world = u.model * vec4(inPos, 1.0);
    outWorldPos = world.xyz;
    outNormal = mat3(u.model) * inNormal;
    outUV = inUV;
    gl_Position = u.viewProj * world;
}
