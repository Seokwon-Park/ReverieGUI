#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 바탕에 버튼과 글자 칸이 있고, 그 위에 모달 창 두 개를 띄울 수 있다. 글꼴이 없어서 버튼의 높이는 12다.
	struct ModalDesk : Desk
	{
		WidgetId ask = InvalidWidgetId;
		WidgetId second = InvalidWidgetId;
		WidgetId back = InvalidWidgetId;
		WidgetId backText = InvalidWidgetId;
		WidgetId name = InvalidWidgetId;
		WidgetId save = InvalidWidgetId;
		WidgetId other = InvalidWidgetId;
		WidgetId cancel = InvalidWidgetId;
		WidgetId secondOk = InvalidWidgetId;
		WidgetId combo = InvalidWidgetId;
		bool     showName = false;
		bool     showCombo = false;
		bool     opensSecond = false;
		int      index = 0;
		int      backClicks = 0;
		int      saves = 0;
		int      others = 0;
		int      cancels = 0;
		int      oks = 0;
		int      backShortcuts = 0;
		int      modalShortcuts = 0;
		std::string text = "back";
		std::string nameText;

		ModalDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 0, 0, 200, 100 }, { .direction = Direction::Column });
				back = context.GetId("Back");
				backClicks += Button(context, "Back", Size::Grow());
				backText = context.GetId("##Text");
				InputText(context, "##Text", text);
				context.EndLayout();

				ask = context.GetId("Ask");
				if (const ModalScope modal(context, "Ask", { .title = "Ask", .minWidth = 300 }); modal)
				{
					if (showName)
					{
						name = context.GetId("##Name");
						InputText(context, "##Name", nameText);
					}
					if (showCombo)
					{
						constexpr std::array<std::string_view, 3> Items = { "A", "B", "C" };
						combo = context.GetId("##Combo");
						Combo(context, "##Combo", index, Items);
					}
					other = context.GetId("Other");
					others += ModalButton(context, "Other");
					save = context.GetId("Save");
					if (ModalButton(context, "Save", ModalKey::Enter))
					{
						++saves;
						if (opensSecond)
							context.OpenModal(second);
						else
							modal.Close();
					}
					cancel = context.GetId("Cancel");
					if (ModalButton(context, "Cancel", ModalKey::Escape))
					{
						++cancels;
						modal.Close();
					}
					modalShortcuts += context.TakeShortcut("Ctrl+S");
				}
				second = context.GetId("Second");
				if (const ModalScope modal(context, "Second", { .minWidth = 100 }); modal)
				{
					secondOk = context.GetId("OK");
					if (ModalButton(context, "OK", ModalKey::EnterOrEscape))
					{
						++oks;
						modal.Close();
					}
				}
				backShortcuts += context.TakeShortcut("Ctrl+S");
			};
			Frame();
			Frame();
		}

		void Open()
		{
			const auto drawAll = draw;
			draw = [&] { drawAll(); context.OpenModal(ask); };
			Frame();
			draw = drawAll;
			Frame();
			Frame();
		}

		void Type(Key _key, KeyModifiers _modifiers = {}, bool _repeated = false)
		{
			context.AddKey(_key, _modifiers, _repeated);
			Frame();
			Frame();
		}

		void ClickWidget(WidgetId _id)
		{
			const Rect rect = Shown(_id);
			Click(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
		}

		bool IsOpen() const { return context.IsPopupOpen(ask); }
	};
}

TEST(Modal, SitsInTheMiddleOverADimmedScreen)
{
	ModalDesk desk;
	CHECK(!desk.context.IsModalOpen() && desk.context.GetDrawData().lists.size() == 1);
	desk.Open();
	CHECK(desk.context.IsModalOpen());
	const Rect rect = desk.Shown(desk.ask);
	CHECK(rect.w == 300);
	CHECK(rect.x == 250 && rect.y == (600 - rect.h) * 0.5f);

	const DrawData& data = desk.context.GetDrawData();
	CHECK(data.lists.size() == 3);             // 바탕, 어두운 막, 창
	CHECK(data.lists[1]->GetVertices().size() == 4);

	desk.display = { 200, 40 };                // 앱의 창이 더 작아도 밖으로 나가지 않는다
	desk.Frame();
	const Rect small = desk.Shown(desk.ask);
	CHECK(small.x == 0 && small.y == 0 && small.w == 200 && small.h == 40);
}

