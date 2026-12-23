// 렌더러 백엔드가 모두 통과해야 하는 테스트. 작은 그림에 그리고 픽셀을 읽어 비교한다.
//
// 백엔드마다 아래를 가진 Target을 만들고 RENDERER_TESTS(이름, Target)를 부른다.
//   static bool IsAvailable()                              이 PC에서 돌릴 수 있는가
//   bool Create(int size)                                  디바이스, size x size 그림, 렌더러를 만든다
//   bool Render(const DrawData&)                           검은 바탕에 그리고 pixels로 읽어 온다
//   TextureId AddTexture(int width, int height, const Color*)
//   int GetErrorCount()                                    디버그 계층이 알린 문제의 수. 계층이 없으면 0
//   std::vector<Color> pixels, int size                    TargetBase에 있다
#pragma once
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestFont.h"
#include "TestFramework.h"

namespace Reverie::Test
{
	struct TargetBase
	{
		int                size = 0;
		std::vector<Color> pixels;

		void  Resize(int _size) { size = _size; pixels.assign(static_cast<std::size_t>(_size) * _size, Color{}); }
		Color At(int _x, int _y) const { return pixels[static_cast<std::size_t>(_y) * size + _x]; }
	};

	inline constexpr Color Red = Color::FromBytes(255, 0, 0);
	inline constexpr Color Green = Color::FromBytes(0, 255, 0);
	inline constexpr Color Orange = Color::FromBytes(200, 100, 50);

	template<typename Target, typename Func>
	bool DrawFrame(Target& _target, Context& _context, Func _draw)
	{
		_context.BeginFrame(0.0f, { static_cast<float>(_target.size), static_cast<float>(_target.size) });
		_draw(_context.GetDrawList());
		_context.EndFrame();
		return _target.Render(_context.GetDrawData());
	}

	// _isInside인 픽셀만 _color이고 나머지는 검은색이어야 한다. 틀린 픽셀의 수를 돌려준다.
	template<typename Func>
	int CountWrong(const TargetBase& _target, Color _color, Func _isInside)
	{
		int wrong = 0;
		for (int y = 0; y < _target.size; ++y)
			for (int x = 0; x < _target.size; ++x)
				wrong += !(_target.At(x, y) == (_isInside(x, y) ? _color : Black));
		return wrong;
	}

	template<typename Target>
	struct RendererTests
	{
		static constexpr int Size = 64;

		static void RectCoversExactPixels()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			REQUIRE(DrawFrame(target, context, [](DrawList& _list) { _list.AddRectFilled({ 10, 20, 30, 8 }, Orange); }));

			// 위치, 크기, 위아래 방향, 색 채널 순서
			CHECK(CountWrong(target, Orange, [](int _x, int _y) { return _x >= 10 && _x < 40 && _y >= 20 && _y < 28; }) == 0);
			CHECK(target.GetErrorCount() == 0);
		}

