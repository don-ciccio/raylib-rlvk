#version 460
#extension GL_EXT_buffer_reference : require
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Floats { float v[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Colors { uint  v[]; };
layout(push_constant) uniform PC {
    mat4   mvp;
    vec4   colDiffuse;
    Floats posBuf;
    Floats uvBuf;
    Colors colBuf;
    uint   texIndex;
    uint   flags;        // bit0 = has uv, bit1 = has color
} pc;
layout(location = 0) out vec2 fragTexCoord;
layout(location = 1) out vec4 fragColor;
layout(location = 2) flat out uint fragTexIndex;
layout(location = 3) out vec4 fragColDiffuse;
void main() {
    int i = gl_VertexIndex;
    vec3 p = vec3(pc.posBuf.v[3*i+0], pc.posBuf.v[3*i+1], pc.posBuf.v[3*i+2]);
    fragTexCoord   = ((pc.flags & 1u) != 0u) ? vec2(pc.uvBuf.v[2*i+0], pc.uvBuf.v[2*i+1]) : vec2(0.0);
    fragColor      = ((pc.flags & 2u) != 0u) ? unpackUnorm4x8(pc.colBuf.v[i]) : vec4(1.0);
    fragTexIndex   = pc.texIndex;
    fragColDiffuse = pc.colDiffuse;
    vec4 clip = pc.mvp*vec4(p, 1.0);
    clip.z = (clip.z + clip.w)*0.5;
    gl_Position = clip;
}
