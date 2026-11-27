#pragma once

#include "civ3/ui/context_menu.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {

struct MenuBarEntryLayout {
	gaddr<ContextMenu> menu;
	uint8_t other[0x10];
};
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
struct MenuBar : View<MenuBar, MenuBarLayout> {
	using View::View;
	CIV3_FIELDS(form, chosen, open_menu, flags, titles, entries)
	enum : uint8_t { holds_menu = 0x1, stays_open = 0x4 };
	Window menu_window(int32_t index) const { return at_address<Window>(entries()[index].menu().get()); }
};

uint32_t menu_bar_close(MenuBar self);
uint32_t menu_bar_choose(MenuBar self, int32_t id);
void menu_bar_hover(MenuBar self, int32_t x, int32_t y);

} // namespace civ3::ui