TEST(Modal, BlocksTheMouseBehind)
{
	ModalDesk desk;
	desk.ClickWidget(desk.back);
	CHECK(desk.backClicks == 1);
	desk.Open();
	desk.ClickWidget(desk.back);
	CHECK(desk.backClicks == 1 && desk.IsOpen());
	CHECK(desk.context.WantsMouse({ 700, 500 }));
	desk.context.AddMousePosition({ 700, 500 });
	desk.context.AddMouseButton(MouseButton::Right, true);
	desk.Frame();
	desk.Frame();
	CHECK(desk.IsOpen());
	desk.context.AddMouseButton(MouseButton::Right, false);
	desk.context.AddWindowFocus(false);
	desk.Frame();
	desk.Frame();
	CHECK(desk.IsOpen());

	desk.ClickWidget(desk.save);
	CHECK(desk.saves == 1 && !desk.IsOpen());
	desk.ClickWidget(desk.back);
	CHECK(desk.backClicks == 2);
}

TEST(Modal, BlocksKeysAndShortcutsBehind)
{
	ModalDesk desk;
	desk.ClickWidget(desk.backText);
	CHECK(desk.context.IsEditing(desk.backText));
	CHECK(!desk.context.WantsKey(Key::F5) || desk.context.WantsTextInput());
	desk.Open();
	CHECK(!desk.context.IsEditing(desk.backText));
	desk.context.AddCharacter(U'x');
	desk.Frame();
	CHECK(desk.text == "back");
	CHECK(desk.context.WantsKey(Key::F5) && desk.context.WantsKey(Key::W));
	desk.Type(Key::S, { .ctrl = true });
	CHECK(desk.backShortcuts == 0 && desk.modalShortcuts == 1);

	// 닫으면 치던 칸으로 돌아간다
	desk.Type(Key::Escape);
	CHECK(desk.cancels == 1 && !desk.IsOpen());
	CHECK(desk.context.IsEditing(desk.backText));
	desk.context.AddCharacter(U'x');
	desk.Frame();
	CHECK(desk.text != "back");
	desk.Type(Key::S, { .ctrl = true });
	CHECK(desk.backShortcuts == 1);
}

TEST(Modal, EnterAndEscape)
{
	ModalDesk desk;
	desk.Open();
	CHECK(desk.context.GetFocusId() == desk.save);
	desk.Type(Key::Enter, {}, true);           // 창을 연 Enter를 계속 누르고 있다
	CHECK(desk.saves == 0 && desk.IsOpen());
	desk.Type(Key::Enter);
	CHECK(desk.saves == 1 && !desk.IsOpen());

	desk.Open();
	desk.Type(Key::Tab);                       // Save 다음은 Cancel이고, Enter는 이제 Cancel을 누른다
	CHECK(desk.context.GetFocusId() == desk.cancel);
	desk.Type(Key::Enter);
	CHECK(desk.saves == 1 && desk.cancels == 1 && !desk.IsOpen());

	desk.Open();
	desk.Type(Key::Tab);
	desk.Type(Key::Tab);                       // 창 안에서만 돈다
	CHECK(desk.context.GetFocusId() == desk.other);
	desk.Type(Key::Tab);
	CHECK(desk.context.GetFocusId() == desk.save);
	desk.Type(Key::Escape);
	CHECK(desk.cancels == 2 && !desk.IsOpen());
}

TEST(Modal, EnterAfterPressingEmptySpace)
{
	ModalDesk desk;
	desk.Open();
	const Rect rect = desk.Shown(desk.ask);
	desk.Click(rect.x + 2, rect.y + 20);
	CHECK(desk.IsOpen());
	desk.Type(Key::Tab);
	CHECK(desk.context.GetFocusId() == desk.save);
	desk.Click(rect.x + 2, rect.y + 20);
	desk.Type(Key::Enter);
	CHECK(desk.saves == 1);
}

TEST(Modal, WorksWithoutKeyboardNavigation)
{
	ModalDesk desk;
	desk.context.SetKeyboardNavigation(false);
	desk.Open();
	desk.Type(Key::Enter);
	CHECK(desk.saves == 1 && !desk.IsOpen());
	desk.Open();
	desk.Type(Key::Escape);
	CHECK(desk.cancels == 1 && !desk.IsOpen());
}

TEST(Modal, TextField)
{
	ModalDesk desk;
	desk.showName = true;
	desk.Open();
	desk.ClickWidget(desk.name);
	CHECK(desk.context.IsEditing(desk.name));
	desk.context.AddCharacter(U'a');
	desk.Type(Key::Escape);                    // 편집만 끝낸다
	CHECK(desk.IsOpen() && desk.nameText.empty() && desk.cancels == 0);
	desk.ClickWidget(desk.name);
	desk.context.AddCharacter(U'a');
	desk.Type(Key::Enter);                     // 치던 이름으로 바로 저장한다
	CHECK(desk.nameText == "a" && desk.saves == 1 && !desk.IsOpen());

	// 열면서 글자 칸을 고른다
	const auto drawAll = desk.draw;
	desk.draw = [&] { drawAll(); desk.context.OpenModal(desk.ask); desk.context.SetFocus(desk.name); };
	desk.Frame();
	desk.draw = drawAll;
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.IsEditing(desk.name));
}

