#include "ReverieDX11.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <utility>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "ReverieGUI/Core.h"

// StaticLib에 links로 넣으면 import lib이 병합되므로 여기서 링크한다
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

using Microsoft::WRL::ComPtr;

namespace Reverie
{
	namespace
	{
		constexpr char ShaderSource[] = R"(
cbuffer Constants : register(b0)
{
    float2 pixelToClip;   // 2 / 화면 크기
    float2 padding;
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

		struct Constants
		{
			float pixelToClip[2];
			float padding[2];
		};

		ComPtr<ID3DBlob> CompileShader(const char* _entry, const char* _target)
		{
			ComPtr<ID3DBlob> code;
			ComPtr<ID3DBlob> errors;
			const HRESULT result = D3DCompile(ShaderSource, sizeof(ShaderSource) - 1, "ReverieDX11", nullptr, nullptr,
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

	struct DX11Renderer::Impl
	{
		ComPtr<ID3D11Device>            device;
		ComPtr<ID3D11DeviceContext>     context;
		ComPtr<ID3D11VertexShader>      vertexShader;
		ComPtr<ID3D11PixelShader>       pixelShader;
		ComPtr<ID3D11InputLayout>       inputLayout;
		ComPtr<ID3D11Buffer>            constantBuffer;
		ComPtr<ID3D11BlendState>        blendState;
		ComPtr<ID3D11RasterizerState>   rasterizerState;
		ComPtr<ID3D11DepthStencilState> depthState;
		ComPtr<ID3D11SamplerState>      sampler;

		ComPtr<ID3D11Buffer> vertexBuffer;
		ComPtr<ID3D11Buffer> indexBuffer;
		std::uint32_t        vertexCapacity = 0;
		std::uint32_t        indexCapacity = 0;

		std::unordered_map<TextureId, ComPtr<ID3D11ShaderResourceView>> libraryTextures;

		bool CreatePipeline();
		void CreateTexture(const TextureRequest& _request);
		void UpdateTexture(const TextureRequest& _request);
		bool EnsureBuffer(ComPtr<ID3D11Buffer>& _buffer, std::uint32_t& _capacity, std::uint32_t _count, std::uint32_t _stride, UINT _bindFlags);
		bool UploadGeometry(const DrawData& _drawData);
		void BindPipeline(Vec2 _displaySize);
		ID3D11ShaderResourceView* FindTexture(TextureId _id) const;
	};

	// ---------------------------------------------------------------- 생성

	DX11Renderer::DX11Renderer() = default;
	DX11Renderer::~DX11Renderer() = default;

	bool DX11Renderer::Initialize(ID3D11Device* _device, ID3D11DeviceContext* _context)
	{
		RV_ASSERT(_device != nullptr && _context != nullptr);

		auto created = std::make_unique<Impl>();
		created->device = _device;
		created->context = _context;
		if (!created->CreatePipeline())
			return false;

		impl = std::move(created);
		return true;
	}

	bool DX11Renderer::Impl::CreatePipeline()
	{
		const ComPtr<ID3DBlob> vertexCode = CompileShader("VSMain", "vs_4_0");
		const ComPtr<ID3DBlob> pixelCode = CompileShader("PSMain", "ps_4_0");
		if (!vertexCode || !pixelCode)
			return false;

		if (FAILED(device->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr, &vertexShader)))
			return false;
		if (FAILED(device->CreatePixelShader(pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), nullptr, &pixelShader)))
			return false;

		const D3D11_INPUT_ELEMENT_DESC elements[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(Vertex, uv),       D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Vertex, color),    D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
		if (FAILED(device->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
			vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), &inputLayout)))
			return false;

		D3D11_BUFFER_DESC constantDesc = {};
		constantDesc.ByteWidth = sizeof(Constants);
		constantDesc.Usage = D3D11_USAGE_DEFAULT;
		constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		if (FAILED(device->CreateBuffer(&constantDesc, nullptr, &constantBuffer)))
			return false;

		D3D11_BLEND_DESC blendDesc = {};
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		if (FAILED(device->CreateBlendState(&blendDesc, &blendState)))
			return false;

