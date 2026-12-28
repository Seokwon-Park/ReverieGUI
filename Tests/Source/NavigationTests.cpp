#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
	constexpr KeyModifiers Shift = { .shift = true };
	constexpr KeyModifiers Ctrl = { .ctrl = true };

	struct KeyDesk : Desk
	{
		void Key(Reverie::Key _key, KeyModifiers _modifiers = {}, bool _repeated = false)
		{
			context.AddKey(_key, _modifiers, _repeated);
			Frame();
			Frame();
		}

		// 화면 전체를 쓰는 창 하나. 글꼴이 없어서 버튼의 높이는 12다
		void DrawWindow(const std::function<void()>& _content)
		{
			draw = [this, _content]
			{
				const WindowScope window(context, "Window", { .rect = { 0, 0, 800, 600 } });
				_content();
			};
			Frame();
			Frame();
		}

		std::size_t CountVertices() const { return context.GetDrawData().totalVertices; }
	};
}

// ---------------------------------------------------------------- 단축키의 글자

TEST(Shortcut, ReadsAndWritesText)
{
	constexpr Shortcut Save = "Ctrl+S";
	static_assert(Save == Shortcut(Key::S, { .ctrl = true }));
	static_assert(Shortcut("Ctrl+Shift+Alt+F12") == Shortcut(Key::F12, { true, true, true }));
	static_assert(Shortcut("Del").key == Key::Delete && Shortcut("Ctrl+-").key == Key::Minus);
	static_assert(Shortcut().IsEmpty() && !Save.IsEmpty());

	CHECK(ToText(Save) == "Ctrl+S" && ToText({}).empty());
	CHECK(ToText(*Shortcut::Parse("Alt+Ctrl+Shift+PageUp")) == "Ctrl+Shift+Alt+PageUp");
	for (std::size_t i = 0; i < KeyNames.size(); ++i)
	{
		const Shortcut shortcut = { static_cast<Key>(i), { .ctrl = i % 2 == 0, .shift = i % 3 == 0 } };
		CHECK(Shortcut::Parse(ToText(shortcut)) == shortcut);
	}
	for (const std::string_view text : { "", "Ctrl", "Ctrl+", "+S", "ctrl+S", "Ctrl+Ctrl+S", "S+Ctrl", "Ctrl+ S", "Foo" })
		CHECK(!Shortcut::Parse(text));
}

// ---------------------------------------------------------------- 옮기기

TEST(Navigation, TabStopsAtEveryControlButOnceInList)
{
	KeyDesk desk;
	std::array<WidgetId, 6> ids = {};
	int selected = 1;
	bool checked = false;
	std::string text;
	desk.DrawWindow([&]
	{
		Context& context = desk.context;
		const std::array<std::string_view, 6> names = { "Button", "Check", "##Text", "Row0", "Row1", "Last" };
		for (std::size_t i = 0; i < ids.size(); ++i)
			ids[i] = context.GetId(names[i]);
		(void)Button(context, names[0]);
		Checkbox(context, names[1], checked);
		InputText(context, names[2], text);
		(void)Selectable(context, names[3], selected == 0);
		(void)Selectable(context, names[4], selected == 1);
		(void)Button(context, names[5]);
	});
	desk.Key(Key::Tab);              // 포커스가 없으면 활성 창의 처음부터
	CHECK(desk.context.GetFocusId() == ids[0] && !desk.context.WantsTextInput());
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[1]);
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[2] && desk.context.WantsTextInput());
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[4]);    // 고른 줄로 들어간다
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[5]);
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[0]);
	desk.Key(Key::Tab, Shift);
	desk.Key(Key::Tab, Shift);
	CHECK(desk.context.GetFocusId() == ids[4]);
	desk.Key(Key::Tab, Shift);
	CHECK(desk.context.GetFocusId() == ids[2]);
	selected = -1;
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == ids[3]);    // 고른 줄이 없으면 첫 줄
}

