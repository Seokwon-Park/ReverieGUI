#include "ReverieGUI/Context.h"

#include <algorithm>

#include "ReverieGUI/Core.h"

namespace Reverie
{
	namespace
	{
		// 단색 도형용 흰 텍스처. 폰트 아틀라스가 생기면 그 안의 흰 픽셀로 바꾼다.
		constexpr TextureId     WhiteTexture = LibraryTextureBit | 1;
		constexpr std::uint32_t WhiteSize = 2;
		constexpr std::uint8_t  WhitePixels[WhiteSize * WhiteSize * 4] =
		{
			255, 255, 255, 255,   255, 255, 255, 255,
			255, 255, 255, 255,   255, 255, 255, 255,
		};
	}

	Context::~Context()
	{
		RV_ASSERT(!inFrame && "EndFrame을 부르지 않고 Context를 파괴했다");
	}

	void Context::BeginFrame(float _deltaTime, Vec2 _displaySize)
	{
		RV_ASSERT(!inFrame && "EndFrame 없이 BeginFrame을 두 번 불렀다");

		inFrame = true;
		++frameCount;

		// 시계가 뒤로 가거나 창 크기가 음수로 들어와도 뒤쪽 계산은 0 이상만 다룬다
		deltaTime = std::max(0.0f, _deltaTime);
		displaySize = { std::max(0.0f, _displaySize.x), std::max(0.0f, _displaySize.y) };

		drawList.Reset({ WhiteTexture, { 0.5f, 0.5f } }, GetDisplayRect());
		drawData.lists.clear();   // 지난 프레임의 결과는 여기서 무효가 된다
		drawData.textureRequests.clear();
	}

	void Context::EndFrame()
	{
		RV_ASSERT(inFrame && "BeginFrame 없이 EndFrame을 불렀다");
		RV_ASSERT(drawList.GetClipDepth() == 1 && "PopClipRect를 부르지 않은 PushClipRect가 있다");

		inFrame = false;

		drawData.displaySize = displaySize;
		drawData.totalVertices = static_cast<std::uint32_t>(drawList.GetVertices().size());
		drawData.totalIndices = static_cast<std::uint32_t>(drawList.GetIndices().size());
		if (!drawList.IsEmpty())
			drawData.lists.push_back(&drawList);

		if (!whiteTextureRequested)
		{
			drawData.textureRequests.push_back({ WhiteTexture, WhiteSize, WhiteSize, WhiteSize * 4, WhitePixels });
			whiteTextureRequested = true;
		}
	}

	DrawList& Context::GetDrawList()
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 그릴 수 있다");
		return drawList;
	}

	const DrawData& Context::GetDrawData() const
	{
		RV_ASSERT(!inFrame && "EndFrame 뒤에 불러야 한다");
		return drawData;
	}
}
