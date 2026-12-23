#include <array>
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
	// 글꼴이 없어서 메뉴 바의 높이는 12, 제목의 폭은 20, 메뉴의 한 줄은 6이다.
	// 메뉴는 바의 2픽셀 아래에 열리고 테두리 1과 여백 4 안쪽의 첫 줄은 19부터다.
	//   File [ New | Recent > [ One | More > [ Deep ] ] | Export > [ Png ] | Quit ]
	//   Edit [ Undo ]
	//   Off  (꺼짐)
	struct MenuDesk : Desk
	{
		std::string chosen;
		int         clicksBack = 0;
		Rect        area = { 0, 0, 400, 300 };
		WidgetId    file = InvalidWidgetId;
		WidgetId    edit = InvalidWidgetId;
		WidgetId    off = InvalidWidgetId;
		WidgetId    recent = InvalidWidgetId;
		WidgetId    more = InvalidWidgetId;
		WidgetId    exported = InvalidWidgetId;
		WidgetId    disabled = InvalidWidgetId;

		MenuDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", area, { .direction = Direction::Column });
				DrawBar();
				clicksBack += Button(context, "Back", Size::Grow());
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		WidgetId PopupOf(std::string_view _label) const { return HashId("##Popup", context.GetId(_label)); }

		void Item(std::string_view _label)
		{
			if (MenuItem(context, _label))
				chosen += _label;
		}

		void DrawBar()
		{
			const MenuBarScope bar(context);
			file = PopupOf("File");
			if (const MenuScope menu(context, "File"); menu)
			{
				Item("New");
				recent = PopupOf("Recent");
				if (const MenuScope sub(context, "Recent"); sub)
				{
					Item("One");
					more = PopupOf("More");
					if (const MenuScope deep(context, "More"); deep)
						Item("Deep");
				}
				exported = PopupOf("Export");
				if (const MenuScope sub(context, "Export"); sub)
					Item("Png");
				Item("Quit");
				disabled = PopupOf("Disabled");
				if (const MenuScope sub(context, "Disabled", { .enabled = false }); sub)
					Item("Never");
			}
			edit = PopupOf("Edit");
			if (const MenuScope menu(context, "Edit"); menu)
				Item("Undo");
			off = PopupOf("Off");
			if (const MenuScope menu(context, "Off", { .enabled = false }); menu)
				Item("Never");
		}

		void Wait(float _seconds)
		{
			context.BeginFrame(_seconds, display);
			draw();
			context.EndFrame();
			Frame();
		}

		void Rest(float _x, float _y)
		{
			Move(_x, _y);
			Wait(0.3f);
		}

		bool IsOpen(WidgetId _popup) const { return context.IsPopupOpen(_popup); }
	};
}

TEST(Menu, BarOpensAndSwitchesOnHover)
{
	MenuDesk desk;
	desk.Move(30, 6);
	CHECK(!desk.IsOpen(desk.edit));         // 하나도 열리지 않았으면 올려도 열리지 않는다
	desk.Press(10, 6);
	REQUIRE(desk.IsOpen(desk.file));        // 떼기 전에 열린다
	CHECK((desk.Shown(desk.file) == Rect{ 0, 14, 120, 40 }));
	desk.Release();
	CHECK(desk.IsOpen(desk.file));

	desk.Move(30, 6);
	CHECK(!desk.IsOpen(desk.file) && desk.IsOpen(desk.edit));
	CHECK(desk.Shown(desk.edit).x == 20.0f);
	desk.Move(50, 6);                       // 꺼진 제목
	CHECK(desk.IsOpen(desk.edit) && !desk.IsOpen(desk.off));
	desk.Click(30, 6);                      // 연 제목을 누르면 닫힌다
	CHECK(!desk.IsOpen(desk.edit));
	desk.Move(10, 6);
	CHECK(!desk.IsOpen(desk.file));
	desk.Click(50, 6);
	CHECK(!desk.IsOpen(desk.off));

	desk.Click(30, 6);
	desk.Click(60, 22);                     // Undo. 뒤에는 Back이 있다
	CHECK(desk.chosen == "Undo" && !desk.IsOpen(desk.edit) && desk.clicksBack == 0);
}

TEST(Menu, SwitchesWhileHoldingButton)
{
	MenuDesk desk;
	desk.Drag({ 10, 6 }, { 30, 6 });
	desk.Frame();
	CHECK(!desk.IsOpen(desk.file) && desk.IsOpen(desk.edit));
	desk.Release();
	desk.Frame();
	CHECK(desk.IsOpen(desk.edit));
}