TEST(Navigation, ArrowsGoToNearestInDirection)
{
	KeyDesk desk;
	std::array<std::array<WidgetId, 3>, 3> grid = {};
	WidgetId wide = InvalidWidgetId;
	desk.DrawWindow([&]
	{
		Context& context = desk.context;
		for (std::size_t y = 0; y < 3; ++y)
		{
			const BoxScope row(context, { .gap = 4 });
			for (std::size_t x = 0; x < 3; ++x)
			{
				const std::string name = std::to_string(y * 3 + x);
				grid[y][x] = context.GetId(name);
				(void)Button(context, name, Size::Fixed(50));
			}
		}
		wide = context.GetId("Wide");
		(void)Button(context, "Wide", Size::Grow());
	});
	desk.Key(Key::Right);
	CHECK(desk.context.GetFocusId() == InvalidWidgetId);    // 포커스가 없으면 방향키는 앱의 것이다
	desk.Key(Key::Tab);
	desk.Key(Key::Right);
	desk.Key(Key::Down);
	CHECK(desk.context.GetFocusId() == grid[1][1]);
	desk.Key(Key::Right);
	desk.Key(Key::Right);                                   // 끝에서는 멈춘다
	CHECK(desk.context.GetFocusId() == grid[1][2]);
	desk.Key(Key::Up);
	desk.Key(Key::Up);
	CHECK(desk.context.GetFocusId() == grid[0][2]);
	desk.Key(Key::End);
	CHECK(desk.context.GetFocusId() == wide);
	desk.Key(Key::Left);
	CHECK(desk.context.GetFocusId() == wide);               // 다른 줄로 가지 않는다
	desk.Key(Key::Up);
	CHECK(desk.context.GetFocusId() == grid[2][0]);
	desk.Key(Key::Home);
	CHECK(desk.context.GetFocusId() == grid[0][0]);
	desk.Key(Key::PageDown);
	CHECK(desk.context.GetFocusId() == wide);
	desk.Key(Key::Down, Ctrl);
	desk.Key(Key::PageUp, { .alt = true });
	CHECK(desk.context.GetFocusId() == wide);
}

TEST(Navigation, EnterAndSpaceClickOnlyWithOutline)
{
	KeyDesk desk;
	int clicks = 0;
	std::string text;
	WidgetId button = InvalidWidgetId;
	WidgetId field = InvalidWidgetId;
	desk.DrawWindow([&]
	{
		button = desk.context.GetId("Go");
		field = desk.context.GetId("##Text");
		if (Button(desk.context, "Go"))
			++clicks;
		if (clicks == 3)
		{
			++clicks;
			desk.context.SetFocus(field);
		}
		InputText(desk.context, "##Text", text);
	});
	const std::size_t plain = desk.CountVertices();
	const Rect rect = desk.Shown(button);
	desk.Click(rect.x + 3, rect.y + 3);
	desk.Move(700, 500);
	CHECK(clicks == 1 && desk.context.GetFocusId() == button && desk.CountVertices() == plain);
	desk.Key(Key::Enter);                          // 테두리가 없으면 누르지 않는다
	CHECK(clicks == 1);
	desk.Key(Key::Tab, Shift);
	desk.Key(Key::Escape);
	desk.Key(Key::Tab);
	CHECK(desk.context.GetFocusId() == button && desk.CountVertices() > plain);
	desk.Key(Key::Enter);
	desk.Key(Key::Enter, {}, true);                // 누르고 있어도 한 번이다
	desk.Key(Key::Enter, Ctrl);
	CHECK(clicks == 2);
	desk.context.AddKey(Key::Space);               // 편집을 시작하게 한 Space는 글자로 들어가지 않는다
	desk.context.AddCharacter(U' ');
	desk.context.AddCharacter(U'x');
	for (int i = 0; i < 4; ++i)
		desk.Frame();
	CHECK(clicks == 4 && desk.context.IsEditing(field) && text == "x");
	desk.Key(Key::Escape);
	desk.Key(Key::Tab);
	desk.Key(Key::Escape);                         // 테두리를 지운다
	CHECK(desk.context.GetFocusId() == button && desk.CountVertices() == plain);
}

