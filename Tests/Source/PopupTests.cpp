#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestContext.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::Desk;
using Reverie::Test::TestFontSize;

namespace
{
	constexpr std::array<std::string_view, 3> Items = { "A", "B", "C" };

	void RightClick(Desk& _desk, Vec2 _from, Vec2 _to)
	{
		_desk.Move(_from.x, _from.y);
		_desk.context.AddMouseButton(MouseButton::Right, true);
		_desk.Frame();
		_desk.Move(_to.x, _to.y);
		_desk.context.AddMouseButton(MouseButton::Right, false);
		_desk.Frame();
	}

	// 바탕에 (100, 100, 200, 12)인 콤보와 그 아래로 화면을 덮는 버튼. 글꼴이 없어서 목록의 한 줄은 6이다.
	// 목록은 (100, 114)에 열리고 테두리 1과 여백 4 안쪽의 첫 줄은 119부터다.
	struct ComboDesk : Desk
	{
		int      index = 0;
		int      changes = 0;
		int      clicksBack = 0;
		WidgetId popup = InvalidWidgetId;
		WidgetId back = InvalidWidgetId;

		ComboDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
				popup = HashId("##Popup", context.GetId("##Combo"));
				changes += Combo(context, "##Combo", index, Items);
				back = context.GetId("Back");
				clicksBack += Button(context, "Back", Size::Grow());
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		bool IsOpen() const { return context.IsPopupOpen(popup); }
	};
}

TEST(Popup, ComboOpensAndSelects)
{
	ComboDesk desk;
	desk.Click(150, 105);
	CHECK(desk.IsOpen());
	CHECK((desk.Shown(desk.popup) == Rect{ 100, 114, 200, 28 }));
	CHECK((desk.Shown(desk.back) == Rect{ 100, 112, 200, 12 }));    // 바깥 레이아웃은 그대로다
	CHECK(desk.context.GetDrawData().lists.size() == 2);

	desk.Click(150, 128);                   // 둘째 줄. 뒤에는 Back이 없다
	CHECK(!desk.IsOpen() && desk.index == 1 && desk.changes == 1);
	desk.Click(150, 105);
	desk.Click(150, 122);                   // 첫째 줄은 Back과 겹친다
	CHECK(desk.index == 0 && desk.changes == 2 && desk.clicksBack == 0);
	desk.Click(150, 105);
	desk.Click(150, 122);                   // 이미 고른 것이면 바뀌지 않고 닫힌다
	CHECK(!desk.IsOpen() && desk.changes == 2);
}

TEST(Popup, OutsidePressOnlyCloses)
{
	ComboDesk desk;
	desk.Click(150, 105);
	desk.Click(150, 105);                   // 연 칸을 다시 눌러도 또 열리지 않는다
	CHECK(!desk.IsOpen());
	desk.Click(150, 105);
	CHECK(desk.IsOpen());
	desk.Click(150, 113);                   // 목록 바로 위에 남은 Back의 첫 두 줄
	CHECK(!desk.IsOpen() && desk.clicksBack == 0);
	desk.Click(150, 113);
	CHECK(desk.clicksBack == 1);
}

TEST(Popup, ComboWithoutSelection)
{
	ComboDesk desk;
	desk.index = -1;
	desk.Click(150, 105);
	desk.Click(150, 134);
	CHECK(desk.index == 2 && desk.changes == 1);
}

TEST(Popup, ClosesWhenOwnerIsGoneOrWindowLosesFocus)
{
	ComboDesk desk;
	desk.Click(150, 105);
	const auto draw = desk.draw;
	desk.draw = [] {};
	desk.Frame();
	CHECK(!desk.IsOpen());

	desk.draw = draw;
	desk.Frame();
	desk.Click(150, 105);
	CHECK(desk.IsOpen());
	desk.context.AddWindowFocus(false);
	desk.Frame();
	CHECK(!desk.IsOpen());
}

