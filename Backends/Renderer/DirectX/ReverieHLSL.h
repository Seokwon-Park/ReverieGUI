// DX11과 DX12 백엔드가 함께 쓰는 셰이더. 백엔드의 .cpp에서만 include한다.
#pragma once
#include <d3dcompiler.h>
#include <wrl/client.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace Reverie
{
	inline constexpr char UIShaderSource[] = R"(
cbuffer Constants : register(b0)
{
    float2 pixelToClip;   // 2 / 화면 크기
};

struct VertexInput
{
    float2 position : POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};

struct PixelInput
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};

PixelInput VSMain(VertexInput input)
{
    PixelInput output;
    output.position = float4(input.position.x * pixelToClip.x - 1.0, 1.0 - input.position.y * pixelToClip.y, 0.0, 1.0);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}

Texture2D    uiTexture : register(t0);
SamplerState uiSampler : register(s0);

float4 PSMain(PixelInput input) : SV_Target
{
    return uiTexture.Sample(uiSampler, input.uv) * input.color;
}
)";

	inline Microsoft::WRL::ComPtr<ID3DBlob> CompileUIShader(const char* _entry, const char* _target)
	{
		Microsoft::WRL::ComPtr<ID3DBlob> code;
		Microsoft::WRL::ComPtr<ID3DBlob> errors;
		const HRESULT result = D3DCompile(UIShaderSource, sizeof(UIShaderSource) - 1, "ReverieHLSL", nullptr, nullptr,
			_entry, _target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &errors);
		if (FAILED(result))
		{
			if (errors)
				OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
			return nullptr;
		}
		return code;
	}
}
