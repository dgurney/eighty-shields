// Base class for advisor screens, including the fading advisor word box.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct AdvisorLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x000
	uint32_t faded_at;                 // 0x574, timestamp of last fade step
	int32_t fade;                      // 0x578, text brightness (steps of 0x33, up to 0xff)
	uint8_t fading;                    // 0x57c, set 5s after speaking
	uint8_t pad0[0x580 - 0x57d];
	embed<Sprite> sprite;              // 0x580
	uint32_t said_at;                  // 0x5ac, timestamp of last spoken line
	uint32_t unknown_5b0;              // 0x5b0
	int32_t mouse_away;                // 0x5b4, 0 over word box, -1 after leaving
};
struct Advisor : View<Advisor, AdvisorLayout> {
	using View::View;
	CIV3_VIRTUAL(free_art, 0x180, void())
	CIV3_FIELDS(form, faded_at, fade, fading, sprite, said_at, unknown_5b0, mouse_away)

	// Vtable slot returning the advisor index (6 for none).
	static constexpr uint32_t kind_slot = 0x170;
	CIV3_VIRTUAL(kind, kind_slot, int32_t())
	CIV3_VIRTUAL(may_close, 0x178, uint8_t())
	CIV3_VIRTUAL(show_self, 0x17c, uint8_t())
	CIV3_VIRTUAL(poll_screen, 0x118, void())
	CIV3_VIRTUAL(load_art, 0x188, void())
	CIV3_VIRTUAL(pass_event, 0x64, void(uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(left_down, 0x74, void(int32_t, int32_t))
	CIV3_VIRTUAL(right_up, 0x80, void(int32_t, int32_t))
};

namespace ui {

gaddr<char> advisor_word(AdvisorWords self, int32_t advisor);
void advisor_click(Advisor self, int32_t x, int32_t y);
void advisor_mouse_move(Advisor self, int32_t x, int32_t y);
void advisor_draw(Advisor self);
int32_t advisor_poll(Advisor self);
int32_t advisor_poll_jump(Advisor self);
bool advisor_shows_itself(Advisor self);
void advisor_reset(Advisor self);
void advisor_destruct(Advisor self);
Advisor advisor_delete(Advisor self, uint32_t flags);
Advisor advisor_surface_delete(Surface surface, uint32_t flags);

bool advisor_may_close(uint32_t self);
bool slot_answers_yes(uint32_t self);
bool slot_answers_no(uint32_t self);
int32_t screen_no_advisor(uint32_t self);

} // namespace ui
} // namespace civ3

