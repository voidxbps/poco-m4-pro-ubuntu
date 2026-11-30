#version 450
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D tex;
void main() {
    // XGetImage bytes are B,G,R,A; swizzle back to RGB.
    vec4 c = texture(tex, vUV);
    outColor = vec4(c.b, c.g, c.r, 1.0);
}