TEST(Popup, StaysOnScreenAndAwayFromAnchor)
{
	const auto shown = [](const std::optional<Rect>& _anchor, Vec2 _mouse, float _height, float _maxHeight = Size::Unlimited)
	{
		Desk desk;
		WidgetId id = InvalidWidgetId;
		desk.draw = [&]
		{
			id = desk.context.GetId("P");
			const PopupScope popup(desk.context, "P", { .maxHeight = _maxHeight, .padding = {} });
			if (popup)
				const BoxScope box(desk.context, { .width = Size::Fixed(98), .height = Size::Fixed(_height - 2.0f) });
		};
		desk.Move(_mouse.x, _mouse.y);
		if (_anchor)
			desk.context.OpenPopup(id, *_anchor);
		else
			desk.context.OpenPopup(id);
		desk.Frame();
		return desk.Shown(id);
	};
	const Rect middle = { 300, 200, 50, 20 };
	const Rect low = { 300, 500, 50, 20 };
	CHECK((shown(middle, {}, 100) == Rect{ 300, 222, 100, 100 }));
	CHECK((shown(low, {}, 100) == Rect{ 300, 398, 100, 100 }));           // 아래가 모자라면 위로
	CHECK((shown(Rect{ 760, 200, 50, 20 }, {}, 100) == Rect{ 700, 222, 100, 100 }));
	CHECK((shown(low, {}, 900) == Rect{ 300, 0, 100, 498 }));             // 넓은 쪽을 다 쓰고 스크롤한다
	CHECK((shown(middle, {}, 100, 60) == Rect{ 300, 222, 100, 60 }));
	CHECK((shown({}, { 400, 300 }, 100) == Rect{ 400, 302, 100, 100 }));
	CHECK((shown({}, { 400, 300 }, 500) == Rect{ 400, 100, 100, 500 }));  // 마우스 위치에 연 것은 화면 높이를 다 쓴다
}

TEST(Popup, LongListOpensAtSelectionAndTakesWheel)
{
	Desk desk;
	int index = 50;
	WidgetId popup = InvalidWidgetId;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 400 });
		popup = HashId("##Popup", desk.context.GetId("##Combo"));
		Combo(desk.context, "##Combo", index, 100, [](int) { return std::string_view("Same"); }, { .maxHeight = 50 });
		desk.context.EndLayout();
	};
	const auto scroll = [&] { return desk.context.GetScroll(HashId("##Body", popup)); };
	desk.Frame();
	desk.Press(150, 105);
	CHECK(scroll() == 278.0f);              // 50번 줄의 가운데 303이 목록의 가운데 25에 온다
	desk.Release();
	desk.Move(150, 130);
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(scroll() == 338.0f);
	index = 0;
	desk.Click(400, 400);
	desk.Press(150, 105);
	CHECK(scroll() == 0.0f);
}

TEST(Popup, BlocksEverythingBehind)
{
	Desk desk;
	WidgetId list = InvalidWidgetId;
	bool hovered = false;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", desk.context.GetDisplayRect());
		{
			list = desk.context.GetId("List");
			const ScrollScope scroll(desk.context, "List");
			hovered = desk.context.ButtonBehavior(1, { 0, 0, 800, 600 }).hovered;
			const BoxScope tall(desk.context, { .height = Size::Fixed(5000) });
		}
		desk.context.EndLayout();
		const PopupScope popup(desk.context, "P");
	};
	desk.Move(400, 400);
	CHECK(hovered);
	desk.context.OpenPopup(desk.context.GetId("P"), { 10, 10, 10, 10 });
	desk.Move(401, 400);
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(!hovered && desk.context.GetScroll(list) == 0.0f);
	desk.context.CloseAllPopups();
	desk.Move(400, 400);
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(hovered && desk.context.GetScroll(list) == 60.0f);
}

TEST(Popup, NestedComboClosesAlone)
{
	Desk desk;
	int index = 0;
	const WidgetId parent = desk.context.GetId("P");
	WidgetId combo = InvalidWidgetId;
	desk.draw = [&]
	{
		if (const PopupScope popup(desk.context, "P", { .minWidth = 200 }); popup)
		{
			combo = desk.context.GetId("##Combo");
			Combo(desk.context, "##Combo", index, Items);
			const BoxScope space(desk.context, { .height = Size::Fixed(200) });
		}
	};
	desk.context.OpenPopup(parent, { 100, 88, 200, 10 });
	desk.Frame();
	const WidgetId list = HashId("##Popup", combo);
	const Rect field = desk.Shown(combo);
	CHECK((field == Rect{ 105, 105, 190, 12 }));

	desk.Click(150, 110);
	CHECK(desk.context.IsPopupOpen(parent) && desk.context.IsPopupOpen(list));
	desk.Click(150, 110);                   // 부모를 누르면 자식만 닫힌다
	CHECK(desk.context.IsPopupOpen(parent) && !desk.context.IsPopupOpen(list));
	desk.Click(150, 110);
	desk.Click(150, 119 + 5 + 6 + 3);
	CHECK(index == 1);
	CHECK(desk.context.IsPopupOpen(parent) && !desk.context.IsPopupOpen(list));

	desk.Click(150, 110);
	desk.context.AddKey(Key::Escape);       // Esc는 하나씩 닫는다
	desk.Frame();
	CHECK(desk.context.IsPopupOpen(parent) && !desk.context.IsPopupOpen(list));
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.context.IsPopupOpen(parent));

	desk.context.OpenPopup(parent, { 100, 88, 200, 10 });
	desk.Frame();
	desk.Click(150, 110);
	desk.Click(700, 500);                   // 밖을 누르면 모두 닫힌다
	CHECK(!desk.context.IsPopupOpen(parent) && !desk.context.IsPopupOpen(list));
}