TEST(Menu, SubmenuOpensAfterResting)
{
	MenuDesk desk;
	desk.Click(10, 6);
	desk.Move(60, 28);
	desk.Wait(0.1f);
	CHECK(!desk.IsOpen(desk.recent));
	desk.Wait(0.15f);
	REQUIRE(desk.IsOpen(desk.recent) && desk.IsOpen(desk.file));
	// 부모의 테두리와 겹치고, 첫 줄(25)이 연 줄과 나란하다
	CHECK((desk.Shown(desk.recent) == Rect{ 119, 20, 120, 22 }));

	desk.Rest(180, 34);
	REQUIRE(desk.IsOpen(desk.more) && desk.IsOpen(desk.recent) && desk.IsOpen(desk.file));
	CHECK(desk.Shown(desk.more).x == 238.0f && desk.Shown(desk.more).y == 26.0f);
	desk.Click(300, 34);
	CHECK(desk.chosen == "Deep");
	CHECK(!desk.IsOpen(desk.file) && !desk.IsOpen(desk.recent) && !desk.IsOpen(desk.more));
}

TEST(Menu, SubmenuSurvivesPassingOverOtherRows)
{
	MenuDesk desk;
	desk.Click(10, 6);
	desk.Rest(60, 28);
	REQUIRE(desk.IsOpen(desk.recent));

	desk.Move(100, 34);                     // Export를 지나서
	desk.Wait(0.15f);
	desk.Move(110, 40);                     // Quit을 지나
	desk.Wait(0.15f);
	desk.Move(180, 34);                     // 하위 메뉴로 들어간다
	CHECK(desk.IsOpen(desk.recent));
	desk.Wait(1.0f);
	CHECK(desk.IsOpen(desk.recent));

	desk.Rest(60, 34);                      // 다른 하위 메뉴에 머물면 바뀐다
	CHECK(!desk.IsOpen(desk.recent) && !desk.IsOpen(desk.more) && desk.IsOpen(desk.exported));
	desk.Rest(60, 40);                      // 보통 항목에 머물면 닫히기만 한다
	CHECK(!desk.IsOpen(desk.exported) && desk.IsOpen(desk.file));
	desk.Rest(60, 46);
	CHECK(!desk.IsOpen(desk.disabled));
	desk.Click(60, 46);
	CHECK(!desk.IsOpen(desk.disabled) && desk.IsOpen(desk.file));
}

TEST(Menu, PressingParentRowsNeedsOneClick)
{
	MenuDesk desk;
	desk.Click(10, 6);
	desk.Click(60, 28);                     // 기다리지 않고 누르면 바로 열린다
	CHECK(desk.IsOpen(desk.recent));
	desk.Click(60, 28);                     // 다시 눌러도 그대로다
	CHECK(desk.IsOpen(desk.recent));
	desk.Click(60, 34);
	CHECK(!desk.IsOpen(desk.recent) && desk.IsOpen(desk.exported));
	desk.Click(60, 22);
	CHECK(desk.chosen == "New" && !desk.IsOpen(desk.file) && !desk.IsOpen(desk.exported));

	desk.Click(10, 6);
	desk.Rest(60, 28);
	desk.Click(350, 250);                   // 바깥을 누르면 모두 닫히고 Back은 눌리지 않는다
	CHECK(!desk.IsOpen(desk.file) && !desk.IsOpen(desk.recent) && desk.clicksBack == 0);
}

TEST(Menu, EscapeClosesOneLevelAndStaysClosed)
{
	MenuDesk desk;
	desk.Click(10, 6);
	desk.Rest(60, 28);
	REQUIRE(desk.IsOpen(desk.recent));
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.IsOpen(desk.recent) && desk.IsOpen(desk.file));
	desk.Wait(1.0f);                        // 마우스가 그대로 있으면 다시 열리지 않는다
	CHECK(!desk.IsOpen(desk.recent));
	desk.Move(60, 22);
	desk.Rest(60, 28);
	CHECK(desk.IsOpen(desk.recent));

	desk.context.AddKey(Key::Escape);
	desk.Frame();
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.IsOpen(desk.file));
}

TEST(Menu, SubmenuStaysOnScreen)
{
	MenuDesk desk;
	desk.area = { 600, 0, 200, 100 };       // 오른쪽에 자리가 없다
	desk.Frame();
	desk.Click(610, 6);
	CHECK(desk.Shown(desk.file).x == 600.0f);
	desk.Rest(660, 28);
	REQUIRE(desk.IsOpen(desk.recent));
	CHECK((desk.Shown(desk.recent) == Rect{ 481, 20, 120, 22 }));

	desk.context.CloseAllPopups();
	desk.area = { 0, 0, 200, 100 };
	desk.display = { 200, 38 };             // 아래로도 넘치고 양옆에도 자리가 없다
	desk.Frame();
	desk.Click(10, 6);
	desk.Rest(60, 27);
	REQUIRE(desk.IsOpen(desk.recent));
	const Rect shown = desk.Shown(desk.recent);
	CHECK(shown.x == 80.0f && shown.Bottom() == 38.0f);
}

