// 화면 배율이 바뀌어도 앱의 코드는 그대로이고, 화면에 나오는 것은 픽셀에 맞는지 본다
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::Desk;
using Reverie::Test::TestFontSize;

namespace
{
	// Windows에서 고를 수 있는 것과, 딱 나누어떨어지지 않는 것
	constexpr std::array Scales = { 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f, 2.25f, 3.0f };

	bool IsWhole(float _value) { return _value == std::round(_value); }
	bool IsNear(float _a, float _b, float _tolerance = 0.01f) { return std::abs(_a - _b) <= _tolerance; }
	bool IsNear(const Rect& _a, const Rect& _b, float _tolerance = 0.01f)
	{
		return IsNear(_a.x, _b.x, _tolerance) && IsNear(_a.y, _b.y, _tolerance) && IsNear(_a.w, _b.w, _tolerance) && IsNear(_a.h, _b.h, _tolerance);
	}

	// 앞의 두 창은 붙어 있고 세 번째는 떠 있다. 둥근 모서리만 빼고 모든 것을 픽셀에 맞춰 그려야 한다.
	struct ScaleDesk : Desk
	{
		int                      clicks = 0;
		int                      tab = 0;
		float                    slider = 0.3f;
		bool                     checked = true;
		std::string              text = "ABAB";
		std::array<WidgetId, 3>  windows = {};
		WidgetId                 button = InvalidWidgetId;
		WidgetId                 input = InvalidWidgetId;
		WidgetId                 fitting = InvalidWidgetId;
		WidgetId                 menu = InvalidWidgetId;
		Rect                     floating = { 400, 200, 260, 190 };

		explicit ScaleDesk(float _scale)
		{
			display = { 1201, 801 };
			Theme& theme = context.GetTheme();
			theme.rounding = 0.0f;
			theme.rowRounding = 0.0f;
			theme.splitterSize = 1.0f;
			theme.paddingX = 6.0f;
			theme.paddingY = 3.0f;
			(void)context.AddFont(BuildTestFont(), TestFontSize);
			context.SetScale(_scale);
			context.SetDockLayout(DockNode::Row({ DockNode::Tabs({ "A", "AA" }, 0.37f), DockNode::Window("B", 0.63f) }));

			draw = [this]
			{
				context.BeginLayout("Main", context.GetDisplayRect(), { .direction = Direction::Column, .style = { .background = White } });
				DockSpace(context);
				context.EndLayout();
				windows = { context.GetId("A"), context.GetId("B"), context.GetId("BB") };
				{
					const WindowScope window(context, "A", { .minSize = { 20, 20 } });
					const std::array<std::string_view, 2> names = { "A", "BB" };
					(void)Tabs(context, "Tabs", tab, names);
					button = context.GetId("AB");
					clicks += Button(context, "AB");
					(void)Checkbox(context, "BA", checked);
					input = context.GetId("Text");
					(void)InputText(context, "Text", text);
					(void)Slider(context, "Slide", slider);
				}
				{
					const WindowScope window(context, "AA", { .minSize = { 20, 20 } });
				}
				{
					const WindowScope window(context, "B", { .minSize = { 20, 20 } });
					for (int i = 0; i < 80; ++i)
						Text(context, "A B A");
				}
				{
					const WindowScope window(context, "BB", { .rect = floating });
					fitting = context.GetId("Fitting");
					const ScrollScope scroll(context, "Fitting", { .height = Size::Fit(0, 100), .padding = Padding::All(3), .gap = 3, .style = { .border = Black } });
					Text(context, "A");
					Text(context, "B");
					menu = context.GetId("Menu");
					if (const PopupScope popup(context, "Menu", { .minWidth = 70 }); popup)
					{
						(void)MenuItem(context, "AB", { .checked = true });
						(void)MenuItem(context, "BA");
					}
				}
			};
			for (int i = 0; i < 3; ++i)
				Frame();
		}
	};

	// 픽셀 경계를 벗어난 꼭짓점의 수
	int CountOffGrid(const DrawData& _data)
	{
		int count = 0;
		for (const DrawList* list : _data.lists)
		{
			for (const Vertex& vertex : list->GetVertices())
				count += !IsWhole(vertex.position.x) || !IsWhole(vertex.position.y);
			for (const DrawCommand& command : list->GetCommands())
				count += !IsWhole(command.clipRect.x) || !IsWhole(command.clipRect.y) || !IsWhole(command.clipRect.w) || !IsWhole(command.clipRect.h);
		}
		return count;
	}
}