		static void ClipRectLimitsPixels()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			REQUIRE(DrawFrame(target, context, [](DrawList& _list)
			{
				_list.PushClipRect({ 8, 4, 16, 10 });    // 위아래가 대칭이 아니어야 뒤집힌 것을 잡는다
				_list.AddRectFilled({ 0, 0, 64, 64 }, Orange);
				_list.PopClipRect();
				_list.AddRectFilled({ 40, 40, 4, 4 }, Orange);    // Pop한 뒤에는 잘리지 않는다
			}));
			CHECK(CountWrong(target, Orange, [](int _x, int _y)
			{
				return (_x >= 8 && _x < 24 && _y >= 4 && _y < 14) || (_x >= 40 && _x < 44 && _y >= 40 && _y < 44);
			}) == 0);
			CHECK(target.GetErrorCount() == 0);
		}

		static void LaterShapesAreOnTopAndBlend()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			REQUIRE(DrawFrame(target, context, [](DrawList& _list)
			{
				_list.AddRectFilled({ 0, 0, 32, 32 }, Red);
				_list.AddRectFilled({ 0, 0, 16, 16 }, Green);
				_list.AddRectFilled({ 16, 16, 16, 16 }, Color::FromBytes(0, 0, 255, 128));
			}));
			CHECK(target.At(4, 4) == Green);
			const Color blended = target.At(20, 20);
			CHECK(std::abs(blended.R() - 127) <= 1 && blended.G() == 0 && std::abs(blended.B() - 128) <= 1);
			CHECK(blended.A() == 255);
			CHECK(target.GetErrorCount() == 0);
		}

		static void RoundedCornersAndBorders()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			REQUIRE(DrawFrame(target, context, [](DrawList& _list)
			{
				_list.AddRectFilled({ 0, 0, 30, 30 }, Red, 10.0f);
				_list.AddRect({ 32, 32, 30, 30 }, Green, 0.0f, 2.0f);
			}));
			CHECK(target.At(0, 0) == Black && target.At(29, 0) == Black && target.At(0, 29) == Black && target.At(29, 29) == Black);
			CHECK(target.At(15, 0) == Red && target.At(0, 15) == Red && target.At(15, 15) == Red);
			CHECK(target.At(32, 32) == Green && target.At(33, 33) == Green && target.At(61, 61) == Green);
			CHECK(target.At(34, 34) == Black && target.At(47, 47) == Black);
			CHECK(target.At(62, 47) == Black && target.At(31, 47) == Black);
			CHECK(target.GetErrorCount() == 0);
		}

		static void AppTextureIsDrawnUpright()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			const Color texels[4] = { Red, Green, Orange, White };    // 왼쪽 위, 오른쪽 위, 왼쪽 아래, 오른쪽 아래
			const TextureId texture = target.AddTexture(2, 2, texels);
			REQUIRE(texture != InvalidTexture);

			REQUIRE(DrawFrame(target, context, [&](DrawList& _list) { _list.AddImage(texture, { 0, 0, 64, 64 }); }));
			CHECK(target.At(2, 2) == Red);
			CHECK(target.At(61, 2) == Green);
			CHECK(target.At(2, 61) == Orange);
			CHECK(target.At(61, 61) == White);
			CHECK(target.GetErrorCount() == 0);
		}

		// 텍스처가 바뀔 때마다 알맞은 것이 묶이고, 디스크립터 자리가 모자라면 늘어난다
		static void ManyTexturesInOneFrame()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			std::vector<TextureId> textures;
			const auto colorOf = [](int _i) { return Color::FromBytes(static_cast<std::uint8_t>(_i), static_cast<std::uint8_t>(255 - _i), 100); };
			for (int i = 0; i < 100; ++i)
			{
				const Color texel = colorOf(i);
				textures.push_back(target.AddTexture(1, 1, &texel));
				REQUIRE(textures.back() != InvalidTexture);
			}
			for (int count : { 3, 100, 100, 100, 100 })    // 같은 자리를 다시 쓰는 프레임까지
			{
				REQUIRE(DrawFrame(target, context, [&](DrawList& _list)
				{
					for (int i = 0; i < count; ++i)
						_list.AddImage(textures[i], { static_cast<float>(i % 10 * 6), static_cast<float>(i / 10 * 6), 6, 6 });
				}));
				int wrong = 0;
				for (int i = 0; i < 100; ++i)
					wrong += !(target.At(i % 10 * 6 + 3, i / 10 * 6 + 3) == (i < count ? colorOf(i) : Black));
				CHECK(wrong == 0);
			}
			CHECK(target.GetErrorCount() == 0);
		}

		static void TextCoversExactPixels()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			Font* font = context.AddFont(BuildTestFont(), TestFontSize);
			REQUIRE(font != nullptr);
			const auto inA = [](int _x, int _y) { return _x >= 11 && _x < 19 && _y >= 22 && _y < 32; };
			const auto inB = [](int _x, int _y) { return _x >= 20 && _x < 28 && _y >= 28 && _y < 32; };

			REQUIRE(DrawFrame(target, context, [&](DrawList& _list) { _list.AddText(*font, { 10, 20 }, Orange, "A"); }));
			CHECK(CountWrong(target, Orange, inA) == 0);

			// 이미 만든 텍스처에 B만 더해진다. A는 그대로 남아 있어야 한다.
			REQUIRE(DrawFrame(target, context, [&](DrawList& _list) { _list.AddText(*font, { 10, 20 }, Orange, "AB"); }));
			CHECK(CountWrong(target, Orange, [&](int _x, int _y) { return inA(_x, _y) || inB(_x, _y); }) == 0);
			CHECK(target.GetErrorCount() == 0);
		}

		static void BuffersGrowAcrossFrames()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			for (int count : { 1, 5000, 3, 9000, 2 })
			{
				REQUIRE(DrawFrame(target, context, [&](DrawList& _list)
				{
					for (int i = 0; i < count - 1; ++i)
						_list.AddRectFilled({ 0, 0, 8, 8 }, Red);
					_list.AddRectFilled({ 0, 0, 8, 8 }, Green);    // 마지막 것이 보여야 한다
				}));
				CHECK(CountWrong(target, Green, [](int _x, int _y) { return _x < 8 && _y < 8; }) == 0);
			}
			CHECK(target.GetErrorCount() == 0);
		}

		// 최소화된 채로 시작한 앱. 흰 텍스처 요청은 이 프레임에만 나온다.
		static void ZeroSizeFrameStillCreatesTextures()
		{
			Target target;
			Context context;
			REQUIRE(target.Create(Size));
			context.BeginFrame(0.0f, { 0, 0 });
			context.GetDrawList().AddRectFilled({ 0, 0, 8, 8 }, Red);
			context.EndFrame();
			REQUIRE(target.Render(context.GetDrawData()));
			REQUIRE(DrawFrame(target, context, [](DrawList& _list) { _list.AddRectFilled({ 0, 0, 8, 8 }, Red); }));
			CHECK(CountWrong(target, Red, [](int _x, int _y) { return _x < 8 && _y < 8; }) == 0);
			CHECK(target.GetErrorCount() == 0);
		}
	};

	// 앞 프레임의 명령을 GPU가 시작도 하기 전에 다음 프레임을 만든다. 버퍼나 텍스처를 덮어쓰면 앞 프레임의 그림이 깨진다.
	// Target에 다음이 더 필요하다. 칸은 framesInFlight개, 즉 두 개다.
	//   std::uint32_t framesInFlight              Create에서 렌더러에 넘긴다. 처음에는 칸의 수
	//   bool Record(int slot, const DrawData&, std::uint32_t window)
	//                                             칸마다 따로 있는 그림에 그리는 명령을 만들기만 한다
	//   bool Execute()                            만든 것을 차례로 실행하고 끝날 때까지 기다린다
	//   bool Read(int slot)                       그 칸의 그림을 pixels로 읽어 온다
	//
	// _separateWindows면 두 칸은 같은 프레임에 그리는 서로 다른 OS 창이다
	template<typename Target>
	void FramesInFlightAreIndependent(bool _separateWindows = false)
	{
		Target target;
		Context context;
		if (_separateWindows)
			target.framesInFlight = 1;
		REQUIRE(target.Create(64));
		Font* font = context.AddFont(BuildTestFont(), TestFontSize);
		REQUIRE(font != nullptr);
		const Color texels[2] = { Red, Green };
		const TextureId textures[2] = { target.AddTexture(1, 1, &texels[0]), target.AddTexture(1, 1, &texels[1]) };
		const char* const lines[3][2] = { { "A", "AB" }, { "?A", "A" }, { "BA", "?" } };    // 새 글자가 나올 때마다 텍스처가 바뀐다

		for (int round = 0; round < 3; ++round)
		{
			const auto width = [&](int _slot) { return static_cast<float>(8 + round * 16 + _slot * 8); };
			for (int slot = 0; slot < 2; ++slot)
			{
				context.BeginFrame(0.0f, { 64, 64 });
				DrawList& list = context.GetDrawList();
				for (int i = 0; i < round * slot * 3000; ++i)    // 한쪽 버퍼만 커진다
					list.AddRectFilled({ 60, 60, 1, 1 }, Orange);
				list.AddRectFilled({ 0, 0, width(slot), 8 }, slot == 0 ? Orange : White);
				list.AddImage(textures[(slot + round) % 2], { 0, 8, 8, 8 });
				list.AddText(*font, { 0, 20 }, White, lines[round][slot]);
				context.EndFrame();
				REQUIRE(target.Record(slot, context.GetDrawData(), _separateWindows ? static_cast<std::uint32_t>(slot) : 0));
			}
			REQUIRE(target.Execute());
			for (int slot = 0; slot < 2; ++slot)
			{
				REQUIRE(target.Read(slot));
				const int edge = static_cast<int>(width(slot));
				CHECK(target.At(edge - 1, 4) == (slot == 0 ? Orange : White) && target.At(edge, 4) == Black);
				CHECK(target.At(4, 12) == texels[(slot + round) % 2]);
				CHECK(target.At(4, 26) == (lines[round][slot][0] == 'B' ? Black : White));    // B는 낮아서 이 높이에 없다
				CHECK(target.At(4, 30) == White);
			}
		}
		CHECK(target.GetErrorCount() == 0);
	}

	// 창, 글자, 위젯, 클립, 반투명이 모두 있는 화면. 여러 DrawList로 나뉜다.
	inline void DrawSampleScreen(Context& _context, float _size)
	{
		static float value = 0.6f;
		static bool  checked = true;
		_context.BeginFrame(1.0f / 60.0f, { _size, _size });
		_context.BeginLayout("Root", { 0, 0, _size, _size }, { .padding = Padding::All(8), .gap = 6 });
		Text(_context, "AB A?B BA");
		(void)Button(_context, "AB");
		(void)Checkbox(_context, "BA", checked);
		(void)Slider(_context, "A", value);
		_context.EndLayout();
		for (int i = 0; i < 2; ++i)
		{
			const std::string title = i == 0 ? "AAB" : "BBA";
			const float offset = 60.0f + 50.0f * static_cast<float>(i);
			if (const WindowScope window(_context, title, { .rect = { offset, offset, 120, 100 } }); window)
			{
				(void)Button(_context, "A");
				for (int line = 0; line < 8; ++line)    // 넘쳐서 잘린다
					Text(_context, "ABBA AB A");
			}
		}
		_context.EndFrame();
	}
}

#define RENDERER_TEST(_suite, _target, _name)                       \
	TEST(_suite, _name)                                             \
	{                                                               \
		if (!_target::IsAvailable())                                \
			SKIP("no " #_suite " driver");                          \
		::Reverie::Test::RendererTests<_target>::_name();           \
	}

#define RENDERER_TESTS(_suite, _target)                             \
	RENDERER_TEST(_suite, _target, RectCoversExactPixels)           \
	RENDERER_TEST(_suite, _target, ClipRectLimitsPixels)            \
	RENDERER_TEST(_suite, _target, LaterShapesAreOnTopAndBlend)     \
	RENDERER_TEST(_suite, _target, RoundedCornersAndBorders)        \
	RENDERER_TEST(_suite, _target, AppTextureIsDrawnUpright)        \
	RENDERER_TEST(_suite, _target, ManyTexturesInOneFrame)          \
	RENDERER_TEST(_suite, _target, TextCoversExactPixels)           \
	RENDERER_TEST(_suite, _target, BuffersGrowAcrossFrames)         \
	RENDERER_TEST(_suite, _target, ZeroSizeFrameStillCreatesTextures)
