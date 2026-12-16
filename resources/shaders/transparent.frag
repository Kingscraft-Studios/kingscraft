#version 450

layout(constant_id = 0) const bool DISABLE_TEXTURES = false;

layout(binding = 0) uniform sampler2DArray uTexture;

layout(location = 0) in vec2 fragUv;
layout(location = 1) flat in uint fragTexLayer;

layout(location = 0) out vec4 outColor;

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

    outColor = vec4(color, 0.60);
}

