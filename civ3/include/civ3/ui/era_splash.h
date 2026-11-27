#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/radio_list.h"

// New-era splash screen fading between era illustrations.
namespace civ3 {

struct EraSplashLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x000
	gaddr<Sprite> next_picture;        // 0x574
	gaddr<Sprite> picture;             // 0x578
	char text[0x104];                  // 0x57c
	int32_t era;                       // 0x680
	uint32_t last_step;                // 0x684, timeGetTime of last fade step
	uint32_t opened;                   // 0x688, timeGetTime on open
	int32_t faded;                     // 0x68c
	float alpha;                       // 0x690
	embed<RadioList> choices;          // 0x694
	embed<Button> ok;                  // 0xd30
	embed<Button> close;               // 0x1404
};
struct EraSplash : View<EraSplash, EraSplashLayout> {
	using View::View;
	CIV3_FIELDS(form, next_picture, picture, text, era, last_step, opened, faded, alpha, choices, ok, close)

	static constexpr uint32_t surface_at = offsetof(FormLayout, surface), choices_at = offsetof(Layout, choices), ok_at = offsetof(Layout, ok), close_at = offsetof(Layout, close);
	static constexpr uint32_t hold_ms = 2000, step_ms = 80;
};

CIV3_GLOBAL(the_era_splash, era_splash, EraSplash);

namespace ui {

// 0x00523080: show splash for era (1-based).
void era_splash_show(EraSplash self, int32_t era);
void era_splash_draw(EraSplash self);
uint32_t era_splash_key(EraSplash self, int32_t character, int32_t key);
void era_splash_command(EraSplash self, int32_t id);
uint32_t era_splash_tick(EraSplash self);
void era_splash_answer(int32_t choice);

} // namespace ui

} // namespace civ3

namespace civ3::ui {

civ3::EraSplash era_splash_construct(civ3::EraSplash self);
uint32_t era_splash_destruct(civ3::EraSplash self);

EraSplash era_splash_delete(EraSplash self, uint32_t flags);
EraSplash era_splash_delete_from_surface(Surface surface, uint32_t flags);

} // namespace civ3::ui