TEST(Modal, SecondOnTop)
{
	ModalDesk desk;
	desk.opensSecond = true;
	desk.Open();
	desk.Type(Key::Enter);
	desk.Frame();
	CHECK(desk.context.IsPopupOpen(desk.second) && desk.IsOpen());
	CHECK(desk.context.GetDrawData().lists.size() == 4);    // 막은 하나고 맨 위의 창 바로 뒤에 있다
	CHECK(desk.context.GetDrawData().lists[2]->GetVertices().size() == 4);

	desk.ClickWidget(desk.cancel);             // 앞의 창에 가려지지 않았어도 막혀 있다
	CHECK(desk.cancels == 0 && desk.IsOpen());
	desk.Type(Key::S, { .ctrl = true });
	CHECK(desk.modalShortcuts == 0 && desk.backShortcuts == 0);

	desk.Type(Key::Escape);
	CHECK(desk.oks == 1 && desk.cancels == 0);
	CHECK(!desk.context.IsPopupOpen(desk.second) && desk.IsOpen());
	CHECK(desk.context.GetFocusId() == desk.save);
	desk.Type(Key::Escape);
	CHECK(desk.cancels == 1 && !desk.IsOpen());
}

TEST(Modal, ComboInside)
{
	ModalDesk desk;
	desk.showCombo = true;
	desk.Open();
	const WidgetId list = HashId("##Popup", desk.combo);
	desk.ClickWidget(desk.combo);
	CHECK(desk.context.IsPopupOpen(list) && desk.IsOpen());
	desk.Type(Key::Escape);                    // 목록만 닫는다
	CHECK(!desk.context.IsPopupOpen(list) && desk.IsOpen() && desk.cancels == 0);
	desk.ClickWidget(desk.combo);
	desk.Click(700, 500);                      // 바깥을 눌러도 목록만 닫힌다
	CHECK(!desk.context.IsPopupOpen(list) && desk.IsOpen());
	desk.ClickWidget(desk.combo);
	const Rect rows = desk.Shown(list);
	desk.Click(rows.x + 20, rows.y + 14);
	CHECK(desk.index == 1 && !desk.context.IsPopupOpen(list) && desk.IsOpen());
	desk.ClickWidget(desk.combo);
	desk.context.AddWindowFocus(false);
	desk.Frame();
	CHECK(!desk.context.IsPopupOpen(list) && desk.IsOpen());
}

TEST(Modal, OpensFromAMenu)
{
	Desk desk;
	WidgetId ask = InvalidWidgetId;
	WidgetId title = InvalidWidgetId;
	WidgetId item = InvalidWidgetId;
	int      yes = 0;
	desk.draw = [&]
	{
		ask = desk.context.GetId("Ask");
		desk.context.BeginLayout("Test", { 0, 0, 800, 20 });
		{
			const MenuBarScope bar(desk.context);
			title = desk.context.GetId("File");
			if (const MenuScope file(desk.context, "File"); file)
			{
				item = desk.context.GetId("New");
				if (MenuItem(desk.context, "New"))
					desk.context.OpenModal(ask);
			}
		}
		desk.context.EndLayout();
		if (const ModalScope modal(desk.context, "Ask"); modal)
		{
			if (ModalButton(desk.context, "Yes", ModalKey::EnterOrEscape))
			{
				++yes;
				modal.Close();
			}
		}
	};
	desk.Frame();
	desk.Frame();
	const auto center = [&](WidgetId _id) { const Rect rect = desk.Shown(_id); return Vec2{ rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f }; };
	desk.Click(center(title).x, center(title).y);
	desk.Click(center(item).x, center(item).y);
	CHECK(desk.context.IsPopupOpen(ask));
	desk.Move(center(title).x, center(title).y);    // 뒤쪽의 메뉴는 마우스를 올려도 열리지 않는다
	desk.Click(center(title).x, center(title).y);
	CHECK(!desk.context.IsPopupOpen(HashId("##Popup", title)) && desk.context.IsPopupOpen(ask));
	desk.context.AddKey(Key::Enter);
	desk.Frame();
	desk.Frame();
	CHECK(yes == 1 && !desk.context.IsModalOpen());

	// 키보드로 메뉴에서 열고, 답한 뒤 메뉴 바에 머물지 않는다
	desk.context.AddKey(Key::F10);
	desk.Frame();
	desk.context.AddKey(Key::Down);
	desk.Frame();
	desk.Frame();
	desk.context.AddKey(Key::Enter);
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.IsPopupOpen(ask));
	desk.context.AddKey(Key::Enter);
	desk.Frame();
	desk.Frame();
	CHECK(yes == 2 && !desk.context.IsModalOpen() && desk.context.GetFocusId() == InvalidWidgetId);
}