TEST(Navigation, ArrowsStopAtFieldAndEnterEdits)
{
	KeyDesk desk;
	std::string text = "ab";
	float number = 5.0f;
	WidgetId field = InvalidWidgetId;
	WidgetId drag = InvalidWidgetId;
	desk.DrawWindow([&]
	{
		(void)Button(desk.context, "Top");
		field = desk.context.GetId("##Text");
		InputText(desk.context, "##Text", text);
		drag = desk.context.GetId("##Drag");
		DragFloat(desk.context, "##Drag", number, { .speed = 0.5f, .min = 0.0f, .max = 20.0f });
	});
	desk.Key(Key::Tab);
	desk.Key(Key::Down);
	CHECK(desk.context.GetFocusId() == field && !desk.context.WantsTextInput());
	desk.context.AddCharacter(U'x');
	desk.Key(Key::Enter);
	CHECK(desk.context.IsEditing(field) && text == "ab");
	desk.context.AddCharacter(U'x');
	desk.Key(Key::Down);                           // 편집하는 중에는 커서가 움직인다
	CHECK(desk.context.IsEditing(field) && text == "x");
	desk.Key(Key::Enter);
	CHECK(desk.context.GetFocusId() == field && !desk.context.WantsTextInput());
	desk.Key(Key::Down);
	CHECK(desk.context.GetFocusId() == drag);
	desk.Key(Key::Right);
	CHECK(number == 5.5f);
	desk.Key(Key::Left, Shift);
	CHECK(number == 0.5f);
	desk.Key(Key::Left, Shift);
	CHECK(number == 0.0f && desk.context.GetFocusId() == drag);
	desk.Key(Key::Enter);
	desk.context.AddCharacter(U'7');
	desk.Key(Key::Escape);
	CHECK(number == 0.0f && desk.context.GetFocusId() == drag && !desk.context.WantsTextInput());
	desk.Key(Key::Up);
	CHECK(desk.context.GetFocusId() == field);
}

TEST(Navigation, WidgetsUseTheirOwnKeys)
{
	KeyDesk desk;
	bool checked = false;
	float value = 0.5f;
	int tab = 0;
	bool open = false;
	std::array<float, 3> color = { 1, 0, 0 };
	constexpr std::array<std::string_view, 3> Names = { "A", "B", "C" };
	desk.DrawWindow([&]
	{
		Context& context = desk.context;
		Checkbox(context, "Check", checked);
		Slider(context, "##Slider", value);
		Tabs(context, "Tabs", tab, Names);
		{
			const SectionScope section(context, "Section", { .defaultOpen = false });
			open = static_cast<bool>(section);
		}
		ColorEdit(context, "##Color", color);
	});
	desk.Key(Key::Tab);
	desk.Key(Key::Space);
	CHECK(checked);
	desk.Key(Key::Down);
	desk.Key(Key::Right);
	CHECK(value == 0.51f);
	desk.Key(Key::Right, Shift);
	CHECK(value == 0.61f);
	desk.Key(Key::Home);
	CHECK(value == 0.0f);
	desk.Key(Key::End);
	CHECK(value == 1.0f);
	desk.Key(Key::Tab);
	desk.Key(Key::Left);
	CHECK(tab == 0);
	desk.Key(Key::Right);
	desk.Key(Key::Right);
	desk.Key(Key::Right);
	CHECK(tab == 2);
	desk.Key(Key::Tab);
	desk.Key(Key::Right);
	CHECK(open);
	desk.Key(Key::Left);
	CHECK(!open);
	desk.Key(Key::Enter);
	CHECK(open);

	// 숫자 칸 세 개 다음이 색 상자다. 안에는 네모와 띠가 있다
	for (int i = 0; i < 4; ++i)
		desk.Key(Key::Tab);
	const WidgetId swatch = desk.context.GetFocusId();
	desk.Key(Key::Enter);
	desk.Key(Key::Down, Shift);
	CHECK(color[0] < 0.95f && color[0] > 0.85f && color[1] == 0.0f);
	desk.Key(Key::Tab);
	desk.Key(Key::Down, Shift);
	CHECK(color[1] > 0.4f);
	desk.Key(Key::Escape);
	CHECK(desk.context.GetFocusId() == swatch);
}

