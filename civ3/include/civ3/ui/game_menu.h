#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

struct GameMenu : GamePopup {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void delete_owned(uint32_t) override;
	int32_t screen;
	uint32_t flags;
	DrawingFont* fonts[3];
	CIV3_FIELDS(screen, flags, fonts)
};

GamePopup* game_menu_construct(GamePopup* self);
void game_menu_destruct(GamePopup* self);
GamePopup* game_menu_delete(GamePopup* self, uint32_t flags);
GamePopup* game_menu_part_delete(Surface* part, uint32_t flags);
uint32_t game_menu_key(GameMenu* self, uint32_t character, uint32_t key);
uint32_t game_menu_show_map(GameMenu* self);
uint32_t game_menu_show(GameMenu* self);

} // namespace civ3::ui