TEST(Menu, SubmenuMayUseWholeHeight)
{
	Desk desk;
	desk.display = { 400, 75 };
	WidgetId sub = InvalidWidgetId;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 0, 0, 400, 75 });
		{
			const MenuBarScope bar(context);
			if (const MenuScope menu(context, "Menu"); menu)
			{
				sub = HashId("##Popup", context.GetId("Long"));
				if (const MenuScope items(context, "Long"); items)
				{
					for (int i = 0; i < 10; ++i)
						(void)MenuItem(context, std::to_string(i));
				}
			}
		}
		context.EndLayout();
	};
	desk.Frame();
	desk.Click(10, 6);
	desk.Click(60, 22);
	REQUIRE(desk.context.IsPopupOpen(sub));
	CHECK((desk.Shown(sub) == Rect{ 119, 5, 120, 70 }));    // 옆에 뜨므로 연 줄의 위아래를 가려도 된다
}

TEST(Menu, DelayComesFromTheme)
{
	MenuDesk desk;
	desk.context.GetTheme().submenuDelay = 1.0f;
	desk.Click(10, 6);
	desk.Rest(60, 28);
	CHECK(!desk.IsOpen(desk.recent));
	desk.Wait(0.8f);
	CHECK(desk.IsOpen(desk.recent));
}

TEST(Menu, ComboInMenuIsNotASubmenu)
{
	constexpr std::array<std::string_view, 2> Items = { "A", "B" };
	Desk desk;
	int index = 0;
	int clicks = 0;
	WidgetId menu = InvalidWidgetId;
	WidgetId list = InvalidWidgetId;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 0, 0, 400, 300 });
		{
			const MenuBarScope bar(context);
			menu = HashId("##Popup", context.GetId("Menu"));
			if (const MenuScope scope(context, "Menu"); scope)
			{
				clicks += MenuItem(context, "Item");
				list = HashId("##Popup", context.GetId("##Combo"));
				Combo(context, "##Combo", index, Items);
			}
		}
		context.EndLayout();
	};
	desk.Frame();
	desk.Click(10, 6);
	desk.Click(60, 30);
	REQUIRE(desk.context.IsPopupOpen(list) && desk.context.IsPopupOpen(menu));
	desk.Move(60, 22);
	desk.context.BeginFrame(1.0f, desk.display);
	desk.draw();
	desk.context.EndFrame();
	desk.Frame();
	CHECK(desk.context.IsPopupOpen(list));  // 직접 펼친 목록은 마우스가 지나간다고 닫히지 않는다
	desk.Click(60, 22);                     // 목록 밖을 누르면 목록만 닫힌다
	CHECK(!desk.context.IsPopupOpen(list) && desk.context.IsPopupOpen(menu) && clicks == 0);
	desk.Click(60, 22);
	CHECK(clicks == 1 && !desk.context.IsPopupOpen(menu));
}

TEST(Menu, HoverSwitchStaysInItsOwnBarAndWindow)
{
	Desk desk;
	std::array<WidgetId, 3> popups = {};
	desk.draw = [&]
	{
		Context& context = desk.context;
		const auto addMenu = [&](std::string_view _label, WidgetId& _popup)
		{
			_popup = HashId("##Popup", context.GetId(_label));
			if (const MenuScope menu(context, _label); menu)
				(void)MenuItem(context, "Item");
		};
		context.BeginLayout("Test", { 0, 0, 400, 300 }, { .direction = Direction::Column, .gap = 100 });
		{
			const MenuBarScope bar(context, "First");
			addMenu("A", popups[0]);
			addMenu("B", popups[1]);
		}
		{
			const MenuBarScope bar(context, "Second");
			addMenu("C", popups[2]);
		}
		context.EndLayout();
		const WindowScope window(context, "Cover", { .rect = { 32, 0, 100, 60 }, .resizable = false });
	};
	desk.Frame();
	desk.Click(10, 6);
	REQUIRE(desk.context.IsPopupOpen(popups[0]));
	desk.Move(36, 6);                       // B 위지만 창에 가려져 있다
	CHECK(desk.context.IsPopupOpen(popups[0]) && !desk.context.IsPopupOpen(popups[1]));
	desk.Move(10, 118);                     // 다른 메뉴 바의 C
	CHECK(desk.context.IsPopupOpen(popups[0]) && !desk.context.IsPopupOpen(popups[2]));
	desk.Move(26, 6);
	CHECK(desk.context.IsPopupOpen(popups[1]));
}

TEST(Menu, KeepsKeyboardFocus)
{
	MenuDesk desk;
	std::string text = "ab";
	WidgetId field = InvalidWidgetId;
	desk.context.AddFont(BuildTestFont(), TestFontSize);
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", desk.area, { .direction = Direction::Column });
		desk.DrawBar();
		field = desk.context.GetId("##Text");
		InputText(desk.context, "##Text", text);
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.context.SetFocus(field);
	desk.Frame();
	desk.Click(10, 6);
	REQUIRE(desk.IsOpen(desk.file));
	CHECK(desk.context.GetFocusId() == field);
	const Rect popup = desk.Shown(desk.file);
	desk.Click(popup.x + 50, popup.y + 10);
	CHECK(desk.chosen == "New" && desk.context.GetFocusId() == field);
}