TEST(Navigation, TreeFollowsArrows)
{
	KeyDesk desk;
	std::string log;
	std::array<WidgetId, 4> ids = {};
	desk.DrawWindow([&]
	{
		Context& context = desk.context;
		const auto note = [&](const TreeScope& _node, std::size_t _index)
		{
			ids[_index] = _node.GetId();
			if (_node.IsClicked())
				log += static_cast<char>('0' + _index);
			if (_node.IsDoubleClicked())
				log += '!';
		};
		{
			const TreeScope root(context, "Root");
			note(root, 0);
			if (root)
			{
				const TreeScope child(context, "Child", { .leaf = true });
				note(child, 1);
			}
		}
		{
			const TreeScope next(context, "Next", { .leaf = true });
			note(next, 2);
		}
	});
	const Rect root = desk.Shown(ids[0]);
	desk.Click(root.x + 100, root.y + 2);
	CHECK(log == "0");
	desk.Key(Key::Down);                      // 누른 줄에서 바로 이어서 옮긴다
	CHECK(log == "02");
	desk.Key(Key::Up);
	desk.Key(Key::Right);
	CHECK(log == "020" && desk.context.IsExpanded(ids[0]));
	desk.Key(Key::Down);
	CHECK(log == "0201");
	desk.Key(Key::Left);                      // 부모로 간다
	CHECK(log == "02010" && desk.context.GetFocusId() == ids[0] && desk.context.IsExpanded(ids[0]));
	desk.Key(Key::Left);
	CHECK(!desk.context.IsExpanded(ids[0]));
	desk.Key(Key::Space);
	CHECK(log == "020100");
	desk.Key(Key::Tab);                       // 목록 밖에 갈 곳이 없으면 그대로다
	CHECK(log == "020100" && desk.context.GetFocusId() == ids[0]);
}

TEST(Navigation, ListScrollsAndStaysApartFromOutside)
{
	KeyDesk desk;
	std::array<WidgetId, 40> rows = {};
	WidgetId below = InvalidWidgetId;
	int count = 40;
	desk.DrawWindow([&]
	{
		Context& context = desk.context;
		{
			const ScrollScope list(context, "List", { .height = Size::Fixed(60) });
			for (int i = 0; i < count; ++i)    // 높이는 6
			{
				rows[static_cast<std::size_t>(i)] = context.GetId(static_cast<std::uint64_t>(i));
				context.PushId(static_cast<std::uint64_t>(i));
				rows[static_cast<std::size_t>(i)] = context.GetId("Row");
				(void)Selectable(context, "Row", false);
				context.PopId();
			}
		}
		below = context.GetId("Below");
		(void)Button(context, "Below");
	});
	const auto isShown = [&](std::size_t _index)
	{
		const LayoutRect rect = desk.context.GetLayoutRect(rows[_index]).value_or(LayoutRect{});
		return rect.rect.h == 6.0f && rect.rect == rect.visible;
	};
	desk.Key(Key::Tab);
	for (std::size_t i = 1; i < 15; ++i)
	{
		desk.Key(Key::Down);
		CHECK(desk.context.GetFocusId() == rows[i] && isShown(i));
	}
	desk.Key(Key::PageDown);
	CHECK(desk.context.GetFocusId() == rows[24] && isShown(24));
	desk.Key(Key::End);
	CHECK(desk.context.GetFocusId() == rows[39] && isShown(39));
	desk.Key(Key::Down);
	CHECK(desk.context.GetFocusId() == below);
	desk.Key(Key::Up);
	CHECK(desk.context.GetFocusId() == rows[39]);
	desk.Key(Key::Home);
	CHECK(desk.context.GetFocusId() == rows[0] && isShown(0));
	desk.Key(Key::Tab);
	desk.Key(Key::Up);                        // 목록 아래로 밀려나 안 보이는 줄로는 가지 않는다
	CHECK(isShown(9) && (desk.context.GetFocusId() == rows[8] || desk.context.GetFocusId() == rows[9]));

	// 포커스가 있던 줄이 없어지면 가까운 줄로 간다
	desk.Key(Key::End);
	count = 20;
	desk.Frame();
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetFocusId() == rows[19]);
	count = 0;
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetFocusId() == InvalidWidgetId);
}

