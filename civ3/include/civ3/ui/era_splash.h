// The splash of a new era (the global era_splash, a form of its own):
// the era's pictures fading one into the next, its text, a choice of the
// science advisor or not, and its OK and close buttons
// (civ3/ui/era_splash.cpp).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/radio_list.h"

namespace civ3 {

struct EraSplashLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x000, with the era splash's vtables
	gaddr<Sprite> next_picture;         // 0x574, the next era's sprite, or none
	gaddr<Sprite> picture;              // 0x578, the era's sprite, or none
	char text[0x104];                  // 0x57c, its text (the script's TECH_NEW_ERA1 or 2)
	int32_t era;                       // 0x680, the era shown's index
	uint32_t last_step;                // 0x684, timeGetTime of the fade's last step
	uint32_t opened;                   // 0x688, timeGetTime as it opened
	int32_t faded;                     // 0x68c, 1 once the fade ended, else 0
	float alpha;                       // 0x690, the era's picture's share, from 1 down
	embed<RadioList> choices;           // 0x694, whether to open the science advisor
	embed<Button> ok;                   // 0xd30
	embed<Button> close;                // 0x1404
};
static_assert(offsetof(EraSplashLayout, form) == 0);
static_assert(offsetof(EraSplashLayout, next_picture) == 0x574);
static_assert(offsetof(EraSplashLayout, picture) == 0x578);
static_assert(offsetof(EraSplashLayout, text) == 0x57c);
static_assert(offsetof(EraSplashLayout, era) == 0x680);
static_assert(offsetof(EraSplashLayout, alpha) == 0x690);
static_assert(offsetof(EraSplashLayout, choices) == 0x694);
static_assert(offsetof(EraSplashLayout, ok) == 0xd30);
static_assert(offsetof(EraSplashLayout, close) == 0x1404);

struct EraSplash : View<EraSplash, EraSplashLayout> {
	using View::View;
	CIV3_FIELDS(form, next_picture, picture, text, era, last_step, opened, faded, alpha, choices, ok, close)

	// Its surface part, its choices (a radio list: the science advisor, or
	// not), and its OK and close buttons.
	static constexpr uint32_t surface_at = 0x274, choices_at = 0x694, ok_at = 0xd30, close_at = 0x1404;
	// The milliseconds the era's picture shows before it fades, and between
	// the fade's steps.
	static constexpr uint32_t hold_ms = 2000, step_ms = 80;
};

CIV3_GLOBAL(the_era_splash, era_splash, EraSplash);

namespace ui {

// The splash of the era `era` (1 up), for the screen's player
// (0x00523080): the era's picture (Text\PediaIcons.txt's ERA_SPLASH_ of the
// era's Civilopedia entry) and the next era's, or the era's again, the
// script's TECH_NEW_ERA1 or 2 (a draw) with the player's title and era, the
// choices, the buttons; then the form runs.
void era_splash_show(rc::Cpu& c, EraSplash self, int32_t era);
// Its slots: the drawing (0x58), a key (0x8c: Escape closes it, Return
// takes the choice), a button (0xd4: OK takes the choice) and the timer
// (0x118: the fade's step), and the choices' callback, which takes one.
// Taking the science advisor (choice 0) sets the player's research to its
// era's free tech and opens the advisor; either way the pictures go and
// the splash closes.
void era_splash_draw(rc::Cpu& c, EraSplash self);
uint32_t era_splash_key(rc::Cpu& c, EraSplash self, int32_t character, int32_t key);
void era_splash_command(rc::Cpu& c, EraSplash self, int32_t id);
uint32_t era_splash_tick(rc::Cpu& c, EraSplash self);
void era_splash_answer(rc::Cpu& c, int32_t choice);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::era_splash_show, era_splash_show);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_draw, era_splash_draw);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_key, era_splash_key);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_command, era_splash_command);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_tick, era_splash_tick);
CIV3_NATIVE(cdecl, civ3::ui::era_splash_answer, era_splash_answer);
