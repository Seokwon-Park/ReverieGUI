#include "FontAtlas.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

#include "ReverieGUI/Core.h"

namespace Reverie
{
	namespace
	{
		constexpr std::size_t RowPitch = static_cast<std::size_t>(FontAtlas::PageSize) * 4;
		constexpr int         Padding = 1;   // 선형 필터가 이웃 그림을 읽지 않게 하는 여백

		constexpr std::size_t PixelOffset(int _x, int _y)
		{
			return static_cast<std::size_t>(_y) * RowPitch + static_cast<std::size_t>(_x) * 4;
		}

		// 투명한 곳도 RGB는 흰색으로 둔다. 필터링된 가장자리가 어두워지지 않는다.
		void ClearPixels(std::vector<std::uint8_t>& _pixels)
		{
			_pixels.assign(RowPitch * static_cast<std::size_t>(FontAtlas::PageSize), 255);
			for (std::size_t i = 3; i < _pixels.size(); i += 4)
				_pixels[i] = 0;
		}
	}

	FontAtlas::FontAtlas() { AddWhitePixel(); }

	FontAtlas::~FontAtlas() = default;

	void FontAtlas::AddWhitePixel()
	{
		// 2x2의 한가운데를 읽으면 선형 필터에서도 항상 흰색이다
		std::array<std::uint8_t, 4> solid;
		solid.fill(255);
		Rect uv;
		[[maybe_unused]] const bool added = AddImage(solid, 2, 2, white.texture, uv);
		RV_ASSERT(added);
		white.uv = { uv.x + uv.w * 0.5f, uv.y + uv.h * 0.5f };
	}

	Font* FontAtlas::AddFont(std::span<const std::uint8_t> _file, float _size)
	{
		std::unique_ptr<Font> font = Font::Load(*this, _file, _size);
		if (!font)
			return nullptr;

		font->SetPixelGrid(pixels);
		fonts.push_back(std::move(font));
		return fonts.back().get();
	}

	void FontAtlas::SetPixelGrid(const PixelGrid& _pixels)
	{
		pixels = _pixels;
		for (Page& page : pages)
		{
			ClearPixels(page.pixels);
			page.shelves.clear();
			page.nextShelfY = 0;
			page.dirty = { 0, 0, PageSize, PageSize };
		}
		AddWhitePixel();
		for (const std::unique_ptr<Font>& font : fonts)
			font->SetPixelGrid(pixels);
	}

	bool FontAtlas::AddImage(std::span<const std::uint8_t> _coverage, int _width, int _height, TextureId& _texture, Rect& _uv)
	{
		RV_ASSERT(_coverage.size() == static_cast<std::size_t>(_width) * static_cast<std::size_t>(_height));

		const int paddedWidth = _width + Padding * 2;
		const int paddedHeight = _height + Padding * 2;
		if (paddedWidth > PageSize || paddedHeight > PageSize)   // 새 페이지를 만들어도 들어가지 않는다
			return false;

		Region region;
		auto page = std::find_if(pages.begin(), pages.end(),
			[&](Page& _page) { return Allocate(_page, paddedWidth, paddedHeight, region); });
		if (page == pages.end())
		{
			if (pages.size() >= MaxPages)
				return false;
			AddPage();
			page = pages.end() - 1;
			[[maybe_unused]] const bool allocated = Allocate(*page, paddedWidth, paddedHeight, region);
			RV_ASSERT(allocated);
		}
		region = { region.x + Padding, region.y + Padding, _width, _height };

		for (int y = 0; y < _height; ++y)
		{
			const std::uint8_t* source = _coverage.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(_width);
			std::uint8_t* target = page->pixels.data() + PixelOffset(region.x, region.y + y);
			for (int x = 0; x < _width; ++x)
				target[x * 4 + 3] = source[x];
		}

		Region& dirty = page->dirty;
		if (dirty.w == 0)
		{
			dirty = region;
		}
		else
		{
			const int right = std::max(dirty.x + dirty.w, region.x + region.w);
			const int bottom = std::max(dirty.y + dirty.h, region.y + region.h);
			dirty.x = std::min(dirty.x, region.x);
			dirty.y = std::min(dirty.y, region.y);
			dirty.w = right - dirty.x;
			dirty.h = bottom - dirty.y;
		}

		constexpr float Texel = 1.0f / static_cast<float>(PageSize);
		_texture = page->id;
		_uv = { static_cast<float>(region.x) * Texel, static_cast<float>(region.y) * Texel,
			static_cast<float>(region.w) * Texel, static_cast<float>(region.h) * Texel };
		return true;
	}

	void FontAtlas::CollectRequests(std::vector<TextureRequest>& _requests)
	{
		for (Page& page : pages)
		{
			if (page.created && page.dirty.w == 0)
				continue;

			TextureRequest request;
			request.id = page.id;
			request.rowPitch = static_cast<std::uint32_t>(RowPitch);
			if (!page.created)
			{
				request.kind = TextureRequestKind::Create;
				request.width = request.height = static_cast<std::uint32_t>(PageSize);
				request.pixels = page.pixels.data();
			}
			else
			{
				request.kind = TextureRequestKind::Update;
				request.x = static_cast<std::uint32_t>(page.dirty.x);
				request.y = static_cast<std::uint32_t>(page.dirty.y);
				request.width = static_cast<std::uint32_t>(page.dirty.w);
				request.height = static_cast<std::uint32_t>(page.dirty.h);
				request.pixels = page.pixels.data() + PixelOffset(page.dirty.x, page.dirty.y);
			}
			_requests.push_back(request);
			page.created = true;
			page.dirty = {};
		}
	}

	void FontAtlas::AddPage()
	{
		Page page;
		page.id = LibraryTextureBit | (pages.size() + 1);
		ClearPixels(page.pixels);
		pages.push_back(std::move(page));   // 픽셀 버퍼의 주소는 옮겨도 그대로라 내보낸 요청이 계속 유효하다
	}

	bool FontAtlas::Allocate(Page& _page, int _width, int _height, Region& _region)
	{
		// 높이가 4분의 1 넘게 남는 띠에는 넣지 않는다
		for (Shelf& shelf : _page.shelves)
		{
			if (_height <= shelf.height && _height * 4 >= shelf.height * 3 && shelf.nextX + _width <= PageSize)
			{
				_region = { shelf.nextX, shelf.y, _width, _height };
				shelf.nextX += _width;
				return true;
			}
		}

		if (_page.nextShelfY + _height > PageSize)
			return false;

		_page.shelves.push_back({ _page.nextShelfY, _height, _width });
		_region = { 0, _page.nextShelfY, _width, _height };
		_page.nextShelfY += _height;
		return true;
	}
}