// ---------------------------------------------------------------- 단위와 픽셀

TEST(PixelGrid, LengthsAreWholePixels)
{
	const PixelGrid grid = { 1.5f };
	CHECK(grid.ToPixelLength(1.0f) == 1.0f);     // 1.5픽셀. 가는 선은 가늘게 남는다
	CHECK(grid.ToPixelLength(2.0f) == 3.0f);
	CHECK(grid.ToPixelLength(3.0f) == 4.0f);
	CHECK(PixelGrid{ 0.5f }.ToPixelLength(1.0f) == 1.0f);    // 사라지지 않는다
	CHECK(grid.ToPixelLength(0.0f) == 0.0f);
	CHECK(PixelGrid{}.ToPixelLength(1.3f) == 1.3f);          // 100%면 앱이 준 값 그대로다
}

TEST(PixelGrid, RoundTripIsExact)
{
	int wrong = 0;
	for (const float scale : Scales)
	{
		const PixelGrid grid = { scale };
		for (int i = -4000; i < 8000; ++i)
		{
			const float pixel = static_cast<float>(i);
			const Rect rect = { pixel, pixel * 0.5f - std::fmod(pixel * 0.5f, 1.0f), 37.0f, 1.0f };
			wrong += grid.ToPixel(pixel / scale) != pixel;
			wrong += !(grid.ToPixels(grid.FromPixels(rect)) == rect);
			wrong += grid.ToPixel(grid.Snap(pixel + 0.3f)) != std::round((pixel + 0.3f) * scale);
		}
	}
	CHECK(wrong == 0);
}

// ---------------------------------------------------------------- 글자

TEST(Scale, FontIsBakedAtPixelSize)
{
	Desk desk;
	Font* font = desk.context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	const Vec2 before = font->MeasureText("AB\nA");

	desk.context.SetScale(1.5f);
	CHECK(font->GetHeight() == 16.0f && font->GetAscent() == 12.0f && font->GetLineSpacing() == 18.0f);
	CHECK((font->MeasureText("AB\nA") == before));
	const Glyph& glyph = font->GetGlyph(U'A');
	CHECK(glyph.advance == 15.0f);
	CHECK(glyph.box.w == 13.0f && glyph.box.h == 15.0f);    // 1.5~13.5픽셀이라 가로는 한 칸이 더 걸친다

	Font* late = desk.context.AddFont(BuildTestFont(), TestFontSize);    // 배율이 정해진 뒤에 추가해도 같다
	REQUIRE(late != nullptr);
	CHECK(late->GetGlyph(U'A').advance == 15.0f);
}

TEST(Scale, AtlasTextureIsReused)
{
	Desk desk;
	Font* font = desk.context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	desk.draw = [&] { desk.context.GetDrawList().AddText(*font, { 0, 0 }, White, "AB"); };
	desk.Frame();
	REQUIRE(desk.context.GetDrawData().textureRequests.size() == 1);
	const TextureId texture = desk.context.GetDrawData().textureRequests[0].id;

	desk.context.SetScale(2.0f);
	desk.Frame();
	const auto& requests = desk.context.GetDrawData().textureRequests;
	REQUIRE(requests.size() == 1);
	CHECK(requests[0].id == texture && requests[0].kind == TextureRequestKind::Update);
	CHECK(requests[0].width == 1024 && requests[0].height == 1024);    // 예전 글자가 남지 않게 전부 보낸다
	CHECK(font->GetGlyph(U'A').box.w == 16.0f);

	desk.context.SetScale(2.0f);    // 그대로면 아무 일도 없다
	desk.Frame();
	CHECK(desk.context.GetDrawData().textureRequests.empty());
}

// ---------------------------------------------------------------- 화면

TEST(Scale, EverythingIsOnWholePixels)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		desk.context.OpenPopup(desk.menu, { 600, 300, 40, 20 });
		desk.Frame();
		desk.Frame();
		CHECK(desk.context.IsPopupOpen(desk.menu));
		CHECK((desk.context.GetDrawData().displaySize == Vec2{ 1201, 801 }));
		CHECK(CountOffGrid(desk.context.GetDrawData()) == 0);
	}
}

