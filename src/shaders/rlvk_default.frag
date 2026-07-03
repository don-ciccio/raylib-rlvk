#version 460
#extension GL_EXT_nonuniform_qualifier : require
layout(set = 0, binding = 0) uniform sampler2D textures[];
layout(location = 0) in vec2 fragTexCoord;
layout(location = 1) in vec4 fragColor;
layout(location = 2) flat in uint fragTexIndex;
layout(location = 0) out vec4 finalColor;
void main() {
    finalColor = texture(textures[nonuniformEXT(fragTexIndex)], fragTexCoord)*fragColor;
}
