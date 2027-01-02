#include <cmath>
#include <optional>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 바탕에 놓인 색 하나. 상자는 색 칸의 아래에 열린다.
	struct ColorDesk : Desk
	{
		float    rgb[3] = { 1.0f, 0.0f, 0.0f };
		int      changes = 0;
		bool     asBytes = false;    // 앱이 색을 바이트로 저장한다
		bool     mixed = false;
		WidgetId swatch = InvalidWidgetId;
		WidgetId popup = InvalidWidgetId;
		WidgetId green = InvalidWidgetId;

		ColorDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, 400, 100 }, { .direction = Direction::Column });
				context.PushId("Color");
				swatch = context.GetId("##Swatch");
				popup = context.GetId("##Popup");
				green = context.GetId("##G");
				context.PopId();
				changes += ColorEdit(context, "Color", rgb, { .mixed = mixed });
				context.EndLayout();
				if (asBytes)
					for (float& channel : rgb)
						channel = std::round(channel * 255.0f) / 255.0f;
			};
			Frame();
			Frame();
		}

		bool IsOpen() const { return context.IsPopupOpen(popup); }

		void Open()
		{
			const Rect rect = Shown(swatch);
			Click(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
			Frame();
		}

		// 상자 안의 ID는 팝업의 범위 안에서 만들어진다
		Rect Inside(std::string_view _name) const { return Shown(HashId(_name, HashId("##Body", popup))); }

		Vec2 At(std::string_view _name, float _x, float _y) const
		{
			const Rect rect = Inside(_name);
			return { rect.x + rect.w * _x, rect.y + rect.h * _y };
		}

		bool IsNear(float _r, float _g, float _b, float _error = 0.01f) const
		{
			return std::abs(rgb[0] - _r) <= _error && std::abs(rgb[1] - _g) <= _error && std::abs(rgb[2] - _b) <= _error;
		}
	};
}

TEST(ColorEdit, SwatchOpensPickerWithoutChangingColor)
{
	ColorDesk desk;
	desk.rgb[0] = 0.123456f;
	desk.rgb[1] = 3.0f;    // 범위 밖의 값도 건드리지 않으면 그대로다
	CHECK(!desk.IsOpen());
	desk.Open();
	CHECK(desk.IsOpen());
	CHECK(desk.Inside("##Pad").w == 160.0f && desk.Inside("##Pad").h == 160.0f);
	CHECK(desk.Inside("##Hue").h == 160.0f);
	desk.Frame();
	CHECK(desk.changes == 0);
	CHECK(desk.rgb[0] == 0.123456f && desk.rgb[1] == 3.0f && desk.rgb[2] == 0.0f);

	desk.Click(700, 500);
	CHECK(!desk.IsOpen());
	CHECK(desk.changes == 0);
}

TEST(ColorEdit, PadPicksSaturationAndValue)
{
	ColorDesk desk;
	desk.Open();
	const Vec2 middle = desk.At("##Pad", 0.5f, 0.5f);
	desk.Click(middle.x, middle.y);
	CHECK(desk.IsNear(0.5f, 0.25f, 0.25f));
	CHECK(desk.changes == 1);
	CHECK(desk.IsOpen());

	// 밖으로 끌면 가장자리에 멈춘다
	desk.Drag(middle, { middle.x + 500.0f, middle.y - 300.0f });
	CHECK(desk.IsNear(1.0f, 0.0f, 0.0f, 0.0001f));
	desk.context.AddMousePosition({ middle.x - 300.0f, middle.y - 300.0f });
	desk.Frame();
	CHECK(desk.IsNear(1.0f, 1.0f, 1.0f, 0.0001f));
	desk.Release();
}

TEST(ColorEdit, MixedTakesSameColor)
{
	ColorDesk desk;
	desk.mixed = true;
	desk.Open();
	CHECK(desk.changes == 0);    // 여는 것만으로는 바뀌지 않는다
	const Vec2 top = desk.At("##Hue", 0.5f, 0.0f);
	desk.Click(top.x, top.y);
	CHECK(desk.IsNear(1.0f, 0.0f, 0.0f));
	CHECK(desk.changes >= 1);    // 보여 주던 색과 같아도 나머지 색들이 바뀌어야 한다
}

TEST(ColorEdit, HueBarPicksEveryHue)
{
	ColorDesk desk;
	desk.Open();
	const float expected[6][3] = { { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 1, 1 }, { 0, 0, 1 }, { 1, 0, 1 } };
	for (int i = 0; i < 6; ++i)
	{
		const Vec2 at = desk.At("##Hue", 0.5f, static_cast<float>(i) / 6.0f);
		desk.Click(at.x, at.y);
		CHECK(desk.IsNear(expected[i][0], expected[i][1], expected[i][2], 0.03f));
	}
}

TEST(ColorEdit, KeepsHueThroughGrayAndBlack)
{
	for (const bool asBytes : { false, true })
	{
		ColorDesk desk;
		desk.asBytes = asBytes;
		desk.rgb[0] = 0.0f;
		desk.rgb[2] = 1.0f;    // 파랑
		desk.Open();
		const Vec2 topRight = desk.At("##Pad", 1.0f, 0.0f);
		const Vec2 bottomLeft = desk.At("##Pad", 0.0f, 1.0f);
		desk.Drag({ topRight.x - 1.0f, topRight.y }, { topRight.x, bottomLeft.y + 10.0f });
		CHECK(desk.IsNear(0, 0, 0, 0.0f));
		desk.context.AddMousePosition({ bottomLeft.x - 10.0f, topRight.y });
		desk.Frame();
		CHECK(desk.IsNear(1, 1, 1, 0.0f));
		desk.context.AddMousePosition({ topRight.x + 10.0f, topRight.y });
		desk.Frame();
		CHECK(desk.IsNear(0, 0, 1, 0.005f));
		desk.Release();
	}
}

TEST(ColorEdit, FollowsColorChangedByApp)
{
	ColorDesk desk;
	desk.Open();
	desk.rgb[0] = 0.0f;
	desk.rgb[1] = 1.0f;
	desk.Frame();
	CHECK(desk.changes == 0);
	const Vec2 middle = desk.At("##Pad", 0.5f, 0.0f);
	desk.Click(middle.x, middle.y);
	CHECK(desk.IsNear(0.5f, 1.0f, 0.5f));
}

TEST(ColorEdit, FieldsChangeOneChannel)
{
	ColorDesk desk;
	const Rect green = desk.Shown(desk.green);
	CHECK(!green.IsEmpty());
	const Vec2 from = { green.x + green.w * 0.5f, green.y + green.h * 0.5f };
	desk.Drag(from, { from.x + 25.0f, from.y });
	CHECK(desk.IsNear(1.0f, 0.25f, 0.0f, 0.0001f));
	CHECK(desk.changes == 1);
	desk.context.AddMousePosition({ from.x + 500.0f, from.y });
	desk.Frame();
	CHECK(desk.IsNear(1.0f, 1.0f, 0.0f, 0.0001f));
	desk.Release();
	CHECK(!desk.IsOpen());
}
