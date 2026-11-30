// The wonders screen (F7, the global wonders_screen): a form with a page of
// six rows of wonders built or being built, by a scroll bar; and the splash
// that fades in the picture of a wonder as it is built.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/text.h"

namespace civ3::ui {

struct WondersScreen : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Sprite background, row_back, row_front;
	ScrollBar scroll;
	UiRect boxes[6];
	FixedString<0x104> labels[5];
	int32_t top, count, shown[6];
	uint32_t kept_key;
	uint8_t hand;
	uint8_t pad[3];
	Button close_button;
	CIV3_FIELDS(background, row_back, row_front, scroll, boxes, labels, top, count, shown, kept_key, hand, close_button)
};
// Original WondersScreen.background = 0x574.
// Original WondersScreen.row_back = 0x5a0.
// Original WondersScreen.row_front = 0x5cc.
// Original WondersScreen.scroll = 0x5f8.
// Original WondersScreen.boxes = 0x19b8.
// Original WondersScreen.labels = 0x1a18.
// Original WondersScreen.top = 0x1f2c.
// Original WondersScreen.count = 0x1f30.
// Original WondersScreen.shown = 0x1f34.
// Original WondersScreen.kept_key = 0x1f4c.
// Original WondersScreen.hand = 0x1f50.
// Original WondersScreen.close_button = 0x1f54.

// Whether a city of the player's builds the wonder.
bool player_building_wonder(Player* p, int32_t building);

// The splash's paint: its picture, tinted while it fades in and marked done
// once it has, its text and its name, in a grey that darkens as it fades in.
void wonder_splash_draw(Form* self);

// The screen's paint: its background, title and the page of rows.
void wonders_screen_draw(Form* self);
// Its rows counted anew (0x1f30) and those of the page drawn: each wonder that
// a player in the game has, then the same wonder that a city of that player
// builds, where the screen's player knows that player.
void wonders_screen_fill(Form* self);
// A row: the player's colour and leader, the wonder's picture and name, and
// who has it and since when, or who builds it and where.
void wonders_screen_draw_row(Form* self, int32_t player, int32_t building, uint32_t building_it);
// Escape and Enter close it; a function key but F7 closes it too and is kept
// (0x1f4c) for what opened the screen.
int32_t wonders_screen_key(Form* self, uint32_t modifiers, int32_t key);
// A click on a row with a wonder opens its page of the Civilopedia.
void wonders_screen_click(Form* self, int32_t x, int32_t y);
void wonders_screen_scrolled(Form* self, uint32_t bar, int32_t position);
// Its button (id 4) closes it.
void wonders_screen_button(Form* self, int32_t id);
void wonders_screen_wheel(Form* self, int32_t delta, uint32_t x, uint32_t y);
// The hand cursor over a row with a wonder, where the game's preference has it.
void wonders_screen_mouse_move(Form* self, int32_t x, int32_t y);
// Its art, window, labels, scroll bar, rows' boxes and button made. 1.
uint32_t wonders_screen_set_up(Form* self);
// It set up, opened and run, and a key it kept posted after.
void wonders_screen_show(Form* self);
// Its constructor and destructor.
Form* wonders_screen_construct(Form* self);
void wonders_screen_destruct(Form* self);
Form* wonders_screen_delete(Form* self, uint32_t flags);
// The same through the vtable of the form's surface, at 0x274.
Form* wonders_screen_part_delete(Surface* surface, uint32_t flags);

} // namespace civ3::ui