TEST(Scale, FittingContentDoesNotScroll)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		const auto fitting = desk.context.GetLayoutRect(desk.fitting);
		REQUIRE(fitting.has_value());
		CHECK(fitting->content.y <= fitting->rect.h);
		CHECK(IsNear(fitting->rect.h, 16.0f * 2.0f + 9.0f, 3.0f));
	}
}

TEST(Scale, DockedWindowsFillTheSpace)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		const PixelGrid& grid = desk.context.GetPixelGrid();
		const auto rectOf = [&](std::string_view _title) { return grid.ToPixels(desk.Shown(HashId("##Title", HashId(_title, InvalidWidgetId)))); };
		const Rect left = rectOf("A");
		const Rect right = rectOf("B");
		CHECK(!left.IsEmpty() && !right.IsEmpty());
		CHECK(right.Right() <= 1201.0f && right.Right() >= 1201.0f - 2.0f * scale);
		CHECK(desk.context.GetDetachedWindows().empty());
	}
}

TEST(Scale, WindowsKeepTheirSizeInUnits)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		const auto rect = desk.context.GetWindowRect(desk.windows[2]);
		REQUIRE(rect.has_value());
		CHECK(IsNear(*rect, desk.floating, 0.5f / scale + 0.01f));
		const Rect shown = desk.context.GetPixelGrid().ToPixels(*rect);
		CHECK(IsWhole(shown.x) && IsWhole(shown.y) && IsWhole(shown.w) && IsWhole(shown.h));
	}
}

// 그대로 두면 다음 프레임에도 똑같아야 한다. 오차가 쌓이면 스크롤이나 창이 저절로 움직인다.
TEST(Scale, NothingDriftsWhenIdle)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		const WidgetId body = HashId("##Body", desk.windows[1]);
		desk.context.SetScroll(body, 33.3f);
		desk.Frame();
		const DrawDataSnapshot before(desk.context.GetDrawData());
		const float scroll = desk.context.GetScroll(body);
		const Rect window = desk.context.GetWindowRect(desk.windows[2]).value_or(Rect{});
		for (int i = 0; i < 50; ++i)
			desk.Frame();
		CHECK(desk.context.GetScroll(body) == scroll);
		CHECK((desk.context.GetWindowRect(desk.windows[2]).value_or(Rect{}) == window));
		const auto& lists = desk.context.GetDrawData().lists;
		REQUIRE(lists.size() == before.Get().lists.size());
		bool same = true;
		for (std::size_t i = 0; i < lists.size(); ++i)
			same &= std::ranges::equal(lists[i]->GetVertices(), before.Get().lists[i]->GetVertices(), {}, &Vertex::position, &Vertex::position);
		CHECK(same);
	}
}

TEST(Scale, BordersHaveOneThickness)
{
	Desk desk;
	desk.context.SetScale(1.5f);
	desk.draw = [&]
	{
		for (int i = 0; i < 8; ++i)
			desk.context.GetDrawList().AddRect({ static_cast<float>(i) * 31.0f / 1.5f, 10.0f / 1.5f, 20.0f, 20.0f }, White, 0.0f, 1.0f);
	};
	desk.Frame();
	const auto& vertices = desk.context.GetDrawData().lists[0]->GetVertices();
	REQUIRE(vertices.size() == 8 * 8);
	int wrong = 0;
	for (std::size_t i = 0; i < vertices.size(); i += 2)    // 바깥 점과 안쪽 점이 번갈아 온다
		wrong += std::abs(vertices[i + 1].position.x - vertices[i].position.x) != 1.0f || std::abs(vertices[i + 1].position.y - vertices[i].position.y) != 1.0f;
	CHECK(wrong == 0);
}

// ---------------------------------------------------------------- 입력

TEST(Scale, MouseIsGivenInPixels)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		const Rect button = desk.context.GetPixelGrid().ToPixels(desk.Shown(desk.button));
		REQUIRE(!button.IsEmpty());
		desk.Click(button.x + 1, button.y + 1);
		desk.Click(button.Right() - 1, button.Bottom() - 1);
		CHECK(desk.clicks == 2);
		desk.Click(button.x - 2, button.y + 1);
		desk.Click(button.x + 1, button.Bottom() + 2);
		CHECK(desk.clicks == 2);
		CHECK(desk.context.WantsMouse({ button.x + 1, button.y + 1 }));
	}
}

