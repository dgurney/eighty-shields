// Spaceship screen (F10): ten ship parts plus a hotspot surface at +0x574 (part index, or 0xfc..0xfe for buttons).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 { struct MpObject; }

namespace civ3::ui {

struct Spaceship : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t follow_number_link(uint32_t, int32_t) override;
	uint32_t follow_name_link(uint32_t, const char*) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void right_down(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	Surface hot_spots;
	DrawingFont *font, *underlined_font;
	Sprite background, parts[17], bar;
	Sprite launch_sprites[3], launched_sprites[3], info_sprites[3];
	uint32_t tick, started[10];
	int32_t state[10];
	Float<float> alpha[10];
	uint32_t color[10], kept_key;
	int32_t hover;
	uint32_t built;
	int32_t building[10], city[10], slot[10];
	Float<float> progress[10];
	uint8_t loaded, closing, animating, locked;
	CIV3_FIELDS(hot_spots, font, underlined_font, background, parts, bar, launch_sprites, launched_sprites,
	            info_sprites, tick, started, state, alpha, color, kept_key, hover, built, building, city, slot,
	            progress, loaded, closing, animating, locked)
};
// Original Spaceship.hot_spots = 0x574.
// Original Spaceship.font = 0x82c.
// Original Spaceship.underlined_font = 0x830.
// Original Spaceship.background = 0x834.
// Original Spaceship.parts = 0x860.
// Original Spaceship.bar = 0xb4c.
// Original Spaceship.launch_sprites = 0xb78.
// Original Spaceship.launched_sprites = 0xbfc.
// Original Spaceship.info_sprites = 0xc80.
// Original Spaceship.tick = 0xd04.
// Original Spaceship.started = 0xd08.
// Original Spaceship.state = 0xd30.
// Original Spaceship.alpha = 0xd58.
// Original Spaceship.color = 0xd80.
// Original Spaceship.kept_key = 0xda8.
// Original Spaceship.hover = 0xdac.
// Original Spaceship.built = 0xdb0.
// Original Spaceship.building = 0xdb4.
// Original Spaceship.city = 0xddc.
// Original Spaceship.slot = 0xe04.
// Original Spaceship.progress = 0xe2c.
// Original Spaceship.loaded = 0xe54.
// Original Spaceship.closing = 0xe55.
// Original Spaceship.animating = 0xe56.
// Original Spaceship.locked = 0xe57.

void spaceship_screen_update(Form* self, bool locked);
void spaceship_screen_close(Form* self);
void spaceship_screen_fill(Form* self);
// 0x005a3b20
void spaceship_screen_mark_hot_spots(Form* self);
// 0x005a3470
void spaceship_screen_load(Form* self);
void spaceship_screen_animate(Form* self);
void spaceship_screen_draw(Form* self);
void spaceship_screen_mouse_move(Form* self, int32_t x, int32_t y);
int32_t spaceship_screen_key(Form* self, uint32_t modifiers, int32_t key);
int32_t spaceship_screen_open_page(Form* self, uint32_t modifiers, const char* page);
int32_t spaceship_screen_show_entry(Form* self, uint32_t modifiers, uint32_t entry);
void spaceship_screen_click(Form* self, int32_t x, int32_t y);
void spaceship_screen_right_click(Form* self, int32_t x, int32_t y);
void spaceship_screen_button(Form* self, int32_t id);
void spaceship_screen_parts_popup(Form* self);
Form* spaceship_screen_construct(Form* self);
void spaceship_screen_destruct(Form* self);
Form* spaceship_screen_delete(Form* self, uint32_t flags);
Form* spaceship_screen_part_delete(Surface* surface, uint32_t flags);
void mp_send_spaceship_choice(MpObject* self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice);

} // namespace civ3::ui

