#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform FadeParameters {
    mat4 qt_Matrix;
    float qt_Opacity;
    float fraction;
};
layout(binding = 1) uniform sampler2D primaryImage;
layout(binding = 2) uniform sampler2D secondaryImage;

void main() {
    // Qt supplies premultiplied textures. Interpolate alpha alongside RGB so the
    // selected background contributes exactly its share when Qt composites this quad.
    vec4 a = texture(primaryImage, qt_TexCoord0);
    vec4 b = texture(secondaryImage, qt_TexCoord0);
    fragColor = mix(a, b, fraction) * qt_Opacity;
}
