// DX11처럼 소프트웨어 디바이스(WARP)를 쓴다
#include <cstring>
#include <vector>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include "DX11Target.h"
#include "ReverieDX12.h"

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using namespace Reverie;
using namespace Reverie::Test;
using Microsoft::WRL::ComPtr;

namespace
{
	ComPtr<ID3D12Device> CreateDevice()
	{
		// 디버그 계층은 첫 디바이스보다 먼저 켜야 한다. "그래픽 도구" 기능을 설치한 PC에만 있다.
		static const bool debug = []
		{
			ComPtr<ID3D12Debug> layer;
			if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(&layer))))
				return false;
			layer->EnableDebugLayer();
			return true;
		}();
		(void)debug;

		ComPtr<IDXGIFactory4> factory;
		ComPtr<IDXGIAdapter> adapter;
		ComPtr<ID3D12Device> device;
		if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)))
			|| FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
			return nullptr;
		return device;
	}

	struct DX12Target : TargetBase
	{
		static constexpr int SlotCount = 2;
		static constexpr DXGI_FORMAT Format = DXGI_FORMAT_R8G8B8A8_UNORM;

		struct Slot
		{
			ComPtr<ID3D12CommandAllocator>    allocator;
			ComPtr<ID3D12GraphicsCommandList> list;
			ComPtr<ID3D12Resource>            texture;
			ComPtr<ID3D12Resource>            readback;
			D3D12_CPU_DESCRIPTOR_HANDLE       view = {};
			bool                              recorded = false;
		};

		ComPtr<ID3D12Device>                device;
		ComPtr<ID3D12InfoQueue>             messages;
		ComPtr<ID3D12CommandQueue>          queue;
		ComPtr<ID3D12Fence>                 fence;
		UINT64                              fenceValue = 0;
		ComPtr<ID3D12DescriptorHeap>        targetHeap;
		ComPtr<ID3D12DescriptorHeap>        textureHeap;    // 셰이더에서 보이지 않는 힙
		std::vector<ComPtr<ID3D12Resource>> appTextures;
		UINT                                rowPitch = 0;
		Slot                                slots[SlotCount];
		std::uint32_t                       framesInFlight = SlotCount;
		DX12Renderer                        renderer;

		static bool IsAvailable()
		{
			static const bool available = CreateDevice() != nullptr;
			return available;
		}

		ComPtr<ID3D12Resource> CreateResource(D3D12_HEAP_TYPE _heap, const D3D12_RESOURCE_DESC& _desc, D3D12_RESOURCE_STATES _state, const D3D12_CLEAR_VALUE* _clear = nullptr)
		{
			D3D12_HEAP_PROPERTIES heap = {};
			heap.Type = _heap;
			ComPtr<ID3D12Resource> resource;
			device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &_desc, _state, _clear, IID_PPV_ARGS(&resource));
			return resource;
		}

		static D3D12_RESOURCE_DESC TextureDesc(int _width, int _height, D3D12_RESOURCE_FLAGS _flags)
		{
			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
			desc.Width = static_cast<UINT64>(_width);
			desc.Height = static_cast<UINT>(_height);
			desc.DepthOrArraySize = desc.MipLevels = 1;
			desc.Format = Format;
			desc.SampleDesc.Count = 1;
			desc.Flags = _flags;
			return desc;
		}

		static D3D12_RESOURCE_DESC BufferDesc(UINT64 _size)
		{
			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = _size;
			desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
			desc.SampleDesc.Count = 1;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
			return desc;
		}

		static void Transition(ID3D12GraphicsCommandList* _list, ID3D12Resource* _resource, D3D12_RESOURCE_STATES _before, D3D12_RESOURCE_STATES _after)
		{
			D3D12_RESOURCE_BARRIER barrier = {};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition = { _resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, _before, _after };
			_list->ResourceBarrier(1, &barrier);
		}

		D3D12_TEXTURE_COPY_LOCATION Footprint(ID3D12Resource* _buffer, int _width, int _height, UINT _rowPitch) const
		{
			D3D12_TEXTURE_COPY_LOCATION location = {};
			location.pResource = _buffer;
			location.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			location.PlacedFootprint.Footprint = { Format, static_cast<UINT>(_width), static_cast<UINT>(_height), 1, _rowPitch };
			return location;
		}

		static D3D12_TEXTURE_COPY_LOCATION Subresource(ID3D12Resource* _texture)
		{
			D3D12_TEXTURE_COPY_LOCATION location = {};
			location.pResource = _texture;
			location.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			return location;
		}

		bool Create(int _size)
		{
			Resize(_size);
			rowPitch = (static_cast<UINT>(_size) * 4 + 255) / 256 * 256;
			device = CreateDevice();
			if (!device)
				return false;
			if (SUCCEEDED(device.As(&messages)))
			{
				D3D12_MESSAGE_SEVERITY ignored[] = { D3D12_MESSAGE_SEVERITY_INFO };
				D3D12_INFO_QUEUE_FILTER filter = {};
				filter.DenyList.NumSeverities = 1;
				filter.DenyList.pSeverityList = ignored;
				messages->PushStorageFilter(&filter);
			}

			const D3D12_COMMAND_QUEUE_DESC queueDesc = {};
			D3D12_DESCRIPTOR_HEAP_DESC targetDesc = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, SlotCount };
			D3D12_DESCRIPTOR_HEAP_DESC textureDesc = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 128 };
			if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) || FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))
				|| FAILED(device->CreateDescriptorHeap(&targetDesc, IID_PPV_ARGS(&targetHeap))) || FAILED(device->CreateDescriptorHeap(&textureDesc, IID_PPV_ARGS(&textureHeap))))
				return false;

			const D3D12_CLEAR_VALUE clear = { Format, { 0, 0, 0, 1 } };
			D3D12_CPU_DESCRIPTOR_HANDLE view = targetHeap->GetCPUDescriptorHandleForHeapStart();
			for (Slot& slot : slots)
			{
				if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&slot.allocator)))
					|| FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slot.allocator.Get(), nullptr, IID_PPV_ARGS(&slot.list))))
					return false;
				slot.list->Close();
				slot.texture = CreateResource(D3D12_HEAP_TYPE_DEFAULT, TextureDesc(_size, _size, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET), D3D12_RESOURCE_STATE_COPY_SOURCE, &clear);
				slot.readback = CreateResource(D3D12_HEAP_TYPE_READBACK, BufferDesc(static_cast<UINT64>(rowPitch) * _size), D3D12_RESOURCE_STATE_COPY_DEST);
				if (!slot.texture || !slot.readback)
					return false;
				slot.view = view;
				device->CreateRenderTargetView(slot.texture.Get(), nullptr, view);
				view.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
			}

			DX12RendererDesc desc;
			desc.device = device.Get();
			desc.colorFormat = Format;
			desc.framesInFlight = framesInFlight;
			return renderer.Initialize(desc);
		}

		bool Record(int _slot, const DrawData& _data, std::uint32_t _window = 0)
		{
			Slot& slot = slots[_slot];
			if (FAILED(slot.allocator->Reset()) || FAILED(slot.list->Reset(slot.allocator.Get(), nullptr)))
				return false;
			constexpr float Clear[4] = { 0, 0, 0, 1 };
			Transition(slot.list.Get(), slot.texture.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
			slot.list->ClearRenderTargetView(slot.view, Clear, 0, nullptr);
			slot.list->OMSetRenderTargets(1, &slot.view, FALSE, nullptr);
			renderer.Render(_data, slot.list.Get(), _window);
			Transition(slot.list.Get(), slot.texture.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
			const D3D12_TEXTURE_COPY_LOCATION destination = Footprint(slot.readback.Get(), size, size, rowPitch);
			const D3D12_TEXTURE_COPY_LOCATION source = Subresource(slot.texture.Get());
			slot.list->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
			slot.recorded = SUCCEEDED(slot.list->Close());
			return slot.recorded;
		}

		bool Wait()
		{
			return SUCCEEDED(queue->Signal(fence.Get(), ++fenceValue)) && SUCCEEDED(fence->SetEventOnCompletion(fenceValue, nullptr))
				&& SUCCEEDED(device->GetDeviceRemovedReason());
		}

		bool Execute()
		{
			for (Slot& slot : slots)
			{
				if (!slot.recorded)
					continue;
				ID3D12CommandList* lists[] = { slot.list.Get() };
				queue->ExecuteCommandLists(1, lists);
				slot.recorded = false;
			}
			return Wait();
		}

		bool Read(int _slot)
		{
			void* mapped = nullptr;
			if (FAILED(slots[_slot].readback->Map(0, nullptr, &mapped)))
				return false;
			for (int y = 0; y < size; ++y)
				std::memcpy(&pixels[static_cast<std::size_t>(y) * size], static_cast<const std::uint8_t*>(mapped) + static_cast<std::size_t>(y) * rowPitch, size * sizeof(Color));
			const D3D12_RANGE nothingWritten = { 0, 0 };
			slots[_slot].readback->Unmap(0, &nothingWritten);
			return true;
		}

		bool Render(const DrawData& _data) { return Record(0, _data) && Execute() && Read(0); }

		TextureId AddTexture(int _width, int _height, const Color* _texels)
		{
			const UINT pitch = (static_cast<UINT>(_width) * 4 + 255) / 256 * 256;
			const ComPtr<ID3D12Resource> upload = CreateResource(D3D12_HEAP_TYPE_UPLOAD, BufferDesc(static_cast<UINT64>(pitch) * _height), D3D12_RESOURCE_STATE_GENERIC_READ);
			const ComPtr<ID3D12Resource> texture = CreateResource(D3D12_HEAP_TYPE_DEFAULT, TextureDesc(_width, _height, D3D12_RESOURCE_FLAG_NONE), D3D12_RESOURCE_STATE_COPY_DEST);
			void* mapped = nullptr;
			if (!upload || !texture || FAILED(upload->Map(0, nullptr, &mapped)))
				return InvalidTexture;
			for (int y = 0; y < _height; ++y)
				std::memcpy(static_cast<std::uint8_t*>(mapped) + static_cast<std::size_t>(y) * pitch, _texels + static_cast<std::size_t>(y) * _width, _width * sizeof(Color));
			upload->Unmap(0, nullptr);

			Slot& slot = slots[0];
			slot.allocator->Reset();
			slot.list->Reset(slot.allocator.Get(), nullptr);
			const D3D12_TEXTURE_COPY_LOCATION destination = Subresource(texture.Get());
			const D3D12_TEXTURE_COPY_LOCATION source = Footprint(upload.Get(), _width, _height, pitch);
			slot.list->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
			Transition(slot.list.Get(), texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
			slot.recorded = SUCCEEDED(slot.list->Close());
			if (!Execute())
				return InvalidTexture;

			D3D12_CPU_DESCRIPTOR_HANDLE view = textureHeap->GetCPUDescriptorHandleForHeapStart();
			view.ptr += appTextures.size() * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
			device->CreateShaderResourceView(texture.Get(), nullptr, view);
			appTextures.push_back(texture);
			return DX12Renderer::ToTextureId(view);
		}

		int GetErrorCount() const
		{
			const int count = messages ? static_cast<int>(messages->GetNumStoredMessages()) : 0;
			for (int i = 0; i < count && i < 5; ++i)
			{
				SIZE_T length = 0;
				messages->GetMessage(static_cast<UINT64>(i), nullptr, &length);
				std::vector<std::byte> storage(length);
				auto* message = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
				if (SUCCEEDED(messages->GetMessage(static_cast<UINT64>(i), message, &length)))
					std::printf("    %s\n", message->pDescription);
			}
			return count;
		}
	};
}

RENDERER_TESTS(DX12, DX12Target)

TEST(DX12, FramesInFlightAreIndependent)
{
	if (!DX12Target::IsAvailable())
		SKIP("no DX12 driver");
	FramesInFlightAreIndependent<DX12Target>();
}

TEST(DX12, WindowsAreIndependent)
{
	if (!DX12Target::IsAvailable())
		SKIP("no DX12 driver");
	FramesInFlightAreIndependent<DX12Target>(true);
}

TEST(DX12, MatchesDX11)
{
	if (!DX12Target::IsAvailable())
		SKIP("no DX12 driver");
	MatchesDX11<DX12Target>();
}
