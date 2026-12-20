#version 450

layout(push_constant) uniform PushConstants {
    mat4 viewProj;
    vec4 chunkOrigin;
} pc;

// Packed vertex: xyz = local position in 1/16 block units (uint16), w = texIndex | (face<<13)
layout(location = 0) in uvec4 inPacked;
layout(location = 1) in vec2 inUv;

layout(location = 0) out vec2 fragUv;
layout(location = 1) flat out uint fragTexLayer;
layout(location = 2) flat out uint fragFace;

void main() {
    // chunkOrigin.y carries the world's minY, so local Y 0 maps to world minY.
    vec3 localPos = vec3(inPacked.xyz) / 16.0;
    vec3 worldPos = localPos + pc.chunkOrigin.xyz;
    gl_Position = pc.viewProj * vec4(worldPos, 1.0);
    fragUv = inUv;
    // Texture layer and face are constant across a primitive; don't interpolate.
    fragTexLayer = inPacked.w & 0x1FFFu;
    fragFace = (inPacked.w >> 13u) & 0x7u;
}