// ---------------------------------------------------------------- 팝업과 메뉴

TEST(Navigation, ComboByKeyboard)
{
	KeyDesk desk;
	int index = 1;
	int clicks = 0;
	WidgetId combo = InvalidWidgetId;
	constexpr std::array<std::string_view, 4> Items = { "A", "B", "C", "D" };
	desk.DrawWindow([&]
	{
		combo = desk.context.GetId("##Combo");
		Combo(desk.context, "##Combo", index, Items);
		clicks += Button(desk.context, "Back", Size::Grow());
	});
	const WidgetId popup = HashId("##Popup", combo);
	desk.Key(Key::Tab);
	desk.Key(Key::Enter);
	CHECK(desk.context.IsPopupOpen(popup));
	desk.Key(Key::Down);                      // 고른 줄에서 시작한다
	desk.Key(Key::Enter);
	CHECK(!desk.context.IsPopupOpen(popup) && index == 2 && desk.context.GetFocusId() == combo);
	desk.Key(Key::Space);
	desk.Key(Key::Down);
	desk.Key(Key::Down);                      // 끝에서 처음으로 돈다
	desk.Key(Key::Enter);
	CHECK(index == 0);
	desk.Key(Key::Enter);
	desk.Key(Key::Up);
	desk.Key(Key::Escape);
	CHECK(index == 0 && !desk.context.IsPopupOpen(popup) && desk.context.GetFocusId() == combo);
	desk.Key(Key::Down);
	desk.Key(Key::Space);
	CHECK(clicks == 1);
}

namespace
{
	// File [ New | Recent > [ One | Two ] | Quit ], Edit [ Undo ], 그 아래에 입력칸이 있는 창
	struct MenuBarDesk : KeyDesk
	{
		std::string chosen;
		std::string text;
		WidgetId    file = InvalidWidgetId;
		WidgetId    edit = InvalidWidgetId;
		WidgetId    recent = InvalidWidgetId;
		WidgetId    field = InvalidWidgetId;

		MenuBarDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Bar", { 0, 0, 800, 12 });
				DrawBar();
				context.EndLayout();
				const WindowScope window(context, "Window", { .rect = { 300, 100, 300, 200 } });
				field = context.GetId("##Text");
				InputText(context, "##Text", text);
			};
			Frame();
			Frame();
		}

		void Item(std::string_view _label, bool _enabled = true)
		{
			if (MenuItem(context, _label, { .enabled = _enabled }))
				chosen += _label;
		}

		void DrawBar()
		{
			const MenuBarScope bar(context);
			file = context.GetId("File");
			if (const MenuScope menu(context, "File"); menu)
			{
				Item("Off", false);
				Item("New");
				recent = context.GetId("Recent");
				if (const MenuScope sub(context, "Recent"); sub)
				{
					Item("One");
					Item("Two");
				}
				Item("Quit");
			}
			edit = context.GetId("Edit");
			if (const MenuScope menu(context, "Edit"); menu)
				Item("Undo");
		}

		bool IsOpen(WidgetId _title) const { return context.IsPopupOpen(HashId("##Popup", _title)); }
	};
}

