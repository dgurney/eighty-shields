// Base class for advisor screens, including the fading advisor word box.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"

namespace civ3 {

struct Advisor : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	void menu_to_screen(int32_t*, int32_t*) override;
	void advisor_screen_made() override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void delete_owned(uint32_t) override;
	virtual void free_art();
	virtual int32_t kind();
	virtual uint8_t may_close();
	virtual uint8_t show_self();
	virtual void load_art();

	uint32_t faded_at;                 // 0x574, timestamp of last fade step
	int32_t fade;                      // 0x578, text brightness (steps of 0x33, up to 0xff)
	uint8_t fading;                    // 0x57c, set 5s after speaking
	uint8_t pad0[0x580 - 0x57d];
	Sprite sprite;              // 0x580
	uint32_t said_at;                  // 0x5ac, timestamp of last spoken line
	uint32_t unknown_5b0;              // 0x5b0
	int32_t mouse_away;                // 0x5b4, 0 over word box, -1 after leaving
	CIV3_FIELDS(faded_at, fade, fading, sprite, said_at, unknown_5b0, mouse_away)

	// Vtable slot returning the advisor index (6 for none).
	static constexpr uint32_t kind_slot = 0x170;
};

namespace ui {

char* advisor_word(AdvisorWords* self, int32_t advisor);
void advisor_click(Advisor* self, int32_t x, int32_t y);
void advisor_mouse_move(Advisor* self, int32_t x, int32_t y);
void advisor_draw(Advisor* self);
int32_t advisor_poll(Advisor* self);
int32_t advisor_poll_jump(Advisor* self);
bool advisor_shows_itself(Advisor* self);
void advisor_reset(Advisor* self);
void advisor_destruct(Advisor* self);
Advisor* advisor_delete(Advisor* self, uint32_t flags);
Advisor* advisor_surface_delete(Surface* surface, uint32_t flags);

bool advisor_may_close(uint32_t self);
bool slot_answers_yes(uint32_t self);
bool slot_answers_no(uint32_t self);
int32_t screen_no_advisor(uint32_t self);

} // namespace ui
} // namespace civ3

