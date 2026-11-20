// The splash of a new era (civ3/include/civ3/ui/era_splash.h).

#include "platform/timer.h"
#include "civ3/ui/era_splash.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/controls.h"

#include <cstring>

CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_set_bounds);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_draw_direct);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(scenario_researcher_name);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(radio_list_reset);
CIV3_HAND_WRITTEN(choice_list_add);
CIV3_HAND_WRITTEN(list_part_select_id);
CIV3_HAND_WRITTEN(list_box_selected_id);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(advisors_open);
CIV3_RECOMPILED(mp_poll);
CIV3_RECOMPILED(_itoa);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

// The science advisor, which choice 0 opens.
constexpr uint32_t science_advisor = 5;
// The form's slots: close (8), the window's end (0x114), refresh (0x124)
// and run (0x110); a sprite's deleting destructor (0); the surface's
// drawing object's frame (0xd4), width (0xd8) and height (0xdc).
constexpr uint32_t close_slot = 0x8, end_slot = 0x114, refresh_slot = 0x124, run_slot = 0x110;
constexpr uint32_t frame_slot = 0xd4, width_slot = 0xd8, height_slot = 0xdc;
// The keys that close it and take the choice.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;
// The fade's step and its end, and the next picture's share's bounds.
constexpr double fade_step = 0.0625, fade_end = 0.0, share_most = 0.9375;

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}
void append(rc::Cpu& c, uint32_t to, uint32_t from) { copy_str(c, to + u32(static_cast<int32_t>(std::strlen(ptr(c, to)))), from); }

// The list part of the choices' radio list, through its virtual base.
uint32_t part_of(rc::Cpu& c, uint32_t list, uint32_t index) { return list + rc::rd32(c.mem, rc::rd32(c.mem, list) + index); }

// A sprite of the heap deleted (its slot 0, with 1) and its place cleared.
void delete_sprite(rc::Cpu& c, uint32_t depth, uint32_t at) {
	if (const uint32_t sprite = rc::rd32(c.mem, at)) {
		virtual_at(c, depth, sprite, 0, {1});
		rc::wr32(c.mem, at, 0);
	}
}

// The choice taken: the science advisor (choice 0) sets the screen
// player's research to its era's free tech and opens the advisor; the
// global splash's pictures go and it closes.
void take(rc::Cpu& c, uint32_t depth, bool advisor) {
	if (advisor) {
		const Player p(c, globals::players + u32(Field<int32_t>(c.mem, globals::screen_player)) * uint32_t{sizeof(Player::Layout)});
		const int32_t tech = direct_at<players::era_free_tech>(c, depth, p, true);
		const Player again(c, globals::players + u32(Field<int32_t>(c.mem, globals::screen_player)) * uint32_t{sizeof(Player::Layout)});
		direct_at<players::set_research>(c, depth, again, tech);
		method_at(c, depth, civ3_advisors_open, globals::advisors, {science_advisor});
	}
	const EraSplash g(c, globals::era_splash);
	delete_sprite(c, depth, g.next_picture().addr);
	delete_sprite(c, depth, g.picture().addr);
	virtual_at(c, depth, g.addr, close_slot);
	virtual_at(c, depth, g.addr, end_slot);
}
void take_and_clear(rc::Cpu& c, uint32_t depth, bool advisor) {
	take(c, depth, advisor);
	method_at(c, depth, civ3_form_reset, globals::era_splash);
}
bool advisor_chosen(rc::Cpu& c, uint32_t depth, EraSplash self) {
	const uint32_t list = self.addr + EraSplash::choices_at;
	return method_at(c, depth, civ3_list_box_selected_id, part_of(c, list, 8)) == 0;
}