		D3D11_RASTERIZER_DESC rasterizerDesc = {};
		rasterizerDesc.FillMode = D3D11_FILL_SOLID;
		rasterizerDesc.CullMode = D3D11_CULL_NONE;
		rasterizerDesc.ScissorEnable = TRUE;
		rasterizerDesc.DepthClipEnable = TRUE;
		if (FAILED(device->CreateRasterizerState(&rasterizerDesc, &rasterizerState)))
			return false;

		D3D11_DEPTH_STENCIL_DESC depthDesc = {};   // 깊이와 스텐실 모두 끔. 그리는 순서가 겹침 순서다
		depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
		depthDesc.FrontFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS };
		depthDesc.BackFace = depthDesc.FrontFace;
		if (FAILED(device->CreateDepthStencilState(&depthDesc, &depthState)))
			return false;

		D3D11_SAMPLER_DESC samplerDesc = {};
		samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
		samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
		return SUCCEEDED(device->CreateSamplerState(&samplerDesc, &sampler));
	}

	// ---------------------------------------------------------------- 텍스처

	TextureId DX11Renderer::ToTextureId(ID3D11ShaderResourceView* _view)
	{
		const TextureId id = static_cast<TextureId>(reinterpret_cast<std::uintptr_t>(_view));
		RV_ASSERT(!IsLibraryTexture(id));   // 사용자 모드 주소는 최상위 비트를 쓰지 않는다
		return id;
	}

	void DX11Renderer::Impl::CreateTexture(const TextureRequest& _request)
	{
		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = _request.width;
		desc.Height = _request.height;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;   // sRGB가 아니다. 색 값을 바꾸지 않고 그대로 쓴다
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA data = {};
		data.pSysMem = _request.pixels;
		data.SysMemPitch = _request.rowPitch;

		ComPtr<ID3D11Texture2D> texture;
		ComPtr<ID3D11ShaderResourceView> view;
		const bool created = SUCCEEDED(device->CreateTexture2D(&desc, &data, &texture))
			&& SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &view));
		RV_ASSERT(created && "ReverieGUI 텍스처를 만들지 못했다");
		if (created)
			libraryTextures[_request.id] = std::move(view);
	}

	void DX11Renderer::Impl::UpdateTexture(const TextureRequest& _request)
	{
		ID3D11ShaderResourceView* view = FindTexture(_request.id);
		if (view == nullptr)
			return;

		ComPtr<ID3D11Resource> texture;
		view->GetResource(&texture);
		const D3D11_BOX box = { _request.x, _request.y, 0, _request.x + _request.width, _request.y + _request.height, 1 };
		context->UpdateSubresource(texture.Get(), 0, &box, _request.pixels, _request.rowPitch, 0);
	}

	ID3D11ShaderResourceView* DX11Renderer::Impl::FindTexture(TextureId _id) const
	{
		if (!IsLibraryTexture(_id))
			return reinterpret_cast<ID3D11ShaderResourceView*>(static_cast<std::uintptr_t>(_id));

		const auto found = libraryTextures.find(_id);
		RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
		return found != libraryTextures.end() ? found->second.Get() : nullptr;
	}

	// ---------------------------------------------------------------- 그리기

	bool DX11Renderer::Impl::EnsureBuffer(ComPtr<ID3D11Buffer>& _buffer, std::uint32_t& _capacity, std::uint32_t _count, std::uint32_t _stride, UINT _bindFlags)
	{
		if (_buffer && _count <= _capacity)
			return true;

		// 조금씩 늘어날 때마다 다시 만들지 않도록 여유를 둔다
		const std::uint32_t capacity = std::max(_count + _count / 2, 1024u);
		D3D11_BUFFER_DESC desc = {};
		desc.ByteWidth = capacity * _stride;
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.BindFlags = _bindFlags;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

		ComPtr<ID3D11Buffer> buffer;
		if (FAILED(device->CreateBuffer(&desc, nullptr, &buffer)))
			return false;

		_buffer = std::move(buffer);
		_capacity = capacity;
		return true;
	}

	// 모든 DrawList를 버퍼 하나에 차례로 이어 붙인다
	bool DX11Renderer::Impl::UploadGeometry(const DrawData& _drawData)
	{
		if (!EnsureBuffer(vertexBuffer, vertexCapacity, _drawData.totalVertices, sizeof(Vertex), D3D11_BIND_VERTEX_BUFFER))
			return false;
		if (!EnsureBuffer(indexBuffer, indexCapacity, _drawData.totalIndices, sizeof(Index), D3D11_BIND_INDEX_BUFFER))
			return false;

		D3D11_MAPPED_SUBRESOURCE mapped = {};
		if (FAILED(context->Map(vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			return false;
		auto* vertexDestination = static_cast<std::byte*>(mapped.pData);
		for (const DrawList* list : _drawData.lists)
		{
			const auto source = std::as_bytes(list->GetVertices());
			std::memcpy(vertexDestination, source.data(), source.size());
			vertexDestination += source.size();
		}
		context->Unmap(vertexBuffer.Get(), 0);

		if (FAILED(context->Map(indexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			return false;
		auto* indexDestination = static_cast<std::byte*>(mapped.pData);
		for (const DrawList* list : _drawData.lists)
		{
			const auto source = std::as_bytes(list->GetIndices());
			std::memcpy(indexDestination, source.data(), source.size());
			indexDestination += source.size();
		}
		context->Unmap(indexBuffer.Get(), 0);
		return true;
	}

	void DX11Renderer::Impl::BindPipeline(Vec2 _displaySize)
	{
		const Constants constants = { { 2.0f / _displaySize.x, 2.0f / _displaySize.y }, {} };
		context->UpdateSubresource(constantBuffer.Get(), 0, nullptr, &constants, 0, 0);

		const D3D11_VIEWPORT viewport = { 0.0f, 0.0f, _displaySize.x, _displaySize.y, 0.0f, 1.0f };
		context->RSSetViewports(1, &viewport);
		context->RSSetState(rasterizerState.Get());

		const UINT stride = sizeof(Vertex);
		const UINT offset = 0;
		context->IASetInputLayout(inputLayout.Get());
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		context->IASetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &stride, &offset);
		context->IASetIndexBuffer(indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);

		context->VSSetShader(vertexShader.Get(), nullptr, 0);
		context->VSSetConstantBuffers(0, 1, constantBuffer.GetAddressOf());
		context->PSSetShader(pixelShader.Get(), nullptr, 0);
		context->PSSetSamplers(0, 1, sampler.GetAddressOf());

		// 앱이 켜 둔 단계가 있으면 UI 정점이 그쪽으로 흘러간다
		context->GSSetShader(nullptr, nullptr, 0);
		context->HSSetShader(nullptr, nullptr, 0);
		context->DSSetShader(nullptr, nullptr, 0);

		context->OMSetBlendState(blendState.Get(), nullptr, 0xFFFFFFFFu);
		context->OMSetDepthStencilState(depthState.Get(), 0);
	}

	void DX11Renderer::Render(const DrawData& _drawData)
	{
		RV_ASSERT(impl && "Initialize를 먼저 불러야 한다");
		if (!impl)
			return;

		for (const TextureRequest& request : _drawData.textureRequests)
		{
			if (request.kind == TextureRequestKind::Create)
				impl->CreateTexture(request);
			else
				impl->UpdateTexture(request);
		}

		if (_drawData.lists.empty() || _drawData.displaySize.x <= 0.0f || _drawData.displaySize.y <= 0.0f)
			return;
		if (!impl->UploadGeometry(_drawData))
			return;

		impl->BindPipeline(_drawData.displaySize);

		std::uint32_t indexOffset = 0;
		std::uint32_t vertexOffset = 0;
		for (const DrawList* list : _drawData.lists)
		{
			for (const DrawCommand& command : list->GetCommands())
			{
				ID3D11ShaderResourceView* texture = impl->FindTexture(command.texture);
				if (texture == nullptr)
					continue;

				const D3D11_RECT scissor =
				{
					std::lround(command.clipRect.x), std::lround(command.clipRect.y),
					std::lround(command.clipRect.Right()), std::lround(command.clipRect.Bottom()),
				};
				impl->context->RSSetScissorRects(1, &scissor);
				impl->context->PSSetShaderResources(0, 1, &texture);
				impl->context->DrawIndexed(command.indexCount, indexOffset + command.firstIndex, static_cast<INT>(vertexOffset));
			}
			indexOffset += static_cast<std::uint32_t>(list->GetIndices().size());
			vertexOffset += static_cast<std::uint32_t>(list->GetVertices().size());
		}
	}
}
