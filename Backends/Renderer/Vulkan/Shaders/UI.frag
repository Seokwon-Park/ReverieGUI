#version 450
// 고치면 Shaders/Compile.bat을 실행해 ReverieSpirV.h를 다시 만든다
layout(location = 0) in vec2 pixelUv;
layout(location = 1) in vec4 pixelColor;
layout(set = 0, binding = 0) uniform sampler2D uiTexture;
layout(location = 0) out vec4 outColor;
void main()
{
    outColor = texture(uiTexture, pixelUv) * pixelColor;
}
