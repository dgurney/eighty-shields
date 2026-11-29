// The tutorial's lesson popup (civ3/ui/popup/tutorial_popup.cpp), and the
// part of the original's tutorial object that the interface keeps.
#pragma once

#include "civ3/game/tutorial.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

namespace civ3 {

// What the original's tutorial object (globals::tutorial) holds from 0x78
// to 0x2784: what its lessons leave set, the city screen's pointers that
// show, and the lessons' popup. The save's TUTR record and the value hash
// stop at its given counts, before it.
struct TutorialScreenLayout {
	uint8_t lesson_state[0xc4 - 0x78]; // tutorial+0x78
	// Set while the lesson of the production button, the shields or the
	// citizens shows [guess: what the city screen highlights].
	uint32_t showing[3];               // tutorial+0xc4
	embed<GamePopup> lesson_popup;     // tutorial+0xd0, its lessons' popup (tutorial_construct, 0x005b05d0)
};
struct TutorialScreen : View<TutorialScreen, TutorialScreenLayout> {
	using View::View;
	CIV3_FIELDS(lesson_state, showing, lesson_popup)
};
CIV3_GLOBAL(the_tutorial_screen, tutorial_screen, TutorialScreen);

} // namespace civ3

namespace civ3::ui {

void tutorial_key_check();
void tutorial_draw_pointer(Tutorial self, int32_t x1, int32_t y1, int32_t x2, int32_t y2, Window window, Clip box);
void tutorial_popup_close(Window popup);
void tutorial_popup_paint(Popup popup);
GamePopup tutorial_popup_part_delete(Surface part, uint32_t flags);

} // namespace civ3::ui
