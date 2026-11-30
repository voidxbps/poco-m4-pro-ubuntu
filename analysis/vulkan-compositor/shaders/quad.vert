#version 450
layout(push_constant) uniform PC {
    vec4 rect;     // x, y, w, h in pixels
    vec2 viewport; // screen width, height
    vec2 pad;
};
layout(location = 0) out vec2 vUV;
void main() {
    vec2 uv;
    switch (gl_VertexIndex) {
        case 0: uv = vec2(0, 0); break;
        case 1: uv = vec2(1, 0); break;
        case 2: uv = vec2(1, 1); break;
        case 3: uv = vec2(0, 0); break;
        case 4: uv = vec2(1, 1); break;
        default: uv = vec2(0, 1); break;
    }
    vUV = uv;
    vec2 px = rect.xy + uv * rect.zw;
    gl_Position = vec4(px.x / viewport.x * 2.0 - 1.0,
                       1.0 - px.y / viewport.y * 2.0, 0.0, 1.0);
}
