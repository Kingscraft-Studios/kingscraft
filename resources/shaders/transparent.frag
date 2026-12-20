#version 450

layout(constant_id = 0) const bool DISABLE_TEXTURES = false;

layout(binding = 0) uniform sampler2DArray uTexture;

layout(location = 0) in vec2 fragUv;
layout(location = 1) flat in uint fragTexLayer;
layout(location = 2) flat in uint fragFace;

layout(location = 0) out vec4 outColor;

float faceShade(uint face) {
    // FaceDir: PosX, NegX, PosY, NegY, PosZ, NegZ
    if (face == 2u) return 1.0;   // top
    if (face == 3u) return 0.55;  // bottom
    if (face == 4u || face == 5u) return 0.8; // north/south
    return 0.65; // east/west
}

void main() {
    vec3 color;
    if (DISABLE_TEXTURES) {
        color = vec3(1.0, 0.0, 0.0);
    } else {
        // sampler2DArray takes the layer as a float; conversion happens once
        // here instead of interpolating a float varying across the triangle.
        float layer = float(fragTexLayer);
        color = texture(uTexture, vec3(fragUv, layer)).rgb;
    }

    outColor = vec4(color * faceShade(fragFace), 0.60);
}