TEST(Navigation, MenuBarByKeyboard)
{
	MenuBarDesk desk;
	desk.context.SetFocus(desk.field);
	desk.Frame();
	desk.Key(Key::F10);
	CHECK(desk.context.GetFocusId() == desk.file && !desk.context.WantsTextInput());
	desk.Key(Key::F10);                       // 치던 칸으로 돌아온다
	CHECK(desk.context.IsEditing(desk.field));
	desk.Key(Key::F10);
	desk.Key(Key::Right);
	CHECK(desk.context.GetFocusId() == desk.edit);
	desk.Key(Key::Escape);
	CHECK(desk.context.IsEditing(desk.field));

	desk.Key(Key::F10);
	desk.Key(Key::Down);
	CHECK(desk.IsOpen(desk.file));
	desk.Key(Key::Down);                      // 꺼진 항목은 건너뛰므로 New 다음의 Recent다
	desk.Key(Key::Right);
	CHECK(desk.IsOpen(desk.file) && desk.IsOpen(desk.recent));
	desk.Key(Key::Left);
	CHECK(desk.IsOpen(desk.file) && !desk.IsOpen(desk.recent) && desk.context.GetFocusId() == desk.recent);
	desk.Key(Key::Enter);
	desk.Key(Key::Escape);                    // 하나씩 닫힌다
	CHECK(desk.IsOpen(desk.file) && !desk.IsOpen(desk.recent) && desk.context.GetFocusId() == desk.recent);
	desk.Key(Key::Left);                      // 옆 메뉴로 돈다
	CHECK(!desk.IsOpen(desk.file) && desk.IsOpen(desk.edit));
	desk.Key(Key::Right);
	CHECK(desk.IsOpen(desk.file) && !desk.IsOpen(desk.edit));
	desk.Key(Key::Down);
	desk.Key(Key::Right);
	desk.Key(Key::Down);
	desk.Key(Key::Enter);
	CHECK(desk.chosen == "Two" && !desk.IsOpen(desk.file) && !desk.IsOpen(desk.recent));
	CHECK(desk.context.IsEditing(desk.field));    // 고르고 나면 하던 일로 돌아간다

	desk.Key(Key::F10);
	desk.Key(Key::Enter);
	desk.Key(Key::Escape);
	CHECK(!desk.IsOpen(desk.file) && desk.context.GetFocusId() == desk.file);
	desk.Key(Key::Escape);
	CHECK(desk.context.IsEditing(desk.field) && desk.text.empty());
}

TEST(Navigation, MenuTakesTurnsWithMouse)
{
	MenuBarDesk desk;
	const Rect file = desk.Shown(desk.file);
	desk.Click(file.x + 5, file.y + 5);
	CHECK(desk.IsOpen(desk.file));
	const WidgetId menu = HashId("##Popup", desk.file);
	const Rect popup = desk.Shown(menu);
	const auto rowY = [&](int _index) { return popup.y + 5.0f + static_cast<float>(_index) * 6.0f + 3.0f; };
	desk.Move(popup.x + 20, rowY(1));         // New 위에 두고 키보드로 옮긴다
	desk.Key(Key::Down);
	CHECK(desk.context.GetFocusId() == desk.recent);
	for (int i = 0; i < 5; ++i)               // 마우스 밑에 있는 줄은 하위 메뉴를 닫거나 열지 않는다
	{
		desk.context.BeginFrame(0.5f, desk.display);
		desk.draw();
		desk.context.EndFrame();
	}
	CHECK(desk.context.GetHoveredId() == InvalidWidgetId && !desk.IsOpen(desk.recent));
	desk.Key(Key::Right);
	CHECK(desk.IsOpen(desk.recent));
	desk.Key(Key::Left);

	// 마우스가 움직이지 않고 눌러도 그 아래의 줄이 눌린다
	desk.context.AddMouseButton(MouseButton::Left, true);
	for (int i = 0; i < 3; ++i)
		desk.Frame();
	desk.context.AddMouseButton(MouseButton::Left, false);
	desk.Frame();
	desk.Frame();
	CHECK(desk.chosen == "New" && !desk.IsOpen(desk.file));

	// 메뉴 바의 다른 제목 위에 마우스가 있어도 키보드로 연 메뉴가 남는다
	const Rect edit = desk.Shown(desk.edit);
	desk.Move(edit.x + 5, edit.y + 5);
	desk.Key(Key::F10);
	desk.Key(Key::Down);
	CHECK(desk.IsOpen(desk.file) && !desk.IsOpen(desk.edit));
	desk.Move(edit.x + 6, edit.y + 5);
	CHECK(!desk.IsOpen(desk.file) && desk.IsOpen(desk.edit));
}

