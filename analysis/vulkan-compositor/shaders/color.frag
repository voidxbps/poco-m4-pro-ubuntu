#version 450
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform PC {
    float phase;
    float pad0;
    float pad1;
    float pad2;
};
void main() {
    float wave = 0.5 + 0.5 * sin(phase + vUV.x * 6.2831853);
    outColor = vec4(vUV.x * wave, vUV.y, 0.6 + 0.4 * sin(phase), 1.0);
}