// A picture read into the surface and copied into a new sprite, put at
// `at`; whether it was read.
bool picture(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t name, uint32_t at) {
	const uint32_t path = direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
	if (method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1})) return false;
	uint32_t sprite = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
	if (sprite) sprite = method_at(c, depth, civ3_sprite_construct, sprite);
	rc::wr32(c.mem, at, sprite);
	const uint32_t jgl = rc::rd32(c.mem, surface + 4);
	uint32_t w = 0, h = 0;
	if (jgl) {
		h = virtual_at(c, depth, jgl, height_slot);
		if (const uint32_t again = rc::rd32(c.mem, surface + 4)) w = virtual_at(c, depth, again, width_slot);
	}
	method_at(c, depth, civ3_sprite_copy_surface, rc::rd32(c.mem, at), {surface, 0, 0, w, h, 1, 1});
	return true;
}

} // namespace

void era_splash_show(rc::Cpu& c, EraSplash self, int32_t era) {
	constexpr uint32_t depth = 0x74c;
	const uint32_t entry = c.esp;
	const uint32_t reader = entry - 0x32c, surface = entry - 0x5e4, name = entry - 0x738, first_path = entry - 0x110,
	               number = entry - 0x634;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_surface_construct, surface);
	self.era() = era - 1;
	self.faded() = 0;
	self.alpha() = 1.0f;
	const int32_t sw = Field<int32_t>(c.mem, globals::screen_width), sh = Field<int32_t>(c.mem, globals::screen_height);
	method_at(c, depth, civ3_window_create, self.addr,
	          {u32((sw - 0x29e) / 2), u32((sh - 0x280) / 2), 0x29e, 0x280, 0, 0x1000020, globals::main_screen, 0, 0});
	const uint32_t frame = self.surface_jgl() ? virtual_at(c, depth, self.surface_jgl(), frame_slot) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, self.addr + EraSplash::surface_at, {frame, globals::popup_frame});
	method_at(c, depth, civ3_text_reader_init, reader, {0x820});

	const Scenario scenario(c, globals::scenario);
	const auto key_of = [&](int32_t k) {
		rc::wr8(c.mem, name, 0);
		copy_str(c, name, globals::str_era_splash_prefix);
		append(c, name, scenario.eras()[u32(k)].civilopedia_entry().addr);
	};
	const auto icons = [&] {
		return direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(globals::str_pedia_icons), true).addr;
	};
	key_of(era - 1);
	self.next_picture() = 0;
	self.picture() = 0;
	const uint32_t first = icons();
	if (method_at(c, depth, civ3_text_reader_open, reader, {first, name}) != 0) {
		call_at(c, depth, civ3_text_param_string, {0, icons(), none, none});
		call_at(c, depth, civ3_text_param_string, {1, name, none, none});
		call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
	} else {
		rc::wr8(c.mem, name, 0);
		copy_line(c, name, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
		copy_line(c, first_path, name, 0x104);
		picture(c, depth, surface, name, self.picture().addr);
		// The next era's picture, where its entry and its file read.
		const auto picture_read = [&](uint32_t path) {
			if (method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1}) != 0) return false;
			uint32_t sprite = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
			if (sprite) sprite = method_at(c, depth, civ3_sprite_construct, sprite);
			self.next_picture() = sprite;
			const uint32_t jgl = rc::rd32(c.mem, surface + 4);
			uint32_t w = 0, h = 0;
			if (jgl) {
				h = virtual_at(c, depth, jgl, height_slot);
				if (const uint32_t again = rc::rd32(c.mem, surface + 4)) w = virtual_at(c, depth, again, width_slot);
			}
			method_at(c, depth, civ3_sprite_copy_surface, self.next_picture(), {surface, 0, 0, w, h, 1, 1});
			return true;
		};
		bool next = false;
		if (era < scenario.era_count()) {
			key_of(era);
			if (method_at(c, depth, civ3_text_reader_open, reader, {icons(), name}) == 0) {
				rc::wr8(c.mem, name, 0);
				copy_line(c, name, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
				const uint32_t path =
				    direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(name), true).addr;
				next = picture_read(path);
			}
		}
		if (!next) {
			// The era's picture again, as the next one.
			rc::wr8(c.mem, name, 0);
			copy_line(c, name, first_path, 0x104);
			picture(c, depth, surface, name, self.next_picture().addr);
		}
	}

	// The text: the screen player's title and era, the script's
	// TECH_NEW_ERA1 or 2.
	const int32_t s = Field<int32_t>(c.mem, globals::screen_player);
	const Player p(c, globals::players + u32(s) * uint32_t{sizeof(Player::Layout)});
	const int32_t gov = Field<int32_t>(c.mem, globals::players_government + u32(s) * uint32_t{sizeof(Player::Layout)});
	const int32_t gender = direct_at<players::leader_gender>(c, depth + 8, p);
	call_at(c, depth, civ3_text_param_string,
	        {0, direct_at<biq::government::leader_title>(c, depth + 8, globals::leader_titles, gov, gender).addr, none, none});
	const int32_t own_era = Field<int32_t>(c.mem, globals::players + u32(Field<int32_t>(c.mem, globals::screen_player)) *
	                                                                    uint32_t{sizeof(Player::Layout)} +
	                                              uint32_t{offsetof(Player::Layout, era)});
	call_at(c, depth, civ3_text_param_string, {1, method_at(c, depth + 8, civ3_scenario_researcher_name, globals::scenario, {u32(own_era)}), none, none});
	rc::wr8(c.mem, globals::temp_str, 0);
	copy_str(c, globals::temp_str, globals::str_tech_new_era);
	const int32_t r = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 2;
	call_at(c, depth, civ3__itoa, {u32((r & 0xffff) + 1), number, 10});
	append(c, globals::temp_str, number);
	const uint32_t script =
	    direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(rc::rd32(c.mem, globals::script_file)), true).addr;
	if (method_at(c, depth, civ3_text_reader_open, reader, {script, globals::temp_str}) == 0) {
		rc::wr8(c.mem, name, 0);
		copy_line(c, name, method_at(c, depth, civ3_text_reader_read_line, reader), 0x104);
		rc::wr8(c.mem, globals::temp_str, 0);
	}
	call_at(c, depth, civ3_process_text_snippet, {name, globals::temp_str});
	rc::wr8(c.mem, self.text().addr, 0);
	copy_str(c, self.text().addr, globals::temp_str);

	// The choices: the science advisor's label and the other's.
	const uint32_t list = self.addr + EraSplash::choices_at;
	method_at(c, depth, civ3_radio_list_reset, list);
	method_at(c, depth, civ3_window_set_bounds, part_of(c, list, 8), {0xf, 0x22b, 0x118, 0x50, 0});
	const auto label = [&](uint32_t at) {
		rc::wr8(c.mem, globals::temp_str, 0);
		const uint32_t text = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                                {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + at)});
		copy_str(c, globals::temp_str, text);
	};
	label(0x2c0);
	method_at(c, depth, civ3_choice_list_add, part_of(c, list, 8), {globals::temp_str, 0});
	label(0x2bc);
	method_at(c, depth, civ3_choice_list_add, part_of(c, list, 8), {globals::temp_str, 1});
	rc::wr32(c.mem, list + 4, globals::radio_button_sprites);
	rc::wr32(c.mem, list + 8, globals::radio_button_sprites + 0x58);
	rc::wr32(c.mem, list + 0xc, globals::radio_button_sprites + 0x2c);
	method_at(c, depth, civ3_list_part_select_id, part_of(c, list, 8), {1});
	self.on_choice() = entries::era_splash_answer;
	virtual_at(c, depth, part_of(c, list, 8), 4, {self.addr, 0xf, 0x22b, 0x20});
	virtual_at(c, depth, part_of(c, list, 4), 8);

	// The buttons, OK (0) and close (1), with their sprites.
	const auto button = [&](uint32_t at, uint32_t id, uint32_t x, uint32_t sprites) {
		const uint32_t b = self.addr + at;
		method_at(c, depth, civ3_button_create, b,
		          {0, id, x, 0x262, rc::rd32(c.mem, sprites + 0x18), rc::rd32(c.mem, sprites + 0x1c), self.addr, 0});
		rc::wr32(c.mem, b + 0x654, sprites);
		rc::wr32(c.mem, b + 0x658, sprites + 0x2c);
		rc::wr32(c.mem, b + 0x65c, sprites + 0x58);
		virtual_at(c, depth, b, 8);
	};
	button(EraSplash::ok_at, 0, 0x26c, globals::ok_button_sprites);
	button(EraSplash::close_at, 1, 0x285, globals::close_button_sprites);

	self.last_step() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.opened() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	call_at(c, depth, civ3_play_sound_effect, {0x28});
	method_at(c, depth, civ3_window_open, self.addr, {0});
	virtual_at(c, depth, self.addr + EraSplash::ok_at, 4, {0});
	virtual_at(c, depth, self.addr + EraSplash::close_at, 4, {0});
	virtual_at(c, depth, part_of(c, list, 4), 4, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self.addr, run_slot, {0, 0, 0});
	method_at(c, depth, civ3_surface_destruct, surface);
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

