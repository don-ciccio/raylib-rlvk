#version 460
#extension GL_EXT_buffer_reference : require
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Floats { float v[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Uints  { uint  v[]; };
layout(push_constant) uniform PC { mat4 mvp; Floats posBuf; Floats uvBuf; Uints colBuf; uint texIndex; } pc;
layout(location = 0) out vec2 fragTexCoord;
layout(location = 1) out vec4 fragColor;
layout(location = 2) flat out uint fragTexIndex;
void main() {
    int i = gl_VertexIndex;
    vec3 p = vec3(pc.posBuf.v[3*i+0], pc.posBuf.v[3*i+1], pc.posBuf.v[3*i+2]);
    fragTexCoord  = vec2(pc.uvBuf.v[2*i+0], pc.uvBuf.v[2*i+1]);
    fragColor     = unpackUnorm4x8(pc.colBuf.v[i]);
    fragTexIndex  = pc.texIndex;
    vec4 clip = pc.mvp*vec4(p, 1.0);
    clip.z = (clip.z + clip.w)*0.5;   // GL clip-z [-w,w] -> Vulkan [0,w]
    gl_Position = clip;
}
