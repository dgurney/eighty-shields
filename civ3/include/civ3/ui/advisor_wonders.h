// The wonders screen (F7, the global wonders_screen): a form with a page of
// six rows of wonders built or being built, by a scroll bar; and the splash
// that fades in the picture of a wonder as it is built.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::ui {

Form the_wonders_screen();

// Whether a city of the player's builds the wonder.
bool player_building_wonder(Player p, int32_t building);

// The splash's paint: its picture, tinted while it fades in and marked done
// once it has, its text and its name, in a grey that darkens as it fades in.
void wonder_splash_draw(Form self);

// The screen's paint: its background, title and the page of rows.
void wonders_screen_draw(Form self);
// Its rows counted anew (0x1f30) and those of the page drawn: each wonder that
// a player in the game has, then the same wonder that a city of that player
// builds, where the screen's player knows that player.
void wonders_screen_fill(Form self);
// A row: the player's colour and leader, the wonder's picture and name, and
// who has it and since when, or who builds it and where.
void wonders_screen_draw_row(Form self, int32_t player, int32_t building, uint32_t building_it);
// Escape and Enter close it; a function key but F7 closes it too and is kept
// (0x1f4c) for what opened the screen.
int32_t wonders_screen_key(Form self, uint32_t modifiers, int32_t key);
// A click on a row with a wonder opens its page of the Civilopedia.
void wonders_screen_click(Form self, int32_t x, int32_t y);
void wonders_screen_scrolled(Form self, uint32_t bar, int32_t position);
// Its button (id 4) closes it.
void wonders_screen_button(Form self, int32_t id);
void wonders_screen_wheel(Form self, int32_t delta, uint32_t x, uint32_t y);
// The hand cursor over a row with a wonder, where the game's preference has it.
void wonders_screen_mouse_move(Form self, int32_t x, int32_t y);
// Its art, window, labels, scroll bar, rows' boxes and button made. 1.
uint32_t wonders_screen_set_up(Form self);
// It set up, opened and run, and a key it kept posted after.
void wonders_screen_show(Form self);
// Its constructor and destructor.
Form wonders_screen_construct(Form self);
void wonders_screen_destruct(Form self);
Form wonders_screen_delete(Form self, uint32_t flags);
// The same through the vtable of the form's surface, at 0x274.
Form wonders_screen_part_delete(Surface surface, uint32_t flags);

} // namespace civ3::ui

