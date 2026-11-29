// Spaceship screen (F10): ten ship parts plus a hotspot surface at +0x574 (part index, or 0xfc..0xfe for buttons).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 { struct MpObject; }

namespace civ3::ui {

struct SpaceshipLayout {
	embed<Form> form;
	embed<Surface> hot_spots;
	gaddr<DrawingFont> font, underlined_font;
	embed<Sprite> background, parts[17], bar;
	embed<Sprite> launch_sprites[3], launched_sprites[3], info_sprites[3];
	uint32_t tick, started[10];
	int32_t state[10];
	float alpha[10];
	uint32_t color[10], kept_key;
	int32_t hover;
	uint32_t built;
	int32_t building[10], city[10], slot[10];
	float progress[10];
	uint8_t loaded, closing, animating, locked;
};
// Original SpaceshipLayout.hot_spots = 0x574.
// Original SpaceshipLayout.font = 0x82c.
// Original SpaceshipLayout.underlined_font = 0x830.
// Original SpaceshipLayout.background = 0x834.
// Original SpaceshipLayout.parts = 0x860.
// Original SpaceshipLayout.bar = 0xb4c.
// Original SpaceshipLayout.launch_sprites = 0xb78.
// Original SpaceshipLayout.launched_sprites = 0xbfc.
// Original SpaceshipLayout.info_sprites = 0xc80.
// Original SpaceshipLayout.tick = 0xd04.
// Original SpaceshipLayout.started = 0xd08.
// Original SpaceshipLayout.state = 0xd30.
// Original SpaceshipLayout.alpha = 0xd58.
// Original SpaceshipLayout.color = 0xd80.
// Original SpaceshipLayout.kept_key = 0xda8.
// Original SpaceshipLayout.hover = 0xdac.
// Original SpaceshipLayout.built = 0xdb0.
// Original SpaceshipLayout.building = 0xdb4.
// Original SpaceshipLayout.city = 0xddc.
// Original SpaceshipLayout.slot = 0xe04.
// Original SpaceshipLayout.progress = 0xe2c.
// Original SpaceshipLayout.loaded = 0xe54.
// Original SpaceshipLayout.closing = 0xe55.
// Original SpaceshipLayout.animating = 0xe56.
// Original SpaceshipLayout.locked = 0xe57.
struct Spaceship : View<Spaceship, SpaceshipLayout> {
	using View::View;
	CIV3_FIELDS(form, hot_spots, font, underlined_font, background, parts, bar, launch_sprites, launched_sprites,
	            info_sprites, tick, started, state, alpha, color, kept_key, hover, built, building, city, slot,
	            progress, loaded, closing, animating, locked)
};

void spaceship_screen_update(Form self, bool locked);
void spaceship_screen_close(Form self);
void spaceship_screen_fill(Form self);
// 0x005a3b20
void spaceship_screen_mark_hot_spots(Form self);
// 0x005a3470
void spaceship_screen_load(Form self);
void spaceship_screen_animate(Form self);
void spaceship_screen_draw(Form self);
void spaceship_screen_mouse_move(Form self, int32_t x, int32_t y);
int32_t spaceship_screen_key(Form self, uint32_t modifiers, int32_t key);
int32_t spaceship_screen_open_page(Form self, uint32_t modifiers, gaddr<const char> page);
int32_t spaceship_screen_show_entry(Form self, uint32_t modifiers, uint32_t entry);
void spaceship_screen_click(Form self, int32_t x, int32_t y);
void spaceship_screen_right_click(Form self, int32_t x, int32_t y);
void spaceship_screen_button(Form self, int32_t id);
void spaceship_screen_parts_popup(Form self);
Form spaceship_screen_construct(Form self);
void spaceship_screen_destruct(Form self);
Form spaceship_screen_delete(Form self, uint32_t flags);
Form spaceship_screen_part_delete(Surface surface, uint32_t flags);
void mp_send_spaceship_choice(MpObject self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice);

} // namespace civ3::ui