TEST(Scale, CaretIsReportedInPixels)
{
	for (const float scale : Scales)
	{
		ScaleDesk desk(scale);
		desk.context.SetFocus(desk.input);
		desk.Frame();
		desk.Frame();
		desk.context.AddKey(Key::End);
		desk.Frame();
		desk.Frame();
		const Rect caret = desk.context.GetCaretRect();
		CHECK(IsWhole(caret.x) && IsWhole(caret.y) && IsWhole(caret.w) && IsWhole(caret.h));
		CHECK(IsNear(caret.h, 16.0f * scale, 1.0f));
		CHECK(CountOffGrid(desk.context.GetDrawData()) == 0);

		// 커서를 누르면 그 자리에 다시 놓인다
		desk.Click(caret.x, caret.y + 2);
		desk.Frame();
		CHECK((desk.context.GetCaretRect() == caret));
	}
}

TEST(Scale, MouseStaysOnScreenWhenScaleChanges)
{
	ScaleDesk desk(1.0f);
	desk.Move(300, 150);
	desk.context.SetScale(1.5f);
	CHECK((desk.context.GetInput().mousePosition == Vec2{ 200, 100 }));
	desk.Move(300, 150);
	CHECK((desk.context.GetInput().mouseDelta == Vec2{ 0, 0 }));
}

// ---------------------------------------------------------------- 별도의 OS 창

TEST(Scale, DetachedWindowsStayOnScreen)
{
	constexpr std::array<Rect, 1> Screens = { Rect{ 0, 0, 2560, 1400 } };
	for (const float scale : Scales)
	{
		ScaleDesk desk(1.0f);
		desk.context.SetDesktop({ 100, 100 }, Screens);
		desk.context.SetWindowRect(desk.windows[2], { 1300, 90, 260, 190 });
		desk.Frame();
		desk.Frame();
		REQUIRE(desk.context.GetDetachedWindows().size() == 1);
		CHECK((desk.context.GetDetachedWindows()[0].rect == Rect{ 1300, 90, 260, 190 }));

		desk.context.SetScale(scale);
		desk.context.SetDesktop({ 100, 100 }, Screens);
		desk.Frame();
		desk.Frame();
		REQUIRE(desk.context.GetDetachedWindows().size() == 1);
		const DetachedWindow& detached = desk.context.GetDetachedWindows()[0];
		CHECK(IsNear(detached.rect, { 1300, 90, 260 * scale, 190 * scale }, 0.51f));
		CHECK(IsWhole(detached.rect.x) && IsWhole(detached.rect.y) && IsWhole(detached.rect.w) && IsWhole(detached.rect.h));
		CHECK((detached.drawData.displaySize == Vec2{ detached.rect.w, detached.rect.h }));
		CHECK(CountOffGrid(detached.drawData) == 0);

		// 앱의 창이 움직여도 화면의 제자리에 남는다
		desk.context.SetDesktop({ 133, 87 }, Screens);
		desk.Frame();
		REQUIRE(desk.context.GetDetachedWindows().size() == 1);
		CHECK(IsNear(desk.context.GetDetachedWindows()[0].rect, { 1300 - 33, 90 + 13, 260 * scale, 190 * scale }, 0.51f));
	}
}

// 화면 끝에 딱 붙은 것이 나눗셈 오차 때문에 밖으로 나간 것이 되면 OS 창이 깜빡이며 생긴다
TEST(Scale, TouchingTheEdgeIsNotOutside)
{
	constexpr std::array<Rect, 1> Screens = { Rect{ 0, 0, 2560, 1400 } };
	for (const float scale : Scales)
	{
		int detached = 0;
		for (int width = 1180; width < 1230; ++width)
		{
			ScaleDesk desk(scale);
			desk.display = { static_cast<float>(width), 801 };
			desk.context.SetDesktop({ 100, 100 }, Screens);
			const Vec2 size = desk.context.GetDisplaySize();
			desk.context.SetWindowRect(desk.windows[2], { static_cast<float>(width) / scale - 260.0f, size.y - 200.0f, 260, 200 });
			desk.context.OpenPopup(desk.menu, { static_cast<float>(width) / scale - 10.0f, size.y - 20.0f, 10, 20 });
			desk.Frame();
			desk.Frame();
			for (const DetachedWindow& window : desk.context.GetDetachedWindows())
				detached += window.id == desk.menu;
		}
		CHECK(detached == 0);
	}
}
