#version 450

// sRGB-correct 4x MSAA resolve, replicating the NVIDIA GL default-framebuffer resolve:
// samples are sRGB-DECODED, averaged in linear space, and RE-ENCODED (measured: a 3/4-covered
// white-on-black edge pixel resolves to 225, not 191). Alpha averages linearly.
layout(set = 0, binding = 0) uniform sampler2DMS msaaTex;

layout(location = 0) out vec4 outColor;

vec3 srgbDecode(vec3 c)
{
    return mix(c/12.92, pow((c + 0.055)/1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 srgbEncode(vec3 c)
{
    return mix(c*12.92, 1.055*pow(c, vec3(1.0/2.4)) - 0.055, step(vec3(0.0031308), c));
}

void main()
{
    // Y-FLIP while resolving: the scene renders unmirrored (GL memory orientation, bottom-up)
    // so rasterization tie-breaks match GL exactly; presentation needs top-down.
    ivec2 p = ivec2(int(gl_FragCoord.x), textureSize(msaaTex).y - 1 - int(gl_FragCoord.y));
    vec3 lin = vec3(0.0);
    float alpha = 0.0;
    for (int s = 0; s < 4; s++)
    {
        vec4 c = texelFetch(msaaTex, p, s);
        lin += srgbDecode(c.rgb);
        alpha += c.a;
    }
    outColor = vec4(srgbEncode(lin/4.0), alpha/4.0);
}
