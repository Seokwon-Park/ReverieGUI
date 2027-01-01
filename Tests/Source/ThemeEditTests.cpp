#include <string>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	const ThemeField* FindField(std::string_view _name)
	{
		for (const ThemeField& field : GetThemeFields())
			if (field.name == _name)
				return &field;
		return nullptr;
	}

	// 바탕에 놓인 목록 하나. 찾는 글자를 주면 구역의 제목 없이 줄만 나온다
	struct ThemeDesk : Desk
	{
		Theme            theme;
		Theme*           target = &theme;
		std::string_view filter = "rounding";
		int              changes = 0;

		ThemeDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 0, 0, 400, 600 }, { .direction = Direction::Column });
				changes += ThemeEdit(context, *target, Theme::Dark(), { .filter = filter });
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		static WidgetId GetListId() { return HashId("ThemeEdit", HashId("Test", InvalidWidgetId)); }
		static WidgetId GetRowId(std::string_view _field) { return HashId(_field, GetListId()); }
		static WidgetId GetSizeId(std::string_view _field) { return HashId(_field, GetRowId(_field)); }
		static WidgetId GetResetId(std::string_view _field) { return HashId("Reset", GetRowId(_field)); }

		bool IsShown(WidgetId _id) const { return context.GetLayoutRect(_id).has_value(); }

		void ClickAt(WidgetId _id, float _ratio = 0.5f)
		{
			const Rect rect = Shown(_id);
			Click(rect.x + rect.w * _ratio, rect.y + rect.h * 0.5f);
		}
	};
}

// ---------------------------------------------------------------- 값 목록

TEST(ThemeEdit, FieldsAreUniqueGroupedAndInRange)
{
	const auto fields = GetThemeFields();
	for (std::size_t i = 0; i < fields.size(); ++i)
	{
		CHECK((fields[i].color != nullptr) != (fields[i].size != nullptr));
		for (std::size_t j = 0; j < i; ++j)
		{
			CHECK(fields[i].name != fields[j].name);
			if (fields[i].color != nullptr)
				CHECK(fields[i].color != fields[j].color);
			else
				CHECK(fields[i].size != fields[j].size);

			// 같은 그룹은 이어져 있다
			if (fields[j].group == fields[i].group)
				CHECK(fields[i - 1].group == fields[i].group);
		}

		// 처음 값을 편집할 때의 범위로 나타낼 수 있다
		for (const Theme& theme : { Theme::Dark(), Theme::Light() })
		{
			if (fields[i].size != nullptr)
				CHECK(theme.*fields[i].size >= 0.0f && theme.*fields[i].size <= fields[i].max);
			else
				CHECK(fields[i].hasAlpha || (theme.*fields[i].color).A() == 255);
		}
	}
}

TEST(ThemeEdit, WritesOnlyChangedValuesAsCode)
{
	Theme theme;
	CHECK(WriteThemeCode(theme, Theme::Dark()).empty());

	theme.tooltipDelay = 0.35f;
	theme.rounding = 6.0f;
	theme.accent = Color::FromBytes(1, 20, 255);
	theme.modalDim = Color::FromBytes(0, 0, 0, 80);
	CHECK(WriteThemeCode(theme, Theme::Dark()) ==
		"theme.modalDim = Color::FromBytes(0, 0, 0, 80);\n"
		"theme.accent = Color::FromBytes(1, 20, 255);\n"
		"theme.rounding = 6.0f;\n"
		"theme.tooltipDelay = 0.35f;\n");
}

// ---------------------------------------------------------------- 편집

TEST(ThemeEdit, ChangesOneValueAndResetsIt)
{
	ThemeDesk desk;
	CHECK(desk.changes == 0);
	CHECK(!desk.IsShown(ThemeDesk::GetResetId("rounding")));

	desk.ClickAt(ThemeDesk::GetSizeId("rounding"), 0.75f);
	CHECK(desk.changes > 0);
	CHECK(desk.theme.rounding > 8.0f && desk.theme.rounding < 16.0f);
	Theme expected = Theme::Dark();
	expected.rounding = desk.theme.rounding;
	CHECK(desk.theme == expected);

	// 바뀐 줄에만 버튼이 나오고, 칸의 폭은 그대로다
	CHECK(desk.IsShown(ThemeDesk::GetResetId("rounding")));
	CHECK(!desk.IsShown(ThemeDesk::GetResetId("rowRounding")));
	CHECK(desk.Shown(ThemeDesk::GetSizeId("rounding")).w == desk.Shown(ThemeDesk::GetSizeId("rowRounding")).w);

	desk.changes = 0;
	desk.ClickAt(ThemeDesk::GetResetId("rounding"));
	CHECK(desk.changes == 1);
	CHECK(desk.theme == Theme::Dark());
	desk.Frame();
	CHECK(!desk.IsShown(ThemeDesk::GetResetId("rounding")));
}