TEST(Popup, RightClickMenu)
{
	Desk desk;
	int chosen = 0;
	int disabled = 0;
	WidgetId left = InvalidWidgetId;
	WidgetId right = InvalidWidgetId;
	WidgetId menu = InvalidWidgetId;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 0, 0, 400, 300 });
		left = context.GetId("L");
		right = context.GetId("R");
		menu = context.GetId("Menu");
		{
			const BoxScope a(context, { .width = Size::Grow(), .height = Size::Grow() }, left);
		}
		{
			const BoxScope b(context, { .width = Size::Grow(), .height = Size::Grow() }, right);
		}
		if (context.IsRightClicked(left))
			context.OpenPopup(menu);
		if (const PopupScope popup(context, "Menu", { .minWidth = 100 }); popup)
		{
			disabled += MenuItem(context, "Off", { .enabled = false });
			chosen += MenuItem(context, "On", { .shortcut = "Ctrl+O" });
			Separator(context);
		}
		context.EndLayout();
	};
	desk.Frame();
	RightClick(desk, { 300, 50 }, { 300, 50 });
	CHECK(!desk.context.IsPopupOpen(menu));
	RightClick(desk, { 300, 50 }, { 50, 50 });      // 다른 곳에서 누르고 끌고 온 것
	CHECK(!desk.context.IsPopupOpen(menu));
	RightClick(desk, { 50, 50 }, { 50, 50 });
	REQUIRE(desk.context.IsPopupOpen(menu));
	CHECK((desk.Shown(menu) == Rect{ 50, 52, 100, 2 + 8 + 6 + 6 + 9 }));

	desk.Click(80, 60);                     // 꺼진 항목은 닫지도 않는다
	CHECK(disabled == 0 && desk.context.IsPopupOpen(menu));
	RightClick(desk, { 20, 200 }, { 20, 200 });     // 열려 있어도 다른 곳을 우클릭하면 그곳으로 옮겨 간다
	REQUIRE(desk.context.IsPopupOpen(menu));
	CHECK(desk.Shown(menu).x == 20.0f && desk.Shown(menu).y == 202.0f);
	desk.Click(50, 216);
	CHECK(chosen == 1 && !desk.context.IsPopupOpen(menu));
}

TEST(Popup, KeyboardFocusSurvivesMenu)
{
	Desk desk;
	std::string text = "ab";
	std::string inner = "cd";
	WidgetId field = InvalidWidgetId;
	WidgetId innerField = InvalidWidgetId;
	int chosen = 0;
	const WidgetId menu = desk.context.GetId("Menu");
	desk.context.AddFont(BuildTestFont(), TestFontSize);
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 0, 0, 300, 40 });
		field = desk.context.GetId("##Text");
		InputText(desk.context, "##Text", text);
		desk.context.EndLayout();
		if (const PopupScope popup(desk.context, "Menu", { .minWidth = 200 }); popup)
		{
			innerField = desk.context.GetId("##Inner");
			InputText(desk.context, "##Inner", inner);
			chosen += MenuItem(desk.context, "A");
		}
	};
	desk.Frame();
	desk.context.SetFocus(field);
	desk.context.AddCharacter(U'x');
	desk.Frame();
	const std::string edited = text;
	CHECK(edited != "ab");
	const auto open = [&]
	{
		desk.context.OpenPopup(menu, { 100, 90, 10, 10 });
		desk.Frame();
	};
	open();
	desk.context.AddKey(Key::Escape);       // 메뉴를 닫을 뿐 편집을 되돌리지 않는다
	desk.Frame();
	CHECK(!desk.context.IsPopupOpen(menu) && desk.context.GetFocusId() == field && text == edited);

	open();
	const Rect popup = desk.Shown(menu);
	desk.Click(popup.x + 50, popup.Bottom() - 10);
	CHECK(chosen == 1 && desk.context.GetFocusId() == field);
	open();
	desk.Click(600, 500);                   // 닫기만 한 클릭도 편집을 끝내지 않는다
	CHECK(!desk.context.IsPopupOpen(menu) && desk.context.GetFocusId() == field);

	// 팝업 안에서 편집하는 중이면 Esc는 편집부터 끝낸다
	open();
	desk.Click(popup.x + 50, popup.y + 15);
	CHECK(desk.context.GetFocusId() == innerField);
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(desk.context.IsPopupOpen(menu) && desk.context.GetFocusId() == InvalidWidgetId);
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.context.IsPopupOpen(menu));
}

