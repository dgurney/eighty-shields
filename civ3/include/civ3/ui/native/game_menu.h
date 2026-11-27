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
// Original GameMenuLayout.screen = 0x26b4.
// Original GameMenuLayout.flags = 0x26b8.
// Original GameMenuLayout.fonts = 0x26bc.
struct GameMenu : View<GameMenu, GameMenuLayout> {
	using View::View;
	CIV3_FIELDS(popup, screen, flags, fonts)
};

CIV3_GLOBAL(the_game_menu, game_menu, GameMenu);

GamePopup game_menu_construct(GamePopup self);
void game_menu_destruct(GamePopup self);
GamePopup game_menu_delete(GamePopup self, uint32_t flags);
GamePopup game_menu_part_delete(Surface part, uint32_t flags);
uint32_t game_menu_key(GameMenu self, uint32_t character, uint32_t key);
uint32_t game_menu_show_map(GameMenu self);
uint32_t game_menu_show(GameMenu self);

} // namespace civ3::ui

