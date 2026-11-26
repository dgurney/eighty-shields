#pragma once

#include "civ3/ui/context_menu.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {

struct MenuBarEntryLayout {
	gaddr<ContextMenu> menu;
	uint8_t other[0x10];
};
static_assert(sizeof(MenuBarEntryLayout) == 0x14);
struct MenuBarEntry : View<MenuBarEntry, MenuBarEntryLayout> {
	using View::View;
	CIV3_FIELDS(menu)
};

struct MenuBarLayout {
	static constexpr bool partial = true;
	embed<Form> form;
	Code<uint32_t(int32_t)> chosen;
	uint8_t before_open[0xc];
	int32_t open_menu;
	uint8_t flags;
	uint8_t before_titles[3];
	embed<RegionMap> titles;
	uint8_t before_entries[0x10];
	embed<MenuBarEntry> entries[1]; // Only the start and stride are used here.
};
static_assert(offsetof(MenuBarLayout, chosen) == 0x574);
static_assert(offsetof(MenuBarLayout, open_menu) == 0x584);
static_assert(offsetof(MenuBarLayout, titles) == 0x58c);
static_assert(offsetof(MenuBarLayout, entries) == 0x5fc);

struct MenuBar : View<MenuBar, MenuBarLayout> {
	using View::View;
	CIV3_FIELDS(form, chosen, open_menu, flags, titles, entries)
	enum : uint8_t { holds_menu = 0x1, stays_open = 0x4 };
	Window menu_window(int32_t index) const { return at_address<Window>(entries()[index].menu().get()); }
};

uint32_t menu_bar_close(rc::Cpu& c, MenuBar self);
uint32_t menu_bar_choose(rc::Cpu& c, MenuBar self, int32_t id);
void menu_bar_hover(rc::Cpu& c, MenuBar self, int32_t x, int32_t y);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::menu_bar_close, menu_bar_close);
CIV3_NATIVE(thiscall, civ3::ui::menu_bar_choose, menu_bar_choose);
CIV3_NATIVE(thiscall, civ3::ui::menu_bar_hover, menu_bar_hover);