TEST(Popup, OpensOverWindowsFromInside)
{
	Desk desk;
	int index = 0;
	int behind = 0;
	WidgetId popup = InvalidWidgetId;
	const WidgetId a = desk.context.GetId("A");
	desk.draw = [&]
	{
		{
			const WindowScope window(desk.context, "A", { .rect = { 100, 100, 200, 100 }, .padding = Padding::All(12), .gap = 8 });
			popup = HashId("##Popup", desk.context.GetId("##Combo"));
			Combo(desk.context, "##Combo", index, Items);
		}
		const WindowScope window(desk.context, "B", { .rect = { 90, 145, 300, 200 }, .padding = Padding::All(12), .gap = 8 });
		behind += Button(desk.context, "Hit", Size::Grow());
	};
	desk.Frame();
	desk.Click(200, 130);                   // A의 콤보. 목록은 B 위로 펼쳐진다
	REQUIRE(desk.context.IsPopupOpen(popup));
	CHECK(desk.context.GetActiveWindow() == a);
	const Rect list = desk.Shown(popup);
	CHECK(list.y == 139.0f && desk.context.GetDrawData().lists.size() == 3);
	desk.Click(200, list.Bottom() - 8);
	CHECK(index == 2 && behind == 0);
	CHECK(desk.context.GetActiveWindow() == a);
}

TEST(Tooltip, AppearsAfterResting)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	bool clicked = false;
	const auto frame = [&](float _delta)
	{
		context.BeginFrame(_delta, { 800, 600 });
		clicked = Button(context, "A", Rect{ 100, 100, 50, 20 });
		Tooltip(context, "A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A A");
		(void)Button(context, "B", Rect{ 100, 120, 50, 20 });
		context.EndFrame();
	};
	const auto isShown = [&] { return context.GetDrawData().lists.size() == 2; };
	context.AddMousePosition({ 120, 110 });
	frame(0.0f);
	frame(0.3f);
	CHECK(!isShown());
	frame(0.3f);
	frame(0.0f);
	REQUIRE(isShown());

	float left = 1000.0f;
	float right = 0.0f;
	float top = 1000.0f;
	for (const Vertex& vertex : context.GetDrawData().lists[1]->GetVertices())
	{
		left = std::min(left, vertex.position.x);
		right = std::max(right, vertex.position.x);
		top = std::min(top, vertex.position.y);
	}
	CHECK(left == 120.0f && top == 132.0f && right - left <= 360.0f);

	// 툴팁은 마우스를 막지 않고, 누르면 사라졌다가 다시 기다린다
	context.AddMouseButton(MouseButton::Left, true);
	frame(0.1f);
	frame(0.1f);
	CHECK(!isShown());
	context.AddMouseButton(MouseButton::Left, false);
	frame(0.1f);
	CHECK(clicked);
	frame(0.6f);
	frame(0.0f);
	CHECK(isShown());

	context.AddMousePosition({ 120, 135 });    // B로 옮기면 A의 설명은 바로 사라진다
	frame(0.0f);
	frame(1.0f);
	frame(1.0f);
	CHECK(!isShown());
}

TEST(Tooltip, DelayComesFromTheme)
{
	Test::TestContext context;
	context.GetTheme().tooltipDelay = 0.1f;
	const auto frame = [&](float _delta)
	{
		context.BeginFrame(_delta, { 800, 600 });
		(void)Button(context, "A", Rect{ 100, 100, 50, 20 });
		Tooltip(context, "A");
		context.EndFrame();
	};
	context.AddMousePosition({ 120, 110 });
	frame(0.0f);
	frame(0.05f);
	CHECK(context.GetDrawData().lists.size() == 1);
	frame(0.1f);
	frame(0.0f);
	CHECK(context.GetDrawData().lists.size() == 2);
}

TEST(Tooltip, WorksOnComboButNotOnItsItems)
{
	Desk desk;
	int index = 0;
	WidgetId last = InvalidWidgetId;
	WidgetId combo = InvalidWidgetId;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 400 });
		combo = desk.context.GetId("##Combo");
		Combo(desk.context, "##Combo", index, Items);
		last = desk.context.GetLastWidgetId();
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.Click(150, 105);
	desk.Move(150, 122);
	CHECK(desk.context.IsPopupOpen(HashId("##Popup", combo)) && last == combo);
	CHECK(desk.context.GetHoveredId() != combo);
}
