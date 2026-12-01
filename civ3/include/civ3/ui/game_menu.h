#pragma once

#include "civ3/by_value.h"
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

	// Its constructor is the game popup's with its own vtables; its
	// destructor (0x0056c590) the game popup's.
	GameMenu();
	~GameMenu() override;
	uint32_t on_key(uint32_t character, uint32_t key);
	uint32_t show_map();
	uint32_t show();
};

} // namespace civ3::ui
