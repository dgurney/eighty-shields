#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/radio_list.h"

// New-era splash screen fading between era illustrations.
namespace civ3 {

struct EraSplash : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;

	Sprite* next_picture;        // 0x574
	Sprite* picture;             // 0x578
	FixedString<0x104> text;           // 0x57c
	int32_t era;                       // 0x680
	uint32_t last_step;                // 0x684, timeGetTime of last fade step
	uint32_t opened;                   // 0x688, timeGetTime on open
	int32_t faded;                     // 0x68c
	Float<float> alpha;                // 0x690
	RadioList choices;          // 0x694
	Button ok;                  // 0xd30
	Button close_button;        // 0x1404
	CIV3_FIELDS(next_picture, picture, text, era, last_step, opened, faded, alpha, choices, ok, close_button)

	static const uint32_t choices_at, ok_at, close_at;
	static constexpr uint32_t hold_ms = 2000, step_ms = 80;
};
inline constexpr uint32_t EraSplash::choices_at = offsetof(EraSplash, choices);
inline constexpr uint32_t EraSplash::ok_at = offsetof(EraSplash, ok);
inline constexpr uint32_t EraSplash::close_at = offsetof(EraSplash, close_button);

namespace ui {

// 0x00523080: show splash for era (1-based).
void era_splash_show(EraSplash* self, int32_t era);
void era_splash_draw(EraSplash* self);
uint32_t era_splash_key(EraSplash* self, int32_t character, int32_t key);
void era_splash_command(EraSplash* self, int32_t id);
uint32_t era_splash_tick(EraSplash* self);
void era_splash_answer(int32_t choice);

} // namespace ui

} // namespace civ3

namespace civ3::ui {

civ3::EraSplash* era_splash_construct(civ3::EraSplash* self);
uint32_t era_splash_destruct(civ3::EraSplash* self);

EraSplash* era_splash_delete(EraSplash* self, uint32_t flags);
EraSplash* era_splash_delete_from_surface(Surface* surface, uint32_t flags);

} // namespace civ3::ui
