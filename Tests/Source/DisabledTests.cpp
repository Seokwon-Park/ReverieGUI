#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 화면을 덮는 세로 상자 하나. 글꼴이 없어서 버튼의 높이는 12다. disabled로 막을 부분은 테스트마다 정한다
	struct DisabledDesk : Desk
	{
		bool disabled = false;

		void DrawColumn(const std::function<void()>& _content)
		{
			draw = [this, _content]
			{
				context.BeginLayout("Test", { 0, 0, 200, 200 }, { .direction = Direction::Column });
				_content();
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		void ClickWidget(WidgetId _id)
		{
			const Rect rect = Shown(_id);
			Click(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
		}

		void Type(Key _key, KeyModifiers _modifiers = {})
		{
			context.AddKey(_key, _modifiers);
			Frame();
			Frame();
		}

		void SetDisabled(bool _disabled)
		{
			disabled = _disabled;
			Frame();
			Frame();
		}
	};

	// 빨강이 _red인 첫 정점의 불투명도. 도형마다 빨강을 다르게 줘서 찾는다
	int FindAlpha(const DrawList& _list, std::uint8_t _red)
	{
		for (const Vertex& vertex : _list.GetVertices())
		{
			if (vertex.color.R() == _red)
				return vertex.color.A();
		}
		return -1;
	}
}

// ---------------------------------------------------------------- 마우스

TEST(Disabled, IgnoresClicksAndHidesWhatIsBehind)
{
	DisabledDesk desk;
	int backClicks = 0;
	int frontClicks = 0;
	WidgetId front = InvalidWidgetId;
	desk.draw = [&]
	{
		backClicks += Button(desk.context, "Back", Rect{ 0, 0, 100, 100 });
		const DisabledScope scope(desk.context, desk.disabled);
		front = desk.context.GetId("Front");
		frontClicks += Button(desk.context, "Front", Rect{ 20, 20, 40, 20 });
	};
	desk.disabled = true;
	desk.Click(30, 30);
	CHECK(backClicks == 0 && frontClicks == 0);
	CHECK(desk.context.GetHoveredId() == front);    // 툴팁을 띄울 수 있다
	desk.Click(5, 5);
	CHECK(backClicks == 1 && frontClicks == 0);

	desk.disabled = false;
	desk.Click(30, 30);
	CHECK(backClicks == 1 && frontClicks == 1);
}

TEST(Disabled, LetsGoOfWhatWasHeld)
{
	DisabledDesk desk;
	int clicks = 0;
	float value = 0.0f;
	WidgetId button = InvalidWidgetId;
	WidgetId slider = InvalidWidgetId;
	desk.DrawColumn([&]
	{
		const DisabledScope scope(desk.context, desk.disabled);
		button = desk.context.GetId("Button");
		clicks += Button(desk.context, "Button", Size::Grow());
		slider = desk.context.GetId("##Slider");
		Slider(desk.context, "##Slider", value);
	});

	desk.Press(50, 6);
	CHECK(desk.context.GetActiveId() == button);
	desk.SetDisabled(true);
	CHECK(desk.context.GetActiveId() == InvalidWidgetId);
	desk.SetDisabled(false);
	desk.Release();
	desk.Frame();
	CHECK(clicks == 0);

	const Rect rect = desk.Shown(slider);
	const float y = rect.y + rect.h * 0.5f;
	desk.Drag({ rect.x + rect.w * 0.25f, y }, { rect.x + rect.w * 0.5f, y });
	const float before = value;
	CHECK(before > 0.0f);
	desk.disabled = true;
	desk.context.AddMousePosition({ rect.x + rect.w * 0.9f, y });
	desk.Frame();
	desk.Frame();
	CHECK(value == before);
}

TEST(Disabled, RightClickAndDrop)
{
	DisabledDesk desk;
	WidgetId source = InvalidWidgetId;
	WidgetId target = InvalidWidgetId;
	int rightClicks = 0;
	int drops = 0;
	desk.DrawColumn([&]
	{
		source = desk.context.GetId("Source");
		(void)Button(desk.context, "Source", Size::Grow());
		DragSource(desk.context, 7, "Seven");
		const DisabledScope scope(desk.context, desk.disabled);
		target = desk.context.GetId("Target");
		(void)Button(desk.context, "Target", Size::Grow());
		drops += DropTarget<int>(desk.context).has_value();
		rightClicks += desk.context.IsRightClicked(target);
	});

	const auto rightClick = [&]
	{
		desk.Move(50, 18);
		desk.context.AddMouseButton(MouseButton::Right, true);
		desk.Frame();
		desk.context.AddMouseButton(MouseButton::Right, false);
		desk.Frame();
	};
	const auto drop = [&]
	{
		desk.Drag({ 50, 6 }, { 50, 18 });
		desk.Frame();
		desk.Release();
		desk.Frame();
	};
	desk.SetDisabled(true);
	rightClick();
	drop();
	CHECK(rightClicks == 0 && drops == 0);
	desk.SetDisabled(false);
	rightClick();
	drop();
	CHECK(rightClicks == 1 && drops == 1);
}

// ---------------------------------------------------------------- 키보드

TEST(Disabled, TabSkipsAndKeysDoNothing)
{
	DisabledDesk desk;
	WidgetId first = InvalidWidgetId;
	WidgetId middle = InvalidWidgetId;
	WidgetId last = InvalidWidgetId;
	float value = 0.5f;
	int shortcuts = 0;
	int blocked = 0;
	desk.DrawColumn([&]
	{
		first = desk.context.GetId("First");
		(void)Button(desk.context, "First");
		{
			const DisabledScope scope(desk.context, desk.disabled);
			middle = desk.context.GetId("##Middle");
			Slider(desk.context, "##Middle", value);
			blocked += desk.context.TakeShortcut("Ctrl+S");
		}
		last = desk.context.GetId("Last");
		(void)Button(desk.context, "Last");
		shortcuts += desk.context.TakeShortcut("Ctrl+S");
	});

	desk.Type(Key::Tab);
	desk.Type(Key::Tab);
	REQUIRE(desk.context.GetFocusId() == middle);
	desk.Type(Key::Left);
	CHECK(value < 0.5f);

	// 포커스가 있는 채로 막히면 바로 그 프레임의 키부터 듣지 않는다
	const float before = value;
	desk.disabled = true;
	desk.Type(Key::Left);
	CHECK(value == before && desk.context.GetFocusId() != middle);

	desk.context.SetFocus(InvalidWidgetId);
	desk.Frame();
	desk.Type(Key::Tab);
	CHECK(desk.context.GetFocusId() == first);
	desk.Type(Key::Tab);
	CHECK(desk.context.GetFocusId() == last);

	desk.Type(Key::S, { .ctrl = true });
	CHECK(blocked == 0 && shortcuts == 1);
}

TEST(Disabled, EndsEditing)
{
	DisabledDesk desk;
	std::string text = "a";
	WidgetId id = InvalidWidgetId;
	desk.DrawColumn([&]
	{
		const DisabledScope scope(desk.context, desk.disabled);
		id = desk.context.GetId("##Text");
		InputText(desk.context, "##Text", text);
	});
	desk.ClickWidget(id);
	desk.Type(Key::End);
	desk.context.AddCharacter(U'b');
	desk.Frame();
	REQUIRE(desk.context.IsEditing(id) && text == "ab");

	desk.disabled = true;
	desk.context.AddCharacter(U'c');
	desk.Frame();
	CHECK(text == "ab" && !desk.context.IsEditing(id) && !desk.context.WantsTextInput());
	desk.ClickWidget(id);
	desk.context.SetFocus(id);    // 앱이 정해도 치기 시작하지 않는다
	desk.context.AddCharacter(U'c');
	desk.Frame();
	desk.Frame();
	CHECK(text == "ab" && !desk.context.WantsTextInput());
}

// ---------------------------------------------------------------- 범위

TEST(Disabled, InnerScopeCannotEnable)
{
	DisabledDesk desk;
	std::array<bool, 4> states = {};
	desk.DrawColumn([&]
	{
		{
			const DisabledScope outer(desk.context);
			states[0] = desk.context.IsDisabled();
			{
				const DisabledScope inner(desk.context, false);
				states[1] = desk.context.IsDisabled();
			}
			states[2] = desk.context.IsDisabled();
		}
		states[3] = desk.context.IsDisabled();
	});
	CHECK(states[0] && states[1] && states[2] && !states[3]);
}

TEST(Disabled, FadesOnlyWhatIsInside)
{
	DisabledDesk desk;
	const auto box = [&](std::uint8_t _red)
	{
		const BoxScope scope(desk.context, { .width = Size::Grow(), .height = Size::Fixed(10), .style = { .background = Color::FromBytes(_red, 0, 0) } });
		desk.context.SetBoxDrawing([_red](DrawList& _draw, const Rect& _rect) { _draw.AddRectFilled(_rect, Color::FromBytes(static_cast<std::uint8_t>(_red + 1), 0, 0, 100)); });
	};
	desk.DrawColumn([&]
	{
		box(10);
		{
			const DisabledScope scope(desk.context);
			box(20);
			desk.context.GetDrawList().AddRectFilled({ 300, 0, 10, 10 }, Color::FromBytes(40, 0, 0));
		}
		box(30);
		desk.context.GetDrawList().AddRectFilled({ 300, 20, 10, 10 }, Color::FromBytes(50, 0, 0));
	});
	const DrawList& list = *desk.context.GetDrawData().lists[0];
	CHECK(FindAlpha(list, 10) == 255 && FindAlpha(list, 11) == 100);
	CHECK(FindAlpha(list, 20) == 128 && FindAlpha(list, 21) == 50);
	CHECK(FindAlpha(list, 30) == 255 && FindAlpha(list, 31) == 100);
	CHECK(FindAlpha(list, 40) == 128 && FindAlpha(list, 50) == 255);

	desk.context.GetTheme().disabledOpacity = 0.0f;
	desk.Frame();
	CHECK(FindAlpha(*desk.context.GetDrawData().lists[0], 20) == -1);
}

// ---------------------------------------------------------------- 스크롤과 창

TEST(Disabled, StillScrolls)
{
	DisabledDesk desk;
	WidgetId id = InvalidWidgetId;
	int clicks = 0;
	desk.DrawColumn([&]
	{
		const DisabledScope scope(desk.context);
		id = desk.context.GetId("List");
		const ScrollScope list(desk.context, "List");
		for (std::uint64_t i = 0; i < 40; ++i)
		{
			desk.context.PushId(i);
			clicks += Button(desk.context, "Row");
			desk.context.PopId();
		}
	});
	desk.Click(5, 50);
	desk.context.AddMouseWheel(-1.0f);
	desk.Frame();
	CHECK(desk.context.GetScroll(id) > 0.0f);

	desk.context.SetScroll(id, 0.0f);
	desk.Frame();
	desk.Frame();
	const Rect bar = desk.Shown(HashId("##Scrollbar", id));
	desk.Drag({ bar.x + 5, bar.y + 5 }, { bar.x + 5, bar.y + 45 });
	CHECK(desk.context.GetScroll(id) > 0.0f && clicks == 0);
}

TEST(Disabled, WindowKeepsItsTitleBar)
{
	DisabledDesk desk;
	bool open = true;
	int clicks = 0;
	WidgetId id = InvalidWidgetId;
	WidgetId button = InvalidWidgetId;
	bool isDisabledAfter = false;
	desk.draw = [&]
	{
		const DisabledScope scope(desk.context);
		id = desk.context.GetId("Window");
		if (open)
		{
			const WindowScope window(desk.context, "Window", { .rect = { 100, 100, 300, 200 }, .open = &open });
			button = desk.context.GetId("Button");
			clicks += Button(desk.context, "Button");
		}
		isDisabledAfter = desk.context.IsDisabled();
	};
	desk.Frame();
	desk.Frame();
	desk.ClickWidget(button);
	CHECK(clicks == 0 && isDisabledAfter);

	desk.Drag({ 150, 106 }, { 200, 156 });
	desk.Release();
	desk.Frame();
	const std::optional<Rect> moved = desk.context.GetWindowRect(id);
	CHECK(moved && moved->x == 150.0f && moved->y == 150.0f);
	desk.ClickWidget(HashId("##Close", id));
	CHECK(!open);
}

// ---------------------------------------------------------------- 팝업

TEST(Disabled, ClosesOpenCombo)
{
	constexpr std::array<std::string_view, 3> Items = { "A", "B", "C" };
	DisabledDesk desk;
	int index = 0;
	WidgetId id = InvalidWidgetId;
	desk.DrawColumn([&]
	{
		const DisabledScope scope(desk.context, desk.disabled);
		id = desk.context.GetId("##Combo");
		Combo(desk.context, "##Combo", index, Items);
	});
	const WidgetId popup = HashId("##Popup", id);
	desk.ClickWidget(id);
	REQUIRE(desk.context.IsPopupOpen(popup));
	desk.SetDisabled(true);
	CHECK(!desk.context.IsPopupOpen(popup));
	desk.ClickWidget(id);
	CHECK(!desk.context.IsPopupOpen(popup) && index == 0);
}

TEST(Disabled, ModalStaysUsableAndItsButtonIgnoresEnter)
{
	DisabledDesk desk;
	WidgetId ask = InvalidWidgetId;
	WidgetId save = InvalidWidgetId;
	int saves = 0;
	int cancels = 0;
	bool opens = false;
	desk.draw = [&]
	{
		const DisabledScope outer(desk.context);    // 모달 창은 부른 곳을 따르지 않는다
		ask = desk.context.GetId("Ask");
		if (opens)
			desk.context.OpenModal(ask);
		if (const ModalScope modal(desk.context, "Ask", { .minWidth = 300 }); modal)
		{
			{
				const DisabledScope scope(desk.context, desk.disabled);
				save = desk.context.GetId("Save");
				saves += ModalButton(desk.context, "Save", ModalKey::Enter);
			}
			cancels += ModalButton(desk.context, "Cancel", ModalKey::Escape);
		}
	};
	desk.disabled = true;
	opens = true;
	desk.Frame();
	opens = false;
	desk.Frame();
	desk.Frame();
	desk.Type(Key::Enter);
	desk.ClickWidget(save);
	CHECK(saves == 0 && cancels == 0 && desk.context.IsPopupOpen(ask));

	desk.SetDisabled(false);
	desk.ClickWidget(save);
	CHECK(saves == 1);
	desk.Type(Key::Enter);
	CHECK(saves == 2 && cancels == 0);
}

TEST(Disabled, TooltipIsShownAtFullOpacity)
{
	DisabledDesk desk;
	const auto frame = [&](float _delta)
	{
		desk.context.BeginFrame(_delta, { 800, 600 });
		{
			const DisabledScope scope(desk.context);
			(void)Button(desk.context, "Button", Rect{ 100, 100, 50, 20 });
			Tooltip(desk.context, "Why");
		}
		desk.context.EndFrame();
	};
	desk.context.AddMousePosition({ 120, 110 });
	frame(0.0f);
	frame(0.3f);
	frame(0.3f);
	frame(0.0f);
	const DrawData& data = desk.context.GetDrawData();
	REQUIRE(data.lists.size() == 2);
	CHECK(data.lists[0]->GetVertices()[0].color.A() == 128);
	CHECK(data.lists[1]->GetVertices()[0].color.A() == 255);
}