void era_splash_draw(rc::Cpu& c, EraSplash self) {
	constexpr uint32_t depth = 8;
	const uint32_t surface = self.addr + EraSplash::surface_at;
	const uint32_t frame = self.surface_jgl() ? virtual_at(c, depth, self.surface_jgl(), frame_slot) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, surface, {frame, globals::popup_frame});
	if (self.picture() && civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.opened() < EraSplash::hold_ms)
		method_at(c, depth, civ3_sprite_draw_direct, self.picture(), {surface, 0xf, 0xf, 0});
	if (self.faded() != 1 && self.picture() && self.next_picture()) {
		method_at(c, depth, civ3_sprite_draw, self.picture(), {surface, 0xf, 0xf, 0});
		// The next picture's share, 1 less the era's, held to its bounds, in
		// the original's x87 order.
		double share = rc::fop(c, 1.0, static_cast<double>(self.alpha().get()), '-');
		rc::fcom(c, share_most, share);
		if (!(share_most < share)) {
			rc::fcom(c, share, fade_end);
			if (share <= fade_end || std::isnan(share)) share = fade_end;
			else rc::fcom(c, share_most, share);
		} else {
			rc::fcom(c, share_most, share);
			share = share_most;
		}
		const float tint = static_cast<float>(share);
		method_at(c, depth, civ3_sprite_draw_tinted, self.next_picture(), {surface, 0xf, 0xf, std::bit_cast<uint32_t>(tint), 0, 0});
	} else if (self.next_picture()) {
		method_at(c, depth, civ3_sprite_draw_direct, self.next_picture(), {surface, 0xf, 0xf, 0});
	}
	const uint32_t font = call_at(c, depth, civ3_font_get, {0x10, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {self.text().addr, 0xf, 0x1fe, 0x280});
}

