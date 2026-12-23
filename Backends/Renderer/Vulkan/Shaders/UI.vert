#version 450
// 고치면 Shaders/Compile.bat을 실행해 ReverieSpirV.h를 다시 만든다
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
layout(push_constant) uniform Constants { vec2 pixelToClip; };   // 2 / 화면 크기
layout(location = 0) out vec2 pixelUv;
layout(location = 1) out vec4 pixelColor;
void main()
{
    pixelUv = uv;
    pixelColor = color;
    gl_Position = vec4(position * pixelToClip - 1.0, 0.0, 1.0);   // Vulkan은 화면 위쪽이 -1이다
}
