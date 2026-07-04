#version 460
// Mirrors raylib's stock glsl330 default.vs: real vertex input at raylib's canonical locations.
// No clip-z remap: VK_EXT_depth_clip_control accepts GL-style [-1,1] clip-z natively.
layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec2 vertexTexCoord;
layout(location = 3) in vec4 vertexColor;
layout(push_constant) uniform PC { mat4 mvp; vec4 colDiffuse; } pc;
layout(location = 0) out vec2 fragTexCoord;
layout(location = 1) out vec4 fragColor;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor    = vertexColor;
    gl_Position  = pc.mvp*vec4(vertexPosition, 1.0);
}
