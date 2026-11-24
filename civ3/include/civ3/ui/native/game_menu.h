#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

struct GameMenuLayout {
	static constexpr bool partial = true;
	embed<GamePopup> popup;
	int32_t screen;
	uint32_t flags;
	gaddr<DrawingFont> fonts[3];
};
static_assert(offsetof(GameMenuLayout, screen) == 0x26b4);
static_assert(offsetof(GameMenuLayout, flags) == 0x26b8);
static_assert(offsetof(GameMenuLayout, fonts) == 0x26bc);

struct GameMenu : View<GameMenu, GameMenuLayout> {
	using View::View;
	CIV3_FIELDS(popup, screen, flags, fonts)
};

CIV3_GLOBAL(the_game_menu, game_menu, GameMenu);

GamePopup game_menu_construct(rc::Cpu& c, GamePopup self);
void game_menu_destruct(rc::Cpu& c, GamePopup self);
GamePopup game_menu_delete(rc::Cpu& c, GamePopup self, uint32_t flags);
GamePopup game_menu_part_delete(rc::Cpu& c, Surface part, uint32_t flags);
uint32_t game_menu_key(rc::Cpu& c, GameMenu self, uint32_t character, uint32_t key);
uint32_t game_menu_show_map(rc::Cpu& c, GameMenu self);
uint32_t game_menu_show(rc::Cpu& c, GameMenu self);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::game_menu_construct, game_menu_construct);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_destruct, game_menu_destruct);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_delete, game_menu_delete);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_part_delete, game_menu_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_key, game_menu_key);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_show_map, game_menu_show_map);
CIV3_NATIVE(thiscall, civ3::ui::game_menu_show, game_menu_show);
