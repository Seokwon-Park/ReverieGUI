#pragma once
#include <cstdint>

#include "ReverieGUI/DrawList.h"
#include "ReverieGUI/Types.h"

namespace Reverie
{
	// UI 하나의 모든 상태. 전역 상태가 없으므로 여러 개를 만들어도 서로 섞이지 않는다.
	//
	//   Reverie::Context context;
	//   while (running)
	//   {
	//       context.BeginFrame(deltaTime, windowSize);
	//       context.GetDrawList().AddRectFilled({ 10, 10, 100, 30 }, Reverie::White);
	//       context.EndFrame();
	//       renderer.Render(context.GetDrawData());   // 백엔드
	//   }
	class Context
	{
	public:
		Context() = default;
		~Context();

		// 위젯과 백엔드가 주소로 참조하므로 복사와 이동을 막는다
		Context(const Context&) = delete;
		Context& operator=(const Context&) = delete;

		// 프레임. 반드시 BeginFrame -> EndFrame 순서로 짝을 맞춘다.
		// _deltaTime은 초, _displaySize는 픽셀. 최소화된 창처럼 크기가 0이어도 된다.
		void BeginFrame(float _deltaTime, Vec2 _displaySize);
		void EndFrame();

		// 그리기. GetDrawList는 프레임 안에서, GetDrawData는 EndFrame 뒤에 부른다.
		[[nodiscard]] DrawList&       GetDrawList();
		[[nodiscard]] const DrawData& GetDrawData() const;

		// 상태 조회
		[[nodiscard]] bool          IsInFrame() const { return inFrame; }
		[[nodiscard]] std::uint64_t GetFrameCount() const { return frameCount; }   // 지금까지 시작한 프레임 수
		[[nodiscard]] float         GetDeltaTime() const { return deltaTime; }
		[[nodiscard]] Vec2          GetDisplaySize() const { return displaySize; }
		[[nodiscard]] Rect          GetDisplayRect() const { return { 0.0f, 0.0f, displaySize.x, displaySize.y }; }

	private:
		Vec2          displaySize;
		float         deltaTime = 0.0f;
		std::uint64_t frameCount = 0;
		bool          inFrame = false;

		DrawList drawList;
		DrawData drawData;
		bool     whiteTextureRequested = false;
	};
}