uint32_t era_splash_key(rc::Cpu& c, EraSplash self, int32_t, int32_t key) {
	constexpr uint32_t depth = 4;
	if (key == key_escape) {
		delete_sprite(c, depth, self.next_picture().addr);
		delete_sprite(c, depth, self.picture().addr);
		virtual_at(c, depth, self.addr, close_slot);
		virtual_at(c, depth, self.addr, end_slot);
		method_at(c, depth, civ3_form_reset, self.addr);
	} else if (key == key_return) {
		take_and_clear(c, depth, advisor_chosen(c, depth, self));
	}
	return 1;
}

void era_splash_command(rc::Cpu& c, EraSplash self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id == 1) method_at(c, depth, civ3_list_part_select_id, part_of(c, self.addr + EraSplash::choices_at, 8), {1});
	take_and_clear(c, depth, advisor_chosen(c, depth, self));
}

uint32_t era_splash_tick(rc::Cpu& c, EraSplash self) {
	constexpr uint32_t depth = 8;
	method_at(c, depth, civ3_mp_poll, self.addr);
	if (civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.opened() <= EraSplash::hold_ms || self.faded() == 1) return 1;
	if (civ3::platform_at<platform::timer::milliseconds>(c, depth) - self.last_step() <= EraSplash::step_ms) return 1;
	const double alpha = rc::fop(c, static_cast<double>(self.alpha().get()), fade_step, '-');
	self.alpha() = static_cast<float>(alpha);
	rc::fcom(c, alpha, fade_end);
	if (alpha == fade_end) {
		self.alpha() = 1.0f;
		self.faded() = self.faded() + 1;
	}
	virtual_at(c, depth, self.addr, refresh_slot);
	self.last_step() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	return 1;
}