// ---------------------------------------------------------------- 창

TEST(Navigation, CtrlTabCyclesWindows)
{
	KeyDesk desk;
	Context& context = desk.context;
	std::array<WidgetId, 4> windows = {};
	std::array<WidgetId, 4> second = {};
	bool showB = true;
	const std::array<std::string_view, 4> names = { "A", "B", "C", "Empty" };
	context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Tabs({ "B", "C" }) }));
	desk.draw = [&]
	{
		context.BeginLayout("Main", { 0, 0, 800, 600 });
		DockSpace(context);
		context.EndLayout();
		for (std::size_t i = 0; i < 4; ++i)
		{
			windows[i] = context.GetId(names[i]);
			if (i == 1 && !showB)
				continue;
			const WindowScope window(context, names[i], { .rect = { 300, 300, 200, 100 } });
			if (!window || i == 3)
				continue;
			(void)Button(context, "First");
			second[i] = context.GetId("Second");
			(void)Button(context, "Second");
		}
	};
	for (int i = 0; i < 3; ++i)
		desk.Frame();
	context.RaiseWindow(windows[0]);
	desk.Key(Key::Tab);
	desk.Key(Key::Tab);
	CHECK(context.GetFocusId() == second[0]);
	desk.Key(Key::Tab, Ctrl);
	CHECK(context.GetActiveWindow() == windows[1] && context.GetFocusId() != InvalidWidgetId && context.GetFocusId() != second[1]);
	desk.Key(Key::Down);
	CHECK(context.GetFocusId() == second[1]);
	desk.Key(Key::Tab, Ctrl);                 // 뒤에 있던 탭
	desk.Frame();
	CHECK(context.GetActiveWindow() == windows[2]);
	desk.Key(Key::Down);
	CHECK(context.GetFocusId() == second[2]);
	desk.Key(Key::Tab, Ctrl);
	CHECK(context.GetActiveWindow() == windows[3] && context.GetFocusId() == InvalidWidgetId);
	desk.Key(Key::Tab, Ctrl);
	CHECK(context.GetActiveWindow() == windows[0] && context.GetFocusId() == second[0]);    // 있던 곳으로 돌아온다
	desk.Key(Key::Tab, { .ctrl = true, .shift = true });
	desk.Key(Key::Tab, { .ctrl = true, .shift = true });
	desk.Key(Key::Tab, { .ctrl = true, .shift = true });
	desk.Frame();
	CHECK(context.GetActiveWindow() == windows[1] && context.GetFocusId() == second[1]);
	showB = false;
	desk.Frame();
	desk.Key(Key::Tab, Ctrl);
	CHECK(context.GetActiveWindow() == windows[0]);
}

// ---------------------------------------------------------------- 단축키

