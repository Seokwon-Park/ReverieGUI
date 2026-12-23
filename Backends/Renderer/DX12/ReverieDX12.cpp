#include "ReverieDX12.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

#include <d3d12.h>
#include <wrl/client.h>

#include "ReverieGUI/Core.h"
#include "ReverieHLSL.h"

// StaticLib에 links로 넣으면 import lib이 병합되므로 여기서 링크한다
#pragma comment(lib, "d3d12.lib")

using Microsoft::WRL::ComPtr;

namespace Reverie
{
	namespace
	{
		enum RootParameter : UINT
		{
			RootTransform,    // b0
			RootTexture,      // t0
			RootCount
		};

		ComPtr<ID3D12Resource> CreateBuffer(ID3D12Device* _device, UINT64 _size)
		{
			D3D12_HEAP_PROPERTIES heap = {};
			heap.Type = D3D12_HEAP_TYPE_UPLOAD;

			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = _size;
			desc.Height = 1;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.SampleDesc.Count = 1;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

			ComPtr<ID3D12Resource> buffer;
			if (FAILED(_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer))))
				return nullptr;
			return buffer;
		}

		void* Map(ID3D12Resource* _buffer)
		{
			const D3D12_RANGE nothingRead = { 0, 0 };
			void* data = nullptr;
			return SUCCEEDED(_buffer->Map(0, &nothingRead, &data)) ? data : nullptr;
		}

		void Transition(ID3D12GraphicsCommandList* _commandList, ID3D12Resource* _resource, D3D12_RESOURCE_STATES _before, D3D12_RESOURCE_STATES _after)
		{
			D3D12_RESOURCE_BARRIER barrier = {};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = _resource;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = _before;
			barrier.Transition.StateAfter = _after;
			_commandList->ResourceBarrier(1, &barrier);
		}
	}

	struct DX12Renderer::Impl
	{
		// CPU가 쓰고 GPU가 읽는 버퍼. 지울 때까지 매핑해 둔다.
		struct Buffer
		{
			ComPtr<ID3D12Resource> resource;
			std::byte*             data = nullptr;
			std::uint32_t          capacity = 0;    // 원소 개수
		};

		// GPU가 지난 프레임의 것을 읽는 동안 다음 프레임을 쓰므로 한 벌씩 따로 둔다
		struct Frame
		{
			Buffer                              vertices;
			Buffer                              indices;
			ComPtr<ID3D12DescriptorHeap>        descriptors;    // 이 프레임에 쓰는 텍스처
			std::uint32_t                       descriptorCapacity = 0;
			std::vector<ComPtr<ID3D12Resource>> retained;       // 이 프레임이 끝날 때까지만 필요한 것
		};

		// OS 창 하나
		struct Target
		{
			std::vector<Frame> frames;
			std::size_t        frameIndex = 0;
		};

		ComPtr<ID3D12Device>        device;
		ComPtr<ID3D12RootSignature> rootSignature;
		ComPtr<ID3D12PipelineState> pipeline;
		UINT                        descriptorSize = 0;
		std::uint32_t               framesInFlight = 0;
		std::vector<Target>         targets;

		std::unordered_map<TextureId, ComPtr<ID3D12Resource>>           libraryTextures;
		std::unordered_map<TextureId, D3D12_GPU_DESCRIPTOR_HANDLE>      boundTextures;    // 이번 프레임의 힙에 넣은 것

		bool CreatePipeline(const DX12RendererDesc& _desc);
		Frame& BeginFrame(std::uint32_t _target);
		void ProcessRequest(const TextureRequest& _request, Frame& _frame, ID3D12GraphicsCommandList* _commandList);
		bool EnsureBuffer(Buffer& _buffer, std::uint32_t _count, std::uint32_t _stride);
		bool UploadGeometry(const DrawData& _drawData, Frame& _frame);
		bool WriteDescriptors(const DrawData& _drawData, Frame& _frame);
		void BindPipeline(Vec2 _displaySize, const Frame& _frame, ID3D12GraphicsCommandList* _commandList);
	};

	// ---------------------------------------------------------------- 생성

	DX12Renderer::DX12Renderer() = default;
	DX12Renderer::~DX12Renderer() = default;

	bool DX12Renderer::Initialize(const DX12RendererDesc& _desc)
	{
		RV_ASSERT(_desc.device != nullptr && _desc.framesInFlight > 0);

		auto created = std::make_unique<Impl>();
		created->device = _desc.device;
		created->descriptorSize = _desc.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		created->framesInFlight = _desc.framesInFlight;
		if (!created->CreatePipeline(_desc))
			return false;

		impl = std::move(created);
		return true;
	}

	bool DX12Renderer::Impl::CreatePipeline(const DX12RendererDesc& _desc)
	{
		const ComPtr<ID3DBlob> vertexCode = CompileUIShader("VSMain", "vs_5_0");
		const ComPtr<ID3DBlob> pixelCode = CompileUIShader("PSMain", "ps_5_0");
		if (!vertexCode || !pixelCode)
			return false;

		D3D12_DESCRIPTOR_RANGE range = {};
		range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		range.NumDescriptors = 1;

		D3D12_ROOT_PARAMETER parameters[RootCount] = {};
		parameters[RootTransform].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
		parameters[RootTransform].Constants.Num32BitValues = 2;
		parameters[RootTransform].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
		parameters[RootTexture].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		parameters[RootTexture].DescriptorTable = { 1, &range };
		parameters[RootTexture].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		D3D12_STATIC_SAMPLER_DESC sampler = {};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		D3D12_ROOT_SIGNATURE_DESC rootDesc = {};
		rootDesc.NumParameters = RootCount;
		rootDesc.pParameters = parameters;
		rootDesc.NumStaticSamplers = 1;
		rootDesc.pStaticSamplers = &sampler;
		rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

		ComPtr<ID3DBlob> rootCode;
		if (FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &rootCode, nullptr)))
			return false;
		if (FAILED(device->CreateRootSignature(0, rootCode->GetBufferPointer(), rootCode->GetBufferSize(), IID_PPV_ARGS(&rootSignature))))
			return false;

		const D3D12_INPUT_ELEMENT_DESC elements[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,   0, offsetof(Vertex, uv),       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Vertex, color),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};    // 깊이와 스텐실은 0이라 모두 꺼져 있다. 그리는 순서가 겹침 순서다
		desc.pRootSignature = rootSignature.Get();
		desc.VS = { vertexCode->GetBufferPointer(), vertexCode->GetBufferSize() };
		desc.PS = { pixelCode->GetBufferPointer(), pixelCode->GetBufferSize() };
		desc.InputLayout = { elements, static_cast<UINT>(std::size(elements)) };
		desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		desc.SampleMask = UINT_MAX;
		desc.NumRenderTargets = 1;
		desc.RTVFormats[0] = _desc.colorFormat;
		desc.SampleDesc.Count = _desc.sampleCount;
		desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
		desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
		desc.RasterizerState.DepthClipEnable = TRUE;

		D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
		blend.BlendEnable = TRUE;
		blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		blend.BlendOp = D3D12_BLEND_OP_ADD;
		blend.SrcBlendAlpha = D3D12_BLEND_ONE;
		blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
		blend.LogicOp = D3D12_LOGIC_OP_NOOP;
		blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		return SUCCEEDED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline)));
	}

	// ---------------------------------------------------------------- 텍스처

	TextureId DX12Renderer::ToTextureId(const D3D12_CPU_DESCRIPTOR_HANDLE& _view)
	{
		const TextureId id = static_cast<TextureId>(_view.ptr);
		RV_ASSERT(!IsLibraryTexture(id));   // 사용자 모드 주소는 최상위 비트를 쓰지 않는다
		return id;
	}

	// 만들거나 고칠 픽셀을 버퍼에 쓰고, 텍스처로 복사하는 명령을 넣는다
	void DX12Renderer::Impl::ProcessRequest(const TextureRequest& _request, Frame& _frame, ID3D12GraphicsCommandList* _commandList)
	{
		const bool creating = _request.kind == TextureRequestKind::Create;
		ComPtr<ID3D12Resource> texture;
		if (creating)
		{
			D3D12_HEAP_PROPERTIES heap = {};
			heap.Type = D3D12_HEAP_TYPE_DEFAULT;

			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
			desc.Width = _request.width;
			desc.Height = _request.height;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;   // sRGB가 아니다. 색 값을 바꾸지 않고 그대로 쓴다
			desc.SampleDesc.Count = 1;

			const HRESULT result = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
			RV_ASSERT(SUCCEEDED(result) && "ReverieGUI 텍스처를 만들지 못했다");
			if (FAILED(result))
				return;
		}
		else
		{
			const auto found = libraryTextures.find(_request.id);
			RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
			if (found == libraryTextures.end())
				return;
			texture = found->second;
		}

		constexpr UINT Alignment = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
		const UINT rowBytes = _request.width * 4;
		const UINT rowPitch = (rowBytes + Alignment - 1) / Alignment * Alignment;
		const ComPtr<ID3D12Resource> upload = CreateBuffer(device.Get(), static_cast<UINT64>(rowPitch) * _request.height);
		auto* data = upload ? static_cast<std::byte*>(Map(upload.Get())) : nullptr;
		RV_ASSERT(data != nullptr && "텍스처를 올릴 메모리를 받지 못했다");
		if (data == nullptr)
			return;
		for (std::uint32_t y = 0; y < _request.height; ++y)
			std::memcpy(data + static_cast<std::size_t>(y) * rowPitch, _request.pixels + static_cast<std::size_t>(y) * _request.rowPitch, rowBytes);
		upload->Unmap(0, nullptr);

		D3D12_TEXTURE_COPY_LOCATION source = {};
		source.pResource = upload.Get();
		source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
		source.PlacedFootprint.Footprint = { DXGI_FORMAT_R8G8B8A8_UNORM, _request.width, _request.height, 1, rowPitch };
		D3D12_TEXTURE_COPY_LOCATION destination = {};
		destination.pResource = texture.Get();
		destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

		if (!creating)
			Transition(_commandList, texture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
		_commandList->CopyTextureRegion(&destination, _request.x, _request.y, 0, &source, nullptr);
		Transition(_commandList, texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

		_frame.retained.push_back(upload);
		if (creating)
		{
			ComPtr<ID3D12Resource>& stored = libraryTextures[_request.id];
			if (stored)
				_frame.retained.push_back(std::move(stored));    // GPU가 아직 읽고 있을 수 있다
			stored = std::move(texture);
		}
	}

	// ---------------------------------------------------------------- 그리기

	bool DX12Renderer::Impl::EnsureBuffer(Buffer& _buffer, std::uint32_t _count, std::uint32_t _stride)
	{
		if (_buffer.resource && _count <= _buffer.capacity)
			return true;

		// 조금씩 늘어날 때마다 다시 만들지 않도록 여유를 둔다
		const std::uint32_t capacity = std::max(_count + _count / 2, 1024u);
		ComPtr<ID3D12Resource> resource = CreateBuffer(device.Get(), static_cast<UINT64>(capacity) * _stride);
		void* data = resource ? Map(resource.Get()) : nullptr;
		if (data == nullptr)
			return false;

		_buffer = { std::move(resource), static_cast<std::byte*>(data), capacity };
		return true;
	}

	// 모든 DrawList를 버퍼 하나에 차례로 이어 붙인다
	bool DX12Renderer::Impl::UploadGeometry(const DrawData& _drawData, Frame& _frame)
	{
		if (!EnsureBuffer(_frame.vertices, _drawData.totalVertices, sizeof(Vertex)) || !EnsureBuffer(_frame.indices, _drawData.totalIndices, sizeof(Index)))
			return false;

		std::byte* vertexDestination = _frame.vertices.data;
		std::byte* indexDestination = _frame.indices.data;
		for (const DrawList* list : _drawData.lists)
		{
			const auto vertices = std::as_bytes(list->GetVertices());
			const auto indices = std::as_bytes(list->GetIndices());
			std::memcpy(vertexDestination, vertices.data(), vertices.size());
			std::memcpy(indexDestination, indices.data(), indices.size());
			vertexDestination += vertices.size();
			indexDestination += indices.size();
		}
		return true;
	}

	// 이번 프레임에 쓰는 텍스처를 하나씩 힙에 넣고 boundTextures에 적는다
	bool DX12Renderer::Impl::WriteDescriptors(const DrawData& _drawData, Frame& _frame)
	{
		boundTextures.clear();
		for (const DrawList* list : _drawData.lists)
			for (const DrawCommand& command : list->GetCommands())
				if (command.texture != InvalidTexture)
					boundTextures.try_emplace(command.texture);

		const auto count = static_cast<std::uint32_t>(boundTextures.size());
		if (!_frame.descriptors || count > _frame.descriptorCapacity)
		{
			D3D12_DESCRIPTOR_HEAP_DESC desc = {};
			desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
			desc.NumDescriptors = std::max(count + count / 2, 64u);
			desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
			ComPtr<ID3D12DescriptorHeap> heap;
			if (FAILED(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap))))
				return false;
			_frame.descriptors = std::move(heap);
			_frame.descriptorCapacity = desc.NumDescriptors;
		}

		D3D12_CPU_DESCRIPTOR_HANDLE cpu = _frame.descriptors->GetCPUDescriptorHandleForHeapStart();
		D3D12_GPU_DESCRIPTOR_HANDLE gpu = _frame.descriptors->GetGPUDescriptorHandleForHeapStart();
		for (auto& [id, handle] : boundTextures)
		{
			if (IsLibraryTexture(id))
			{
				const auto found = libraryTextures.find(id);
				RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
				if (found == libraryTextures.end())
					continue;    // handle이 0으로 남아 그리지 않는다
				device->CreateShaderResourceView(found->second.Get(), nullptr, cpu);
			}
			else
			{
				device->CopyDescriptorsSimple(1, cpu, { static_cast<SIZE_T>(id) }, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
			}
			handle = gpu;
			cpu.ptr += descriptorSize;
			gpu.ptr += descriptorSize;
		}
		return true;
	}

	void DX12Renderer::Impl::BindPipeline(Vec2 _displaySize, const Frame& _frame, ID3D12GraphicsCommandList* _commandList)
	{
		const float pixelToClip[2] = { 2.0f / _displaySize.x, 2.0f / _displaySize.y };
		const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, _displaySize.x, _displaySize.y, 0.0f, 1.0f };
		const D3D12_VERTEX_BUFFER_VIEW vertexView = { _frame.vertices.resource->GetGPUVirtualAddress(), _frame.vertices.capacity * static_cast<UINT>(sizeof(Vertex)), sizeof(Vertex) };
		const D3D12_INDEX_BUFFER_VIEW indexView = { _frame.indices.resource->GetGPUVirtualAddress(), _frame.indices.capacity * static_cast<UINT>(sizeof(Index)), DXGI_FORMAT_R32_UINT };

		_commandList->SetPipelineState(pipeline.Get());
		_commandList->SetGraphicsRootSignature(rootSignature.Get());
		_commandList->SetDescriptorHeaps(1, _frame.descriptors.GetAddressOf());
		_commandList->SetGraphicsRoot32BitConstants(RootTransform, 2, pixelToClip, 0);
		_commandList->RSSetViewports(1, &viewport);
		_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		_commandList->IASetVertexBuffers(0, 1, &vertexView);
		_commandList->IASetIndexBuffer(&indexView);
	}

	DX12Renderer::Impl::Frame& DX12Renderer::Impl::BeginFrame(std::uint32_t _target)
	{
		if (_target >= targets.size())
			targets.resize(_target + 1);
		Target& target = targets[_target];
		target.frames.resize(framesInFlight);
		target.frameIndex = (target.frameIndex + 1) % framesInFlight;
		return target.frames[target.frameIndex];
	}

	void DX12Renderer::Render(const DrawData& _drawData, ID3D12GraphicsCommandList* _commandList, std::uint32_t _target)
	{
		RV_ASSERT(impl && "Initialize를 먼저 불러야 한다");
		RV_ASSERT(_commandList != nullptr);
		if (!impl)
			return;

		Impl::Frame& frame = impl->BeginFrame(_target);
		frame.retained.clear();

		for (const TextureRequest& request : _drawData.textureRequests)
			impl->ProcessRequest(request, frame, _commandList);

		if (_drawData.lists.empty() || _drawData.displaySize.x <= 0.0f || _drawData.displaySize.y <= 0.0f)
			return;
		if (!impl->UploadGeometry(_drawData, frame) || !impl->WriteDescriptors(_drawData, frame))
			return;

		impl->BindPipeline(_drawData.displaySize, frame, _commandList);

		std::uint32_t indexOffset = 0;
		std::uint32_t vertexOffset = 0;
		for (const DrawList* list : _drawData.lists)
		{
			for (const DrawCommand& command : list->GetCommands())
			{
				const auto texture = impl->boundTextures.find(command.texture);
				if (texture == impl->boundTextures.end() || texture->second.ptr == 0)
					continue;

				const D3D12_RECT scissor =
				{
					std::lround(command.clipRect.x), std::lround(command.clipRect.y),
					std::lround(command.clipRect.Right()), std::lround(command.clipRect.Bottom()),
				};
				_commandList->RSSetScissorRects(1, &scissor);
				_commandList->SetGraphicsRootDescriptorTable(RootTexture, texture->second);
				_commandList->DrawIndexedInstanced(command.indexCount, 1, indexOffset + command.firstIndex, static_cast<INT>(vertexOffset), 0);
			}
			indexOffset += static_cast<std::uint32_t>(list->GetIndices().size());
			vertexOffset += static_cast<std::uint32_t>(list->GetVertices().size());
		}
	}
}