void era_splash_answer(rc::Cpu& c, int32_t choice) {
	constexpr uint32_t depth = 0;
	take(c, depth, choice == 0);
	// The original's tail jump, from its entry esp.
	method_at(c, 0, civ3_form_reset, globals::era_splash);
}

} // namespace civ3::ui

CIV3_ADAPTER(era_splash_show, civ3::ui::era_splash_show);
CIV3_ADAPTER(era_splash_draw, civ3::ui::era_splash_draw);
CIV3_ADAPTER(era_splash_key, civ3::ui::era_splash_key);
CIV3_ADAPTER(era_splash_command, civ3::ui::era_splash_command);
CIV3_ADAPTER(era_splash_tick, civ3::ui::era_splash_tick);
CIV3_ADAPTER(era_splash_answer, civ3::ui::era_splash_answer);

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(radio_list_construct);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(era_splash_destruct);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(form_destruct);

// The splash's constructor: its form, its choices and its two buttons, the
// vtables of its window and surface, and no pictures.
CIV3_THISCALL(era_splash_construct, 0) {
	const civ3::EraSplash self(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, self.addr);
	civ3::call_method(c, civ3_radio_list_construct, self.addr + civ3::EraSplash::choices_at, {1});
	civ3::direct<civ3::ui::button_construct>(c, civ3::Button(c, self.addr + civ3::EraSplash::ok_at));
	civ3::direct<civ3::ui::button_construct>(c, civ3::Button(c, self.addr + civ3::EraSplash::close_at));
	self.vtable() = civ3::globals::era_splash_vtable;
	self.surface_vtable() = civ3::globals::era_splash_part_vtable;
	self.picture() = 0;
	self.next_picture() = 0;
	return self.addr;
}
// Its destructor (0x00522f50): its vtables, its buttons (their destructors
// inlined, the last first), then its choices' (the radio list's own, its
// list part's and its form's) and its form.
CIV3_THISCALL(era_splash_destruct, 0) {
	const civ3::EraSplash self(c, c.ecx);
	self.vtable() = civ3::globals::era_splash_vtable;
	self.surface_vtable() = civ3::globals::era_splash_part_vtable;
	for (const uint32_t at : {civ3::EraSplash::close_at, civ3::EraSplash::ok_at})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, civ3::Button(c, self.addr + at));
	const uint32_t choices = self.addr + civ3::EraSplash::choices_at;
	civ3::ui::radio_list_destruct(c, civ3::Form(c, choices + civ3::RadioList::form_at));
	civ3::call_method(c, civ3_list_part_destruct, choices + civ3::RadioList::base_at);
	civ3::call_method(c, civ3_form_destruct, choices + civ3::RadioList::form_at);
	return civ3::call_method(c, civ3_form_destruct, self.addr);
}
// Its scalar deleting destructor, slot 0 of its vtable, and the same from
// its surface's (slot 0xc), which `this` 0x274 into the form is.
CIV3_THISCALL(era_splash_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_era_splash_destruct, self);
	if (A(0) & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
CIV3_THISCALL(era_splash_delete_from_surface, 1) {
	return civ3::call_method(c, civ3_era_splash_delete, c.ecx - civ3::EraSplash::surface_at, {A(0)});
}