TEST(Modal, ClosesWhenNotDrawn)
{
	ModalDesk desk;
	desk.Open();
	desk.draw = [] {};
	desk.Frame();
	CHECK(!desk.context.IsModalOpen());
}

TEST(Modal, StopsADrag)
{
	Desk desk;
	float value = 0.0f;
	bool opens = false;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 0, 0, 200, 20 });
		DragFloat(desk.context, "##Value", value);
		desk.context.EndLayout();
		if (opens)
			desk.context.OpenModal(desk.context.GetId("Ask"));
		if (const ModalScope modal(desk.context, "Ask"); modal)
			(void)ModalButton(desk.context, "OK", ModalKey::Enter);
	};
	desk.Frame();
	desk.Frame();
	desk.Drag({ 50, 5 }, { 80, 5 });
	const float dragged = value;
	CHECK(dragged != 0.0f);
	opens = true;
	desk.Frame();
	desk.context.AddMousePosition({ 150, 5 });
	desk.Frame();
	CHECK(value == dragged && desk.context.IsModalOpen());
}

TEST(Modal, BlocksAndDimsDetachedWindows)
{
	constexpr std::array<Rect, 1> Screens = { Rect{ 0, 0, 1920, 1080 } };
	Desk desk;
	desk.context.SetDesktop({ 500, 200 }, Screens);
	WidgetId panel = InvalidWidgetId;
	WidgetId ask = InvalidWidgetId;
	WidgetId hit = InvalidWidgetId;
	Rect     panelRect = { 900, 100, 200, 150 };    // 앱의 창은 폭이 800이다
	int      clicks = 0;
	desk.draw = [&]
	{
		panel = desk.context.GetId("Panel");
		{
			const WindowScope window(desk.context, "Panel", { .rect = panelRect });
			hit = desk.context.GetId("Hit");
			clicks += Button(desk.context, "Hit", Size::Grow());
		}
		ask = desk.context.GetId("Ask");
		if (const ModalScope modal(desk.context, "Ask"); modal)
			(void)ModalButton(desk.context, "OK", ModalKey::Enter);
	};
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetDetachedWindows().size() == 1);
	const Rect hitRect = desk.Shown(hit);
	const Vec2 hitAt = { hitRect.x + hitRect.w * 0.5f, hitRect.y + hitRect.h * 0.5f };
	CHECK(hitAt.x > 800);
	const std::uint32_t before = desk.context.GetDetachedWindows()[0].drawData.totalVertices;
	desk.Click(hitAt.x, hitAt.y);
	CHECK(clicks == 1);

	const auto drawAll = desk.draw;
	desk.draw = [&] { drawAll(); desk.context.OpenModal(ask); };
	desk.Frame();
	desk.draw = drawAll;
	desk.Frame();
	desk.Frame();
	desk.Click(hitAt.x, hitAt.y);
	CHECK(clicks == 1 && desk.context.IsModalOpen());
	CHECK(desk.context.GetDetachedWindows().size() == 1);    // 모달 창은 앱의 창 안에 있다
	CHECK(desk.context.GetDetachedWindows()[0].drawData.totalVertices >= before + 4);

	// 밖으로 나온 창이 앱의 창 가운데를 가리면 모달 창도 OS 창으로 나와서 그 앞에 뜬다
	desk.context.SetWindowRect(panel, { 350, 250, 600, 150 });
	desk.Frame();
	desk.Frame();
	desk.Frame();
	const auto detached = desk.context.GetDetachedWindows();
	CHECK(detached.size() == 2 && detached[0].id == panel && detached[1].id == ask);
}

TEST(Modal, SizesComeFromTheme)
{
	ModalDesk desk;
	desk.Open();
	const Rect window = desk.Shown(desk.ask);
	Rect other = desk.Shown(desk.other);
	Rect save = desk.Shown(desk.save);
	CHECK(other.x == window.x + 1 + 12 && other.w == 80);    // 테두리 1과 여백
	CHECK(save.y == other.Bottom() + 12);

	Theme& theme = desk.context.GetTheme();
	theme.modalPadding = 20.0f;
	theme.modalGap = 5.0f;
	theme.modalButtonWidth = 120.0f;
	desk.Frame();
	other = desk.Shown(desk.other);
	save = desk.Shown(desk.save);
	CHECK(other.x == desk.Shown(desk.ask).x + 1 + 20 && other.w == 120);
	CHECK(save.y == other.Bottom() + 5);
}
