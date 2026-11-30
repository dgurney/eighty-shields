#pragma once

#include "civ3/ui/context_menu.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {

struct MenuBarEntry {
	ContextMenu* menu;
	uint8_t other[0x10];
	CIV3_FIELDS(menu)
};

struct MenuBar {
	static constexpr bool partial = true;
	Form form;
	Code<uint32_t(int32_t)> chosen;
	uint8_t before_open[0xc];
	int32_t open_menu;
	uint8_t flags;
	uint8_t before_titles[3];
	RegionMap titles;
	uint8_t before_entries[0x10];
	MenuBarEntry entries[1]; // Only the start and stride are used here.
	CIV3_FIELDS(form, chosen, open_menu, flags, titles, entries)
	enum : uint8_t { holds_menu = 0x1, stays_open = 0x4 };
	Window* menu_window(int32_t index) const { return static_cast<Window*>(entries[index].menu); }
};

uint32_t menu_bar_close(MenuBar* self);
uint32_t menu_bar_choose(MenuBar* self, int32_t id);
void menu_bar_hover(MenuBar* self, int32_t x, int32_t y);

} // namespace civ3::ui