TEST(Navigation, ShortcutsYieldToTypingPopupsAndOtherWindows)
{
	KeyDesk desk;
	Context& context = desk.context;
	std::string log;
	std::string text = "ab";
	WidgetId field = InvalidWidgetId;
	WidgetId a = InvalidWidgetId;
	WidgetId b = InvalidWidgetId;
	const WidgetId menu = context.GetId("Menu");
	desk.draw = [&]
	{
		if (context.TakeShortcut("Ctrl+S")) log += 'S';
		if (context.TakeShortcut("Ctrl+S")) log += '?';    // 한 번만 받는다
		if (context.TakeShortcut("Ctrl+Z", true)) log += 'Z';
		if (context.TakeShortcut("Del")) log += 'D';
		if (context.TakeShortcut("W")) log += 'W';
		if (context.TakeShortcut("F5")) log += '5';
		if (context.TakeShortcut("Space")) log += ' ';
		if (context.TakeShortcut({})) log += '!';
		a = context.GetId("A");
		b = context.GetId("B");
		{
			const WindowScope window(context, "A", { .rect = { 0, 0, 200, 200 } });
			if (context.TakeShortcut("F2")) log += 'a';
			field = context.GetId("##Text");
			InputText(context, "##Text", text);
		}
		{
			const WindowScope window(context, "B", { .rect = { 300, 0, 200, 200 } });
			if (context.TakeShortcut("F2")) log += 'b';
			(void)Button(context, "Go");
		}
		if (const PopupScope popup(context, "Menu"); popup)
			(void)MenuItem(context, "Item");
	};
	desk.Frame();
	desk.Frame();
	const auto press = [&](Shortcut _shortcut, bool _repeated = false)
	{
		log.clear();
		desk.Key(_shortcut.key, _shortcut.modifiers, _repeated);
		return log;
	};
	CHECK(press("Ctrl+S") == "S" && press("S").empty() && press("Ctrl+Shift+S").empty());
	CHECK(press("Ctrl+S", true).empty() && press("Ctrl+Z", true) == "Z");
	CHECK(press("W") == "W" && press("Del") == "D" && press("Space") == " ");
	CHECK(press("F2") == "b");
	context.RaiseWindow(a);
	CHECK(press("F2") == "a");

	context.SetFocus(field);
	desk.Frame();
	CHECK(press("Ctrl+S") == "S" && press("F5") == "5");
	CHECK(press("Del").empty() && press("W").empty() && press("Ctrl+Z").empty() && press("Space").empty());
	desk.Key(Key::Enter);
	CHECK(press("Del") == "D" && press("Ctrl+Z") == "Z");
	context.SetFocus(InvalidWidgetId);

	context.OpenPopup(menu, { 10, 10, 1, 1 });
	desk.Frame();
	CHECK(press("Ctrl+S").empty() && press("Del").empty());
	context.CloseAllPopups();
	desk.Frame();
	context.RaiseWindow(b);
	desk.Key(Key::Tab);
	CHECK(press("Space").empty() && press("W") == "W");    // 버튼에 테두리가 있으면 Space는 버튼의 것이다
}

TEST(Navigation, TellsAppWhichKeysItUses)
{
	MenuBarDesk desk;
	const Context& context = desk.context;
	CHECK(!context.WantsKey(Key::Enter) && !context.WantsKey(Key::Down) && !context.WantsKey(Key::W) && !context.WantsKey(Key::Escape));
	CHECK(context.WantsKey(Key::Tab) && context.WantsKey(Key::F10) && context.WantsKey(Key::Tab, Ctrl));    // 창이 활성이다
	desk.Key(Key::F10);
	CHECK(context.WantsKey(Key::Enter) && context.WantsKey(Key::Down) && context.WantsKey(Key::Escape) && !context.WantsKey(Key::W));
	CHECK(!context.WantsKey(Key::Down, Ctrl) && !context.WantsKey(Key::Tab, { .alt = true }));
	desk.Click(750, 550);                     // 바탕을 누르면 모두 앱의 것이다
	CHECK(context.GetFocusId() == InvalidWidgetId);
	CHECK(!context.WantsKey(Key::Tab) && !context.WantsKey(Key::Enter) && !context.WantsKey(Key::Down) && !context.WantsKey(Key::Escape));
}

TEST(Navigation, CanBeTurnedOff)
{
	MenuBarDesk desk;
	Context& context = desk.context;
	context.SetKeyboardNavigation(false);
	for (const Key key : { Key::Tab, Key::F10, Key::Down, Key::Enter })
		desk.Key(key);
	desk.Key(Key::Tab, Ctrl);
	CHECK(context.GetFocusId() == InvalidWidgetId && !context.WantsKey(Key::Tab) && !context.WantsKey(Key::F10));
	context.SetFocus(desk.field);
	desk.Frame();
	context.AddCharacter(U'x');
	desk.Key(Key::Enter);
	CHECK(desk.text == "x" && context.GetFocusId() == InvalidWidgetId);

	context.SetKeyboardNavigation(true);
	desk.Key(Key::F10);
	CHECK(context.GetFocusId() == desk.file);
	context.SetKeyboardNavigation(false);
	CHECK(context.GetFocusId() == InvalidWidgetId);
	desk.Frame();
}
