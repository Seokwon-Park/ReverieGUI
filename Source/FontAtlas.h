#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "ReverieGUI/DrawList.h"
#include "ReverieGUI/Font.h"
#include "ReverieGUI/Texture.h"

namespace Reverie
{
	// 모든 글꼴의 글자 그림을 모아 두는 텍스처들.
	//
	// 텍스처를 키우면 이미 내보낸 uv가 틀어지므로 크기를 고정하고, 꽉 차면 페이지를 추가한다.
	// 픽셀은 RGB가 흰색이고 알파만 글자 모양이다. 그래서 단색, 글자, 이미지를 셰이더 하나로 그린다.
	// 첫 페이지에는 단색 도형용 흰 픽셀도 있어서 같은 페이지의 글자와 드로우 콜 하나로 묶인다.
	class FontAtlas
	{
	public:
		static constexpr int         PageSize = 1024;
		static constexpr std::size_t MaxPages = 8;   // 20픽셀 한글 11,172자가 들어가고도 남는다. 배율이 커지면 줄어서 200%에서는 4천 자쯤이다

		FontAtlas();
		~FontAtlas();
		FontAtlas(const FontAtlas&) = delete;
		FontAtlas& operator=(const FontAtlas&) = delete;

		// 읽을 수 없는 파일이거나 크기가 0 이하면 nullptr
		Font* AddFont(std::span<const std::uint8_t> _file, float _size);

		// 글자를 새 배율로 다시 굽게 한다. 예전 크기의 글자는 지우고 텍스처는 그대로 다시 쓴다.
		void SetPixelGrid(const PixelGrid& _pixels);

		[[nodiscard]] DrawList::WhitePixel GetWhitePixel() const { return white; }

		// 알파 값 _width * _height개를 빈자리에 넣고 위치를 돌려준다. 자리가 없으면 false.
		bool AddImage(std::span<const std::uint8_t> _coverage, int _width, int _height, TextureId& _texture, Rect& _uv);

		// 지난번 이후 새로 생기거나 바뀐 부분을 내보낸다
		void CollectRequests(std::vector<TextureRequest>& _requests);

	private:
		struct Region
		{
			int x = 0;
			int y = 0;
			int w = 0;
			int h = 0;
		};

		// 높이가 비슷한 그림을 왼쪽부터 채우는 가로 띠
		struct Shelf
		{
			int y = 0;
			int height = 0;
			int nextX = 0;
		};

		struct Page
		{
			TextureId                 id = InvalidTexture;
			std::vector<std::uint8_t> pixels;      // R8G8B8A8
			std::vector<Shelf>        shelves;
			int                       nextShelfY = 0;
			Region                    dirty;       // w가 0이면 바뀐 것이 없다
			bool                      created = false;
		};

		void AddPage();
		void AddWhitePixel();    // 비어 있는 첫 페이지에 가장 먼저 넣는다
		[[nodiscard]] static bool Allocate(Page& _page, int _width, int _height, Region& _region);

		PixelGrid                          pixels;
		std::vector<Page>                  pages;
		std::vector<std::unique_ptr<Font>> fonts;
		DrawList::WhitePixel               white;
	};
}
