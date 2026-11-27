// Spaceship screen (F10): ten ship parts plus a hotspot surface at +0x574 (part index, or 0xfc..0xfe for buttons).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 { struct MpObject; }

namespace civ3::ui {

Form the_spaceship_screen();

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