TEST(ThemeEdit, KeepsAlphaAndOtherColors)
{
	ThemeDesk desk;
	desk.filter = "modalDim";
	desk.Frame();
	desk.Frame();

	// 빨강을 끌어도 투명도는 그대로다
	const WidgetId row = ThemeDesk::GetRowId("modalDim");
	const Rect red = desk.Shown(HashId("##R", HashId("modalDim", row)));
	desk.Drag({ red.x + red.w * 0.5f, red.y + red.h * 0.5f }, { red.x + red.w * 0.5f + 50.0f, red.y + red.h * 0.5f });
	desk.Release();
	CHECK(desk.theme.modalDim.R() > 0);
	CHECK(desk.theme.modalDim.G() == 0 && desk.theme.modalDim.B() == 0);
	CHECK(desk.theme.modalDim.A() == Theme::Dark().modalDim.A());

	const Color before = desk.theme.modalDim;
	const Rect alpha = desk.Shown(HashId("##Alpha", row));
	desk.Drag({ alpha.x + alpha.w * 0.5f, alpha.y + alpha.h * 0.5f }, { alpha.x + alpha.w * 0.5f + 20.0f, alpha.y + alpha.h * 0.5f });
	desk.Release();
	CHECK(desk.theme.modalDim.A() > before.A());
	CHECK(desk.theme.modalDim.R() == before.R());
}

// 쓰고 있는 테마를 바로 고쳐도 바꾼 값이 남고, 목록이 잠깐 바꾼 라벨의 폭은 남지 않는다
TEST(ThemeEdit, EditsThemeInUse)
{
	ThemeDesk desk;
	desk.target = &desk.context.GetTheme();
	const Theme before = desk.context.GetTheme();
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetTheme() == before);

	desk.ClickAt(ThemeDesk::GetSizeId("rowRounding"), 0.75f);
	Theme expected = before;
	expected.rowRounding = desk.context.GetTheme().rowRounding;
	CHECK(expected.rowRounding != before.rowRounding);
	CHECK(desk.context.GetTheme() == expected);
}

// ---------------------------------------------------------------- 찾기

TEST(ThemeEdit, FilterMatchesNamesAndGroups)
{
	ThemeDesk desk;
	const auto isShown = [&](std::string_view _filter, std::string_view _field)
	{
		desk.filter = _filter;
		desk.Frame();
		desk.Frame();
		const ThemeField* field = FindField(_field);
		CHECK(field != nullptr);
		return desk.IsShown(field->size != nullptr ? ThemeDesk::GetSizeId(_field) : HashId("##R", HashId(_field, ThemeDesk::GetRowId(_field))));
	};
	CHECK(isShown("padding", "paddingX"));
	CHECK(isShown("PADDING", "modalPadding"));
	CHECK(!isShown("padding", "gap"));
	CHECK(isShown("delays", "submenuDelay"));    // 그룹의 이름
	CHECK(isShown("titles", "header"));
	CHECK(!isShown("titles", "text"));
	CHECK(!isShown("없는 이름", "text"));
}

TEST(ThemeEdit, FindsValuesInClosedSections)
{
	ThemeDesk desk;
	desk.filter = "";
	desk.Frame();
	desk.Frame();
	const WidgetId section = HashId("Shape", ThemeDesk::GetListId());
	const WidgetId inside = HashId("rounding", HashId("rounding", section));
	CHECK(desk.IsShown(section) && desk.IsShown(inside));

	desk.context.SetExpanded(section, false);
	desk.Frame();
	desk.Frame();
	CHECK(desk.IsShown(section) && !desk.IsShown(inside));

	desk.filter = "rounding";
	desk.Frame();
	desk.Frame();
	CHECK(!desk.IsShown(section));
	CHECK(desk.IsShown(ThemeDesk::GetSizeId("rounding")));
}
