#version 450

layout(push_constant) uniform PushConstants {
    mat4 viewProj;
    vec4 chunkOrigin;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in uint inTexIndex;

layout(location = 0) out vec2  fragUv;
layout(location = 1) out float fragTexIndex;

void main() {
    // chunkOrigin.y carries the world's minY, so local Y 0 maps to world minY.
    vec3 worldPos = inPos + pc.chunkOrigin.xyz;
    gl_Position = pc.viewProj * vec4(worldPos, 1.0);
    fragUv = inUv;
    fragTexIndex = float(inTexIndex);
}

