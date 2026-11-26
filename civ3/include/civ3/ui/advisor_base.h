// The class every advisor's screen derives from: a form with the advisor's
// word box, whose words fade out and give way to the next.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"

namespace civ3 {

// The class's own members, after the form. `fading` is set five seconds
// after a word is said, and `fade` then rises to 0xff.
struct AdvisorLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x000
	uint32_t faded_at;                 // 0x574, the time of the fade's last step
	int32_t fade;                      // 0x578, the words' brightness, by steps of 0x33
	uint8_t fading;                    // 0x57c
	uint8_t pad0[0x580 - 0x57d];
	embed<Sprite> sprite;              // 0x580
	uint32_t said_at;                  // 0x5ac, the time of its last word
	uint32_t unknown_5b0;              // 0x5b0
	int32_t mouse_away;                // 0x5b4, 0 with the mouse on the word box, -1 once it left
};
static_assert(offsetof(AdvisorLayout, faded_at) == 0x574);
static_assert(offsetof(AdvisorLayout, fade) == 0x578);
static_assert(offsetof(AdvisorLayout, fading) == 0x57c);
static_assert(offsetof(AdvisorLayout, sprite) == 0x580);
static_assert(offsetof(AdvisorLayout, said_at) == 0x5ac);
static_assert(offsetof(AdvisorLayout, mouse_away) == 0x5b4);

struct Advisor : View<Advisor, AdvisorLayout> {
	using View::View;
	CIV3_VIRTUAL(free_art, 0x180, void())
	CIV3_FIELDS(form, faded_at, fade, fading, sprite, said_at, unknown_5b0, mouse_away)

	// The vtable's slot that gives the advisor it is (6 for none).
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

// An advisor's word (AdvisorWords::words), or none for 6.
gaddr<char> advisor_word(rc::Cpu& c, AdvisorWords self, int32_t advisor);

// A click (slot 0x74): on the word box, the advisor's next word at once.
void advisor_click(rc::Cpu& c, Advisor self, int32_t x, int32_t y);

// The mouse moved (slot 0x6c): the advisors' tabs told, and the sound of its
// coming onto the word box from outside.
void advisor_mouse_move(rc::Cpu& c, Advisor self, int32_t x, int32_t y);

// The word box drawn (slot 0x58): its sprite, the words at the fade's
// brightness, and "More".
void advisor_draw(rc::Cpu& c, Advisor self);

// A poll (slot 0x118): the network's, a step of the fade each 50 ms, the
// next word at its end, and the fade's start five seconds after a word.
int32_t advisor_poll(rc::Cpu& c, Advisor self);
// The same for the classes whose slot jumps to it.
int32_t advisor_poll_jump(rc::Cpu& c, Advisor self);

// Shown (slot 0x17c): its sound and word where it is an advisor. Whether it is.
bool advisor_shows_itself(rc::Cpu& c, Advisor self);

// Made anew (slot 0x184): the fade and the time of the word cleared.
void advisor_reset(rc::Cpu& c, Advisor self);

// The destructor: the word box's sprite's and the form's.
void advisor_destruct(rc::Cpu& c, Advisor self);
// The deleting destructor (slot 0), and its thunk for the form's surface.
Advisor advisor_delete(rc::Cpu& c, Advisor self, uint32_t flags);
Advisor advisor_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);

// Slots that only answer: the advisor's that it may close (0x178), another
// class's yes, and one that many classes share, no.
bool advisor_may_close(rc::Cpu& c, uint32_t self);
bool slot_answers_yes(rc::Cpu& c, uint32_t self);
bool slot_answers_no(rc::Cpu& c, uint32_t self);
// The advisor a screen that is none says it is (Advisor::kind_slot).
int32_t screen_no_advisor(rc::Cpu& c, uint32_t self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::advisor_word, advisor_word);
CIV3_NATIVE(thiscall, civ3::ui::advisor_click, advisor_click);
CIV3_NATIVE(thiscall, civ3::ui::advisor_mouse_move, advisor_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::advisor_draw, advisor_draw);
CIV3_NATIVE(thiscall, civ3::ui::advisor_poll, advisor_poll);
CIV3_NATIVE(thiscall, civ3::ui::advisor_poll_jump, advisor_poll_jump);
CIV3_NATIVE(thiscall, civ3::ui::advisor_shows_itself, advisor_shows_itself);
CIV3_NATIVE(thiscall, civ3::ui::advisor_reset, advisor_reset);
CIV3_NATIVE(thiscall, civ3::ui::advisor_destruct, advisor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::advisor_delete, advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::advisor_surface_delete, advisor_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::advisor_may_close, advisor_may_close);
CIV3_NATIVE(thiscall, civ3::ui::slot_answers_yes, slot_answers_yes);
CIV3_NATIVE(thiscall, civ3::ui::slot_answers_no, slot_answers_no);
CIV3_NATIVE(thiscall, civ3::ui::screen_no_advisor, screen_no_advisor);
