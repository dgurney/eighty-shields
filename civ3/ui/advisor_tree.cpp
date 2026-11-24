// The tech tree (civ3/include/civ3/ui/advisor_tree.h).

#include "platform/input.h"
#include "civ3/net/layer.h"
#include "platform/timer.h"
#include "civ3/crt/format.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_tree.h"

#include "civ3/engine/flc.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(advisor_advice);
CIV3_HAND_WRITTEN(advisors_can_close);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(sprite_draw_filtered);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(main_gui_job_icon);
CIV3_HAND_WRITTEN(improvement_art_load_icon);
CIV3_HAND_WRITTEN(civilopedia_entry_small_picture);
CIV3_HAND_WRITTEN(player_may_build_unit_type);
CIV3_HAND_WRITTEN(surface_draw_line);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(eh_vector_constructor_iterator);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(player_can_research);
CIV3_HAND_WRITTEN(player_has_tech);
CIV3_HAND_WRITTEN(player_unlock_technology);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(button_set_text);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(tech_tree_load_art);
CIV3_HAND_WRITTEN(mp_send_goals);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisor_say_key);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(color_from_rgb);
CIV3_HAND_WRITTEN(error_message);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_research_income);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_leader_title);
CIV3_HAND_WRITTEN(player_research_turns_text);
CIV3_HAND_WRITTEN(player_set_research);
CIV3_HAND_WRITTEN(scenario_researcher_name);
CIV3_HAND_WRITTEN(text_spread);

namespace civ3::ui {

namespace {

using F = TechTreeFields;
using R = TechRowFields;

uint32_t rd(rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
int32_t rdi(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A game's slots of the form that says which advisor it is, and its
// surface's jgl surface, whose slots give its sizes and colours.
constexpr uint32_t advisor_slot = 0x170, jgl_surface = Form::surface_at + 4;
constexpr uint32_t popup_text_slot = 0x170, width_slot = 0xd8, clear_colour_slot = 0xc0, refresh_slot = Window::refresh_slot;
// The global advisors' window's surface and two strings of its own: the
// leader's name and the country's, set when it opens [guess].
constexpr uint32_t advisors_surface = Form::surface_at;
constexpr uint32_t advisors_name = 0xaa8, advisors_country = 0xbac;

Player shown(rc::Cpu& c, uint32_t self) { return player(c, rd(c, self + F::player)); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; }

// The debug bit, which a network game ignores (and clears, where it asks
// again).
bool debugging(rc::Cpu& c) { return !multiplayer(c) && (the_game(c).debug_bits() & 4) == 4; }

// strcat.
void append(rc::Cpu& c, uint32_t to, const char* s) {
	uint32_t at = to;
	while (rc::rd8(c.mem, at)) ++at;
	civ3::guest_copy(c, at, s, std::strlen(s) + 1);
}
void append_guest(rc::Cpu& c, uint32_t to, uint32_t from) { append(c, to, civ3::ptr(c, from)); }

// strcpy.
void copy_string(rc::Cpu& c, uint32_t to, uint32_t from) {
	for (uint32_t k = 0;; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		rc::wr8(c.mem, to + k, b);
		if (!b) return;
	}
}

uint32_t length(rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); }

// _stricmp's in the C locale, which the game never leaves: whether they differ.
bool differ_ignoring_case(rc::Cpu& c, uint32_t a, uint32_t b) {
	const auto lower = [](uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; };
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = rc::rd8(c.mem, a + k), y = rc::rd8(c.mem, b + k);
		if (lower(x) != lower(y)) return true;
		if (!x) return false;
	}
}

// A picture's path, if it isn't the one read last into the buffer at `last`.
uint32_t changed_path(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t name, uint32_t last) {
	const uint32_t path = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {name, 1});
	if (!differ_ignoring_case(c, path, self + last)) return 0;
	copy_string(c, self + last, path);
	return path;
}

// The label of the era `era_at` bytes from the shown era's record's name: a
// label of the game's, a space and the name.
void label_button(rc::Cpu& c, uint32_t self, uint32_t button, int32_t era_at) {
	const uint32_t label = rd(c, rd(c, globals::text_labels) + 0x318);
	const uint32_t text = call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
	rc::wr8(c.mem, globals::temp_str, 0);
	append_guest(c, globals::temp_str, text);
	append(c, globals::temp_str, " ");
	append_guest(c, globals::temp_str, rd(c, globals::scenario_eras) + rd(c, self + F::era) * 0x10c + u32(era_at));
	call_method(c, civ3_button_set_text, self + button, {globals::temp_str});
	call_virtual(c, self + button, refresh_slot);
}

// The era buttons' labels: the previous era's, the next's.
void label_back(rc::Cpu& c, uint32_t self) { label_button(c, self, F::back, -0x108); }
void label_next(rc::Cpu& c, uint32_t self) { label_button(c, self, F::next, 0x110); }

// A player's leader's title, by government and gender.
void leader_title_param(rc::Cpu& c, uint32_t index, Player p) {
	const uint32_t gender = call_method(c, civ3_player_leader_gender, p.addr);
	const uint32_t title = call_method(c, civ3_government_leader_title, globals::leader_titles, {u32(p.government()), gender});
	call(c, civ3_text_param_string, {index, title, ~0u, ~0u});
}

// The popup's picture: the tech's icon, which it also keeps where it has no
// list [guess].
void popup_icon(rc::Cpu& c, uint32_t depth, uint32_t popup, uint32_t icon) {
	rc::wr32(c.mem, popup + 0x13d8, rd(c, popup + 0x1590) ? 0 : icon);
	method_at(c, depth, civ3_popup_picture_set, popup + 0x1508, {icon, 0, 0});
}

uint32_t tech_icon(rc::Cpu& c, uint32_t self, int32_t tech) { return rd(c, self + F::icons) + u32(tech) * 0x2c; }

// The goals emptied, and the rows' marks of them.
void clear_goals(rc::Cpu& c, uint32_t self) {
	const Ring ring(c, rd(c, self + F::ring));
	rc::wr32(c.mem, self + F::queued, 0);
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 1;
	const auto n = rdi(c, globals::scenario_tech_count);
	for (int32_t k = 0; k < n; ++k) rc::wr8(c.mem, rd(c, self + F::rows) + u32(k) * R::size + R::goal, 0);
}

// What its era's buttons need after the era changed.
void era_changed(rc::Cpu& c, uint32_t self) {
	call_method(c, civ3_tech_tree_sync_rows, self);
	call_method(c, civ3_window_refresh, globals::advisors);
}

void step_labels(rc::Cpu& c, uint32_t self) {
	if (rd(c, self + F::era)) label_back(c, self);
	if (rdi(c, self + F::era) < 3) label_next(c, self);
}

} // namespace

// The original's frame: the surface at 0x2c4 below its entry esp.
static constexpr uint32_t art_surface = 0x2c4;

void tech_tree_load_art(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x2dc;
	const uint32_t surface = c.esp - art_surface;
	const auto read = [&](uint32_t path) { method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2}); };
	const auto cut = [&](uint32_t sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t a) {
		method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, x, y, w, h, 1, a});
	};
	const auto done = [&] { method_at(c, depth, civ3_surface_release, surface); };
	method_at(c, depth, civ3_surface_construct, surface);
	if (const uint32_t path = changed_path(c, depth, self, globals::str_art_science_nav, 0xdc9)) {
		read(path);
		for (uint32_t k = 0; k < 3; ++k) cut(self + F::nav_sprites + k * 0x2c, 1, 1 + k * 0x22, 0x80, 0x21, 1);
		cut(self + F::back_arrow, 1, 0x67, 0x2c, 9, 1);
		cut(self + F::next_arrow, 0x2e, 0x67, 0x2c, 9, 1);
		done();
	}
	if (const uint32_t path = changed_path(c, depth, self, globals::str_art_tech_boxes, 0xecd)) {
		read(path);
		// Four eras, of four kinds of box, each in four states.
		for (uint32_t era = 0; era < 4; ++era) {
			const uint32_t y = 0x54 + era * 0x165;
			for (uint32_t kind = 0; kind < 4; ++kind) {
				const uint32_t at = self + 0x2ba4 + era * 0x2c + kind * 0xb0, x = 1 + kind * 0xbd;
				cut(at - 0x2c0, x, y - 0x53, 0xbd, 0x53, 1);
				cut(at, x, y, 0xbd, 0x53, 1);
				cut(at + 0x2c0, x, y + 0x53, 0xbd, 0x6b, 1);
				cut(at + 0x580, x, y + 0xbe, 0xbd, 0x53, 1);
			}
		}
		done();
	}
	if (const uint32_t path = changed_path(c, depth, self, globals::str_art_non_required, 0xfd1)) {
		read(path);
		cut(self + 0x288c, 1, 1, 0x1a, 0x1a, 0);
		done();
	}
	if (const uint32_t path = changed_path(c, depth, self, globals::str_art_non_required_shadow, 0x10d5)) {
		read(path);
		const uint32_t picture = rd(c, surface + 4);
		const uint32_t h = picture ? virtual_at(c, depth, picture, 0xdc) : 0;
		const uint32_t w = rd(c, surface + 4) ? virtual_at(c, depth, rd(c, surface + 4), width_slot) : 0;
		cut(self + 0x28b8, 1, 1, w - 1, h - 1, 0);
		done();
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

void tech_tree_build(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x2dc;
	const uint32_t surface = c.esp - art_surface;
	method_at(c, depth, civ3_surface_construct, surface);
	if (const uint32_t rows = rd(c, self + F::rows)) {
		call_at(c, depth, civ3_operator_delete, {rows});
		rc::wr32(c.mem, self + F::rows, 0);
	}
	const auto techs = [&] { return rdi(c, globals::scenario_tech_count); };
	if (const int32_t n = techs()) {
		const uint32_t rows = call_at(c, depth, civ3_operator_new, {u32(n) * R::size});
		if (rows) {
			for (int32_t k = 0; k < n; ++k) {
				const uint32_t row = rows + u32(k) * R::size;
				rc::wr8(c.mem, row + R::off_chart, 1);
				rc::wr8(c.mem, row + R::hovered, 0);
				rc::wr8(c.mem, row + R::goal, 0);
				rc::wr32(c.mem, row + R::units, 0);
				rc::wr32(c.mem, row + R::order, ~0u);
				rc::wr32(c.mem, row + R::player, ~0u);
				rc::wr32(c.mem, row + R::rows, 0);
				rc::wr32(c.mem, row + R::tech, ~0u);
			}
		}
		rc::wr32(c.mem, self + F::rows, rows);
	}
	method_at(c, depth, civ3_tech_tree_count_rows, self);
	if (const uint32_t icons = rd(c, self + F::icons)) {
		virtual_at(c, depth, icons, 0, {3});
		rc::wr32(c.mem, self + F::icons, 0);
	}
	if (const int32_t n = techs()) {
		const uint32_t block = call_at(c, depth, civ3_operator_new, {u32(n) * 0x2c + 4});
		uint32_t icons = 0;
		if (block) {
			rc::wr32(c.mem, block, u32(n));
			icons = block + 4;
			call_at(c, depth, civ3_eh_vector_constructor_iterator, {icons, 0x2c, u32(n), entries::sprite_construct, entries::sprite_destruct});
		}
		rc::wr32(c.mem, self + F::icons, icons);
	}
	if (rd(c, self + F::icons)) {
		// Each tech's icon, from the file its PediaIcons entry names.
		for (int32_t k = 0; k < techs(); ++k) {
			const uint32_t list = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {globals::str_pedia_icons, 1});
			const uint32_t entry = rd(c, globals::scenario_techs) + u32(k) * 0x74 + 0x24;
			if (!call_at(c, depth, civ3_text_open, {list, entry})) {
				const uint32_t line = call_at(c, depth, civ3_text_read_line);
				const uint32_t path = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {line, 1});
				method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
				method_at(c, depth, civ3_sprite_from_surface, rd(c, self + F::icons) + u32(k) * 0x2c, {surface, 0, 0, 0x20, 0x20, 1, 1});
			} else {
				const uint32_t file = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {globals::str_pedia_icons, 1});
				call_at(c, depth, civ3_text_param_string, {0, file, ~0u, ~0u});
				call_at(c, depth, civ3_text_param_string, {1, rd(c, globals::scenario_techs) + u32(k) * 0x74 + 0x24, ~0u, ~0u});
				call_at(c, depth, civ3_error_message, {globals::str_pedia_icons_missing_entry, 1});
			}
		}
		method_at(c, depth, civ3_surface_release, surface);
	}
	method_at(c, depth, civ3_tech_tree_load_art, self);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void tech_tree_read_labels(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x234;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	if (const uint32_t path = changed_path(c, depth, self, rd(c, globals::tech_labels_file), 0x11d9)) {
		method_at(c, depth, civ3_text_reader_init, reader, {0x104});
		method_at(c, depth, civ3_text_reader_open, reader, {path, globals::str_tech_button_labels});
		for (uint32_t k = 0; k < 4; ++k) {
			const uint32_t line = method_at(c, depth, civ3_text_reader_read_line, reader);
			call_at(c, depth, civ3_strncpy, {self + 0x5b9 + k * 0x104, line, 0x103});
			rc::wr8(c.mem, self + 0x6bc + k * 0x104, 0);
		}
		method_at(c, depth, civ3_text_reader_close, reader);
	}
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

void tech_tree_make_buttons(rc::Cpu& c, uint32_t self) {
	static constexpr struct { uint32_t x, y; } places[2] = {{0xe5, 0x2d8}, {0x2a0, 0x2d8}};
	const auto images = [&](uint32_t button, uint32_t a, uint32_t b, uint32_t d) {
		rc::wr32(c.mem, button + 0x654, a);
		rc::wr32(c.mem, button + 0x658, b);
		rc::wr32(c.mem, button + 0x65c, d);
	};
	for (uint32_t k = 0; k < 2; ++k) {
		const uint32_t button = self + F::back + k * 0x6d4, sizes = self + 0x27c8 + k * 0x2c;
		call_method(c, civ3_button_create, button,
		            {self + 0x5b9 + k * 0x208, k, places[k].x, places[k].y, rd(c, sizes), rd(c, sizes + 4), self, 0});
		images(button, self + F::nav_sprites, self + F::nav_sprites + 0x2c, self + F::nav_sprites + 0x58);
		call_method(c, civ3_surface_set_font, button + Form::surface_at, {rd(c, self + F::title_font), 0, 0, 0});
		call_virtual(c, button, refresh_slot);
		call_method(c, civ3_button_set_tooltip, button, {self + 0x6bd + k * 0x208});
		call_virtual(c, button, Window::close_slot);
	}
	const uint32_t close = self + F::close;
	call_method(c, civ3_button_create, close, {0, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self, 0});
	images(close, globals::advisor_close_sprites, globals::advisor_close_sprites + 0x2c, globals::advisor_close_sprites + 0x58);
	const uint32_t label = rd(c, rd(c, globals::text_labels) + 0x6f0);
	rc::wr8(c.mem, globals::temp_str, 0);
	append_guest(c, globals::temp_str, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
	call_method(c, civ3_button_set_tooltip, close, {globals::temp_str});
	call_virtual(c, close, Window::close_slot);
}

bool tech_tree_can_close(rc::Cpu& c, uint32_t self) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	call(c, civ3_tooltip_hide);
	const auto thief = [&] { return rdi(c, self + F::thief); };
	const auto ring = [&] { return Ring(c, rd(c, self + F::ring)); };
	const auto all_known = [&](Player p) { return p.tech_count() >= rdi(c, globals::scenario_tech_limit); };
	bool ask = false;
	if (!multiplayer(c)) {
		if (thief() != -1) {
			ask = !rc::rd8(c.mem, self + F::stole) && !all_known(player(c, u32(thief())));
		} else if (ring().count() == 0 && !all_known(shown(c, self))) {
			ask = call_method(c, civ3_player_research_income, shown(c, self).addr) != 0;
		}
	}
	if (ask) {
		const auto flags = [&] { return multiplayer(c) ? 0x4000u : 0u; };
		uint32_t key;
		if (thief() == -1) {
			const Player me = shown(c, self);
			leader_title_param(c, 0, me);
			const uint32_t era = call_method(c, civ3_scenario_researcher_name, globals::scenario, {u32(me.era())});
			call(c, civ3_text_param_string, {1, era, ~0u, ~0u});
			key = globals::str_tech_must_select_for_research;
		} else {
			leader_title_param(c, 0, player(c, u32(thief())));
			call(c, civ3_text_param_string, {1, rd(c, self + F::target_city) + 0x1e0, ~0u, ~0u});
			key = globals::str_tech_must_select_for_stealing;
		}
		call_method(c, civ3_popup_form_set_text, popup, {globals::script_path, key, ~0u, 0, flags(), 0});
		call_method(c, civ3_popup_show, popup, {0, 0});
		return false;
	}
	if (thief() != -1) {
		rc::wr32(c.mem, self + F::shown_player, ~0u);
		rc::wr32(c.mem, self + F::thief, ~0u);
		rc::wr32(c.mem, self + F::target_city, 0);
		return true;
	}
	// Goals it has come to know are dropped.
	for (int32_t k = 0; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (static_cast<uint8_t>(call_method(c, civ3_player_has_tech, shown(c, self).addr, {u32(tech)}))) {
			ring_remove_at(c, ring().addr, k);
			--k;
		}
	}
	if (ring().count() != 0) {
		const int32_t first = ring().items()[u32(ring().start() % 256)];
		if (first != shown(c, self).research())
			call_method(c, civ3_player_set_research, shown(c, self).addr, {u32(first)});
	}
	if (!ring().changed()) return true;
	if (multiplayer(c)) call_method(c, civ3_mp_send_goals, globals::mp_object, {rd(c, self + F::player)});
	ring().changed() = 0;
	return true;
}

bool tech_tree_show(rc::Cpu& c, uint32_t self) {
	rc::wr8(c.mem, self + F::stole, 0);
	const uint32_t wanted = rd(c, self + F::shown_player);
	rc::wr32(c.mem, self + F::player, wanted == ~0u ? rd(c, globals::screen_player) : wanted);
	call_method(c, civ3_tech_tree_count_rows, self);
	const Player me = shown(c, self);
	rc::wr32(c.mem, self + F::ring, me.research_goals().addr);
	me.research_goals().changed() = 0;
	rc::wr32(c.mem, self + F::era, u32(me.era()));
	tech_tree_read_labels(c, self);
	tech_tree_make_buttons(c, self);
	step_labels(c, self);
	call_method(c, civ3_tech_tree_sync_rows, self);
	if (static_cast<int32_t>(call_virtual(c, self, advisor_slot)) != 6) {
		call(c, civ3_play_sound_effect, {0x15});
		rc::wr32(c.mem, self + F::opened_at, platform::timer::milliseconds(c));
		rc::wr8(c.mem, self + F::quiet, 0);
		call_method(c, civ3_advisor_advice, globals::advisor_words, {call_virtual(c, self, advisor_slot)});
	}
	return static_cast<int32_t>(call_virtual(c, self, advisor_slot)) != 6;
}

void tech_tree_paint(rc::Cpu& c, uint32_t self) {
	// The rectangles and the two texts, where the original's frame has them.
	constexpr uint32_t depth = 0x24c;
	const uint32_t frame = c.esp, text = frame - 0x208, entry = frame - 0x104, line = frame - 0x218, heading = frame - 0x228;
	const uint32_t surface = self + Form::surface_at;
	const auto rect = [&](uint32_t at, uint32_t top, uint32_t bottom) {
		rc::wr32(c.mem, at, 0xf7);
		rc::wr32(c.mem, at + 4, top);
		rc::wr32(c.mem, at + 8, 0x309);
		rc::wr32(c.mem, at + 0xc, bottom);
	};
	const auto font = [&](uint32_t at) {
		method_at(c, depth, civ3_surface_set_font, surface, {rd(c, self + at), 0, 0, 0});
		method_at(c, depth, civ3_surface_set_style0, surface, {rd(c, self + F::text_colour), ~0u, 2, 2});
	};
	const uint32_t jgl = rd(c, self + jgl_surface);
	method_at(c, depth, civ3_form_clear, self, {jgl ? virtual_at(c, depth, jgl, clear_colour_slot) : 0xff});
	for (int32_t k = 0; k < rdi(c, globals::scenario_tech_count); ++k)
		if (!rc::rd8(c.mem, rd(c, self + F::rows) + u32(k) * R::size + R::off_chart))
			method_at(c, depth, civ3_tech_tree_draw_box, self, {u32(k)});
	font(F::heading_font);
	// The heading, its two names in the language's order, upper case and
	// spread out.
	rc::wr8(c.mem, text, 0);
	const uint32_t name = globals::advisors + advisors_name, country = globals::advisors + advisors_country;
	if (rd(c, globals::language) == 4) {
		append(c, text, " ");
		append_guest(c, text, country);
		append(c, text, ":  ");
		append_guest(c, text, name);
	} else {
		append_guest(c, text, name);
		append(c, text, " ");
		append_guest(c, text, country);
	}
	for (uint32_t at = text; const uint8_t ch = rc::rd8(c.mem, at); ++at)
		if (ch >= 'a' && ch <= 'z') rc::wr8(c.mem, at, static_cast<uint8_t>(ch - 0x20));
	call_at(c, depth, civ3_text_spread, {text, 0x104, 0x20, 2});
	rect(heading, 0x15, 0x2f);
	const uint32_t background = globals::advisors + advisors_surface;
	const uint32_t back = rd(c, background + 4);
	const uint32_t back_width = back ? virtual_at(c, depth, back, width_slot) : 0;
	method_at(c, depth, civ3_surface_copy_same_area, background, {surface, 0, 0x15, back_width, 0x1a});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {text, heading, length(c, text)});
	// With the debug bit, the players in the game, eight to a line.
	if (debugging(c)) {
		int32_t p = 1;
		uint32_t top = 0x33;
		do {
			rect(line, top, top + 0x1a);
			rc::wr8(c.mem, text, 0);
			append(c, text, "Players:");
			int32_t listed = 0;
			for (; p < 32; ++p) {
				const Player other = player(c, u32(p));
				if (!(the_game(c).player_bits() & (1u << (other.id() & 31)))) continue;
				if (++listed > 8) break;
				const uint32_t civ = rd(c, globals::scenario_civilizations) + u32(other.race()) * sizeof(biq::Civilization::Layout);
				const uint32_t noun = virtual_at(c, depth, civ, 0x18);
				civ3::crt::format(c, entry, globals::str_tech_debug_player, static_cast<int32_t>(u32(p)), civ3::crt::string_arg(c, noun));
				append_guest(c, text, entry);
			}
			font(F::title_font);
			method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {text, line, length(c, text)});
			top += 0x1e;
		} while (p < 32);
	}
	// The era's name, centred on its background.
	font(F::era_font);
	const uint32_t era_name = rd(c, globals::scenario_eras) + rd(c, self + F::era) * 0x10c + 4;
	const uint32_t mine = rd(c, self + jgl_surface);
	const int32_t width = mine ? static_cast<int32_t>(virtual_at(c, depth, mine, width_slot)) : 0;
	const uint32_t height = method_at(c, depth, civ3_surface_baseline_height, surface);
	const uint32_t text_width = method_at(c, depth, civ3_surface_text_width, surface, {era_name});
	const auto half = (width - static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {era_name}))) / 2;
	method_at(c, depth, civ3_surface_copy_same_area, background, {surface, u32(half), 0x2d8, text_width, height * 2});
	method_at(c, depth, civ3_surface_draw_text_centered, surface, {era_name, 0, 0x2d8, 0x400, length(c, era_name)});
	const auto show = [&](uint32_t button, bool on) {
		if (on)
			virtual_at(c, depth, button, Window::open_slot, {0});
		else
			virtual_at(c, depth, button, Window::close_slot);
	};
	show(self + F::next, rdi(c, self + F::era) < 3);
	show(self + F::back, rdi(c, self + F::era) > 0);
	show(self + F::close, true);
	if (method_at(c, depth, civ3_window_shown, self + F::back)) {
		const uint32_t x = 0xe5 - rd(c, self + 0x284c);
		method_at(c, depth, civ3_sprite_draw, self + F::back_arrow, {surface, x, 0x2e4, 0});
	}
	if (method_at(c, depth, civ3_window_shown, self + F::next))
		method_at(c, depth, civ3_sprite_draw, self + F::next_arrow, {surface, rd(c, self + 0x27c8) + 0x2a0, 0x2e4, 0});
	method_at(c, depth, civ3_advisor_draw, self);
}

int32_t tech_tree_key(rc::Cpu& c, uint32_t self, int32_t character, int32_t key) {
	const auto refresh = [&] {
		era_changed(c, self);
		return 1;
	};
	if (debugging(c) && (character == '+' || character == '=')) {
		if (rd(c, self + F::thief) != ~0u) return 1;
		clear_goals(c, self);
		const Player me = shown(c, self);
		call_method(c, civ3_player_set_research, me.addr, {~0u});
		for (int32_t k = 0; k < rdi(c, globals::scenario_tech_count); ++k) {
			if (rc::rd8(c.mem, rd(c, self + F::rows) + u32(k) * R::size + R::off_chart)) continue;
			if (static_cast<uint8_t>(call_method(c, civ3_player_has_tech, me.addr, {u32(k)}))) continue;
			call_method(c, civ3_player_unlock_technology, me.addr, {u32(k), 0, 1, 1});
		}
		return refresh();
	}
	switch (key) {
	case 0x25: // VK_LEFT
	case 100:  // VK_NUMPAD4
		if (!call_method(c, civ3_window_shown, self + F::back)) return 1;
		if (!rd(c, self + F::era)) return 1;
		break;
	case 0x27: // VK_RIGHT
	case 0x66: // VK_NUMPAD6
		if (!call_method(c, civ3_window_shown, self + F::next)) return 1;
		if (rd(c, self + F::era) == rd(c, globals::scenario_era_count)) return 1;
		break;
	default:
		return 0;
	}
	rc::wr32(c.mem, self + F::era, rd(c, self + F::era) + (key == 0x25 || key == 100 ? ~0u : 1u));
	step_labels(c, self);
	return refresh();
}

void tech_tree_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The theft's confirmation, on the stack where the original's frame has it.
	constexpr uint32_t depth = 0x26d0;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	method_at(c, depth, civ3_advisor_click, self, {u32(x), u32(y)});
	const auto hit = static_cast<int32_t>(method_at(c, depth, civ3_tech_tree_hit, self, {u32(x), u32(y)}));
	if (hit == -1) return;
	call_at(c, depth, civ3_tooltip_hide);
	call_at(c, depth, civ3_play_sound_effect, {0x1e});
	const uint32_t tech = u32(hit);
	const auto thief_at = [&] { return rd(c, self + F::thief); };
	const auto has = [&] { return static_cast<uint8_t>(method_at(c, depth, civ3_player_has_tech, shown(c, self).addr, {tech})) != 0; };
	const auto flags = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? 0x4000u : 0u; };
	const auto title = [&](Player p) {
		const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, p.addr);
		const uint32_t name = method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(p.government()), gender});
		call_at(c, depth, civ3_text_param_string, {0, name, ~0u, ~0u});
	};
	const auto refuse = [&](uint32_t key, bool directly) {
		const uint32_t f = flags();
		if (directly)
			method_at(c, depth, civ3_popup_form_set_text, popup, {globals::script_path, key, ~0u, 0, f, 0});
		else
			virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, key, ~0u, 0, f, 0});
		popup_icon(c, depth, popup, tech_icon(c, self, hit));
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
	};
	if (thief_at() == ~0u) {
		if (has()) {
			title(shown(c, self));
			refuse(globals::str_tech_already_learned, true);
			return;
		}
		if (rdi(c, self + F::era) > shown(c, self).era()) return;
		if (!(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10) >> 8 & 0xff)) clear_goals(c, self);
		tech_row_queue(c, rd(c, self + F::rows) + tech * R::size, self + F::queued, rd(c, self + F::ring));
		method_at(c, depth, civ3_window_refresh, globals::advisors);
		return;
	}
	const auto can = [&] { return method_at(c, depth, civ3_player_can_research, player(c, thief_at()).addr, {tech}) != 0; };
	if (!(can() && has())) {
		const Player thief = player(c, thief_at());
		const bool known = has();
		title(thief);
		if (known) {
			refuse(globals::str_tech_already_learned_stealing, false);
			return;
		}
		const Player victim = shown(c, self);
		call_at(c, depth, civ3_text_param_string, {1, method_at(c, depth, civ3_player_leader_title, victim.addr), ~0u, ~0u});
		call_at(c, depth, civ3_text_param_string, {2, method_at(c, depth, civ3_player_leader_name, victim.addr), ~0u, ~0u});
		refuse(globals::str_tech_has_not_learned, false);
		return;
	}
	const GamePopup ask(c, c.esp - 0x26c0);
	construct_game_popup(c, depth, ask);
	const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {tech, 6});
	call_at(c, depth, civ3_text_param_link, {0, rd(c, globals::scenario_techs) + tech * 0x74 + 4, link});
	title(player(c, thief_at()));
	virtual_at(c, depth, ask.addr, popup_text_slot, {globals::script_path, globals::str_tech_theft_confirmation, ~0u, 0, 0x40, 0});
	popup_icon(c, depth, ask.addr, tech_icon(c, self, hit));
	if (static_cast<int32_t>(method_at(c, depth, civ3_popup_show, ask.addr, {0, 0})) >= 0) {
		const uint32_t index = thief_at();
		rc::wr8(c.mem, self + F::stole, 1);
		if (method_at(c, depth, civ3_window_shown, globals::advisors) &&
		    static_cast<uint8_t>(method_at(c, depth, civ3_advisors_can_close, globals::advisors))) {
			virtual_at(c, depth, globals::advisors, Window::end_modal_slot);
			method_at(c, depth, civ3_window_close, globals::advisors);
		}
		const Player thief = player(c, index);
		if (static_cast<uint32_t>(thief.research()) == tech) {
			// The research it was on, stolen: from whom, for the report at
			// its turn's start [guess].
			rc::wr8(c.mem, thief.addr + 0xac, 1);
			const uint32_t noun = method_at(c, depth, civ3_player_civ_noun, shown(c, self).addr);
			copy_string(c, thief.addr + 0xad, noun);
			rc::wr8(c.mem, thief.addr + 0xcd, 0);
			rc::wr32(c.mem, thief.addr + 0xf0, tech);
		}
		if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
			direct_at<net::unlock_technology>(c, depth, the_mp_object(c), index, tech, 0, 1, 1);
		else
			method_at(c, depth, civ3_player_unlock_technology, thief.addr, {tech, 0, 1, 1});
	}
	destroy_game_popup(c, depth, ask);
}

void tech_tree_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const auto hit = static_cast<int32_t>(call_method(c, civ3_tech_tree_hit, self, {u32(x), u32(y)}));
	if (hit == -1) return;
	const uint32_t tech = u32(hit);
	if ((platform::input::asynchronous_key_state(c, 0x10) >> 8 & 0xff) && debugging(c)) {
		const Player me = shown(c, self);
		if (static_cast<uint8_t>(call_method(c, civ3_player_has_tech, me.addr, {tech}))) return;
		call_method(c, civ3_player_unlock_technology, me.addr, {tech, 0, 1, 1});
		call_method(c, civ3_window_refresh, globals::advisors);
		return;
	}
	const uint32_t link = call_method(c, civ3_civilopedia_link, globals::civilopedia, {tech, 6});
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
}

void tech_tree_describe(rc::Cpu& c, uint32_t self, int32_t tech) {
	// The tip's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x78;
	const uint32_t rect = c.esp - 0x60, index = u32(tech);
	const uint32_t tip = self + F::tip;
	const uint32_t row = [&] { return rd(c, self + F::rows) + index * R::size; }();
	rc::wr8(c.mem, tip, 0);
	if (rc::rd8(c.mem, row + R::goal)) {
		char digits[12];
		*std::to_chars(digits, digits + sizeof digits - 1, rdi(c, row + R::order)).ptr = 0;
		append(c, tip, digits);
		append(c, tip, ".");
	}
	const uint32_t record = rd(c, globals::scenario_techs) + index * 0x74;
	append_guest(c, tip, record + 4);
	if (rd(c, self + F::thief) == ~0u && method_at(c, depth, civ3_player_can_research, shown(c, self).addr, {index})) {
		const uint32_t now = rd(c, self + F::rows) + index * R::size;
		if (!rc::rd8(c.mem, now + R::goal) || rd(c, now + R::order) == 1) {
			append(c, tip, " ");
			append(c, tip, "(");
			method_at(c, depth, civ3_player_research_turns_text, shown(c, self).addr, {tip, index, 1});
			append(c, tip, ")");
		}
	}
	// The box's style, by how many things the tech gives.
	const auto things = rdi(c, rd(c, self + F::rows) + index * R::size + R::units);
	const uint32_t style = things <= 1 ? 0 : things <= 3 ? 1 : things == 4 ? 3 : 2;
	static constexpr int32_t room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const auto wide = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, self + Form::surface_at, {tip}));
	if (wide + 10 <= room[style]) return;
	const uint32_t box = (style << 4) + rd(c, self + F::era);
	const int32_t w = rdi(c, self + F::box_widths + box * 0x2c), h = rdi(c, self + F::box_heights + box * 0x2c);
	const int32_t top = (rdi(c, globals::screen_height) - 0x300) / 2 + rdi(c, record + 0x54);
	const int32_t left = (rdi(c, globals::screen_width) - 0x400) / 2 + rdi(c, record + 0x50);
	rc::wr32(c.mem, rect, u32(left));
	rc::wr32(c.mem, rect + 4, u32(top));
	rc::wr32(c.mem, rect + 8, u32(left + w));
	rc::wr32(c.mem, rect + 0xc, u32(top + h));
	method_at(c, depth, civ3_window_show_tip, self, {tip, rect});
}

void tech_tree_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_mouse_move, self, {u32(x), u32(y)});
	const auto hit = static_cast<int32_t>(call_method(c, civ3_tech_tree_hit, self, {u32(x), u32(y)}));
	const auto mark = [&](int32_t tech, uint8_t on) {
		rc::wr8(c.mem, rd(c, self + F::rows) + u32(tech) * R::size + R::hovered, on);
		call_method(c, civ3_tech_tree_draw_box, self, {u32(tech)});
		call_method(c, civ3_window_blit, self);
	};
	if (hit != rdi(c, self + F::hovered)) {
		call(c, civ3_tooltip_hide);
		if (const int32_t old = rdi(c, self + F::hovered); old != -1) mark(old, 0);
		if (hit != -1) {
			if (call_method(c, civ3_player_can_research, shown(c, self).addr, {u32(hit)}) || debugging(c)) {
				rc::wr8(c.mem, globals::temp_str, 0);
				append(c, globals::temp_str, "SCIENCEADVICETECH");
				char digits[12];
				*std::to_chars(digits, digits + sizeof digits - 1, hit).ptr = 0;
				append(c, globals::temp_str, digits);
				rc::wr32(c.mem, self + F::opened_at, platform::timer::milliseconds(c));
				rc::wr8(c.mem, self + F::quiet, 0);
				call_method(c, civ3_advisor_say_key, globals::advisor_words, {call_virtual(c, self, advisor_slot), globals::temp_str});
				call_method(c, civ3_window_refresh, self);
			}
			tech_tree_describe(c, self, hit);
			call(c, civ3_play_sound_effect, {0xf});
			if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverleftright});
			mark(hit, 1);
		}
		rc::wr32(c.mem, self + F::hovered, u32(hit));
	}
	call_method(c, civ3_advisors_hover_tabs, globals::advisors, {u32(x), u32(y)});
}

void ring_remove_at(rc::Cpu& c, uint32_t at, int32_t index) {
	const Ring ring(c, at);
	for (int32_t k = index; k < ring.count(); ++k)
		ring.items()[u32((ring.start() + k) % 256)] = ring.items()[u32((ring.start() + k + 1) % 256)].get();
	ring.changed() = 1;
	ring.count() = ring.count() - 1;
}

void tech_tree_button(rc::Cpu& c, uint32_t self, int32_t id) {
	if (id == 0x17) {
		call_virtual(c, rd(c, self + offsetof(WindowLayout, parent)), 0xd4, {0});
		return;
	}
	if (id != 0 && id != 1) return;
	call(c, civ3_play_sound_effect, {0xc});
	const uint32_t era = rd(c, self + F::era);
	if (era != (id == 0 ? 0 : rd(c, globals::scenario_era_count))) {
		rc::wr32(c.mem, self + F::era, id == 0 ? era - 1 : era + 1);
		step_labels(c, self);
		era_changed(c, self);
	}
	call_virtual(c, self, refresh_slot);
}

void tech_tree_free(rc::Cpu& c, uint32_t self) {
	if (const uint32_t icons = rd(c, self + F::icons)) {
		call_virtual(c, icons, 0, {3});
		rc::wr32(c.mem, self + F::icons, 0);
	}
	if (const uint32_t rows = rd(c, self + F::rows)) {
		call(c, civ3_operator_delete, {rows});
		rc::wr32(c.mem, self + F::rows, 0);
	}
}

void tech_tree_reset(rc::Cpu& c, uint32_t self) {
	rc::wr32(c.mem, self + F::opened_at, 0);
	rc::wr32(c.mem, self + 0x574, 0);
	rc::wr32(c.mem, self + 0x578, 0);
	rc::wr8(c.mem, self + F::quiet, 0);
	// RGB555's colours: the original asks jgl's IsRGB565 (slot 0xb4) for
	// each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	rc::wr32(c.mem, self + 0x2784, 0x80005960);
	rc::wr32(c.mem, self + F::text_colour, 0x80000000);
	rc::wr32(c.mem, self + 0x2794, 0x800018a5);
	rc::wr32(c.mem, self + 0x279c, 0x800014d2);
	rc::wr32(c.mem, self + 0x2798, call(c, civ3_color_from_rgb, {0x82, 0x7b, 0}));
	rc::wr32(c.mem, self + 0x27a0, call(c, civ3_color_from_rgb, {0, 0x73, 0xb9}));
	static constexpr struct { uint32_t at, size, style; } fonts[] = {
	    {F::title_font, 0xc, 0}, {F::era_font, 0x18, 0}, {0x276c, 0xa, 1}, {0x2770, 0xa, 3},
	    {0x2774, 0xa, 2},        {0x2778, 0xa, 0},       {F::heading_font, 0x18, 0}};
	for (const auto& f : fonts) rc::wr32(c.mem, self + f.at, call(c, civ3_font_get, {f.size, f.style, 0}));
}

void tech_row_queue(rc::Cpu& c, uint32_t self, uint32_t order, uint32_t at) {
	if (rc::rd8(c.mem, self + R::goal)) return;
	const uint32_t tech = rd(c, self + R::tech);
	const Player p = player(c, rd(c, self + R::player));
	if (static_cast<uint8_t>(call_method(c, civ3_player_has_tech, p.addr, {tech}))) return;
	rc::wr8(c.mem, self + R::goal, 1);
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t need = rdi(c, rd(c, globals::scenario_techs) + tech * 0x74 + 0x58 + k * 4);
		if (need != -1) tech_row_queue(c, rd(c, self + R::rows) + u32(need) * R::size, order, at);
	}
	const Ring ring(c, at);
	ring.items()[u32((ring.start() + ring.count()) % 256)] = static_cast<int32_t>(tech);
	ring.count() = ring.count() + 1;
	ring.changed() = 1;
	const uint32_t next = rd(c, order) + 1;
	rc::wr32(c.mem, order, next);
	rc::wr32(c.mem, self + R::order, next);
}

void mp_send_goals(rc::Cpu& c, uint32_t self, int32_t p) {
	// The message, where the original's frame has it. Its kind (0x14) goes out
	// only where the session has others to tell.
	constexpr uint32_t depth = 0x870, sent_depth = 0x860;
	const uint32_t message = c.esp - 0x860;
	const Ring ring = player(c, u32(p)).research_goals();
	direct_at<net::message_make>(c, depth, net::MessageHead(c, message), net::MessageKind::goals, 0x444u, 0u, int32_t{net::to_all});
	rc::wr32(c.mem, message + 0x30, u32(p));
	rc::wr32(c.mem, message + 0x34, globals::ring_vtable);
	rc::wr8(c.mem, message + 0x38, 1);
	rc::wr32(c.mem, message + 0x3c, u32(ring.start()));
	rc::wr32(c.mem, message + 0x40, u32(ring.count()));
	civ3::guest_copy(c, message + 0x44, ring.addr + offsetof(RingLayout, items), 0x400);
	if (rdi(c, self + 0x2060) > 2) direct_at<civ3::net::message_send>(c, sent_depth, static_cast<int32_t>(0), civ3::net::MessageHead(c, message), static_cast<uint32_t>(8));
}

int32_t tech_tree_advisor(rc::Cpu&, uint32_t) { return 5; }

// The advisors' base, two arrows (0x12e8), a button (0x2090) and two arrays
// of sprites (7 at 0x27b0 and the techs' 64 at 0x28e4), and its vtables;
// its texts empty, its rows' dwords none, its pointers null.
namespace {
constexpr uint32_t tree_arrows_at = 0x12e8, tree_button_at = 0x2090, tree_sprites_at = 0x27b0, tree_icons_at = 0x28e4;
constexpr uint32_t tree_sprites = 7, tree_icons = 64;
// The object at 0x27ac, deleted (slot 0) with 3, and the block at 0x33e4.
constexpr uint32_t tree_object_at = 0x27ac, tree_block_at = 0x33e4;
} // namespace
uint32_t tech_tree_construct(rc::Cpu& c, uint32_t self) {
	construct_advisor_base(c, self);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self + tree_arrows_at), Button::size, 2,
	                                            entries::button_construct, entries::button_destruct);
	construct_button(c, self + tree_button_at);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self + tree_sprites_at), Sprite::size, tree_sprites,
	                                            entries::sprite_construct, entries::sprite_destruct);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self + tree_icons_at), Sprite::size, tree_icons,
	                                            entries::sprite_construct, entries::sprite_destruct);
	set_form_vtables(c, self, globals::tech_tree_vtable, globals::tech_tree_part_vtable);
	rc::wr8(c.mem, self + 0x5b8, 0);
	for (uint32_t k = 0; k < 4; ++k) rc::wr8(c.mem, self + 0x5b9 + 0x104 * k, 0);
	for (uint32_t k = 0; k < 4; ++k) rc::wr8(c.mem, self + 0xdc9 + 0x104 * k, 0);
	for (const uint32_t at : {0x2780u, 0x2784u, 0x2788u, 0x2790u, 0x2794u, 0x2798u, 0x279cu, 0x27a0u, 0x27a4u, 0x27a8u})
		rc::wr32(c.mem, self + at, 0xffffffffu);
	rc::wr8(c.mem, self + 0x11d9, 0);
	for (const uint32_t at : {0x12e0u, 0x278cu, tree_block_at, 0x33e8u, tree_object_at}) rc::wr32(c.mem, self + at, 0);
	return self;
}
void tech_tree_destruct(rc::Cpu& c, uint32_t self) {
	set_form_vtables(c, self, globals::tech_tree_vtable, globals::tech_tree_part_vtable);
	if (const uint32_t object = rc::rd32(c.mem, self + tree_object_at)) {
		call_virtual(c, object, 0, {3});
		rc::wr32(c.mem, self + tree_object_at, 0);
	}
	if (const uint32_t block = rc::rd32(c.mem, self + tree_block_at)) {
		direct<crt::operator_delete>(c, gaddr<void>(block));
		rc::wr32(c.mem, self + tree_block_at, 0);
	}
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self + tree_icons_at), Sprite::size, tree_icons,
	                                           entries::sprite_destruct);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self + tree_sprites_at), Sprite::size, tree_sprites,
	                                           entries::sprite_destruct);
	destruct_button_inline(c, self + tree_button_at);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self + tree_arrows_at), Button::size, 2, entries::button_destruct);
	destruct_advisor_base(c, self);
}

uint32_t tech_tree_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	direct<tech_tree_destruct>(c, self);
	if (flags & 1) call(c, civ3_operator_delete, {self});
	return self;
}

uint32_t tech_tree_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return tech_tree_delete(c, surface - Form::surface_at, flags);
}

uint32_t player_ring_of(rc::Cpu&, uint32_t self) { return self + offsetof(PlayerLayout, research_goals); }

void tech_tree_sync_rows(rc::Cpu& c, uint32_t self) {
	const auto techs = Ptr<biq::Tech>(c.mem, globals::scenario_techs);
	const int32_t count = Field<int32_t>(c.mem, globals::scenario_tech_count);
	for (int32_t t = 0; t < count; ++t) {
		const uint32_t rows = rc::rd32(c.mem, self + F::rows), row = rows + u32(t) * R::size;
		rc::wr8(c.mem, row + R::off_chart, 1);
		rc::wr8(c.mem, row + R::hovered, 0);
		rc::wr8(c.mem, row + R::goal, 0);
		rc::wr32(c.mem, row + R::order, ~0u);
		rc::wr32(c.mem, row + R::tech, u32(t));
		rc::wr32(c.mem, row + R::player, rc::rd32(c.mem, self + F::player));
		rc::wr32(c.mem, row + R::rows, rows);
		const Player shown = player(c, rc::rd32(c.mem, self + F::player));
		if (techs[u32(t)].era() == static_cast<int32_t>(rc::rd32(c.mem, self + F::era)) &&
		    direct<players::tech_reachable>(c, shown, t))
			rc::wr8(c.mem, rc::rd32(c.mem, self + F::rows) + u32(t) * R::size + R::off_chart, 0);
	}
	// The goals, by their order in the player's ring.
	const auto ring = [&] { return Ring(c, rc::rd32(c.mem, self + F::ring)); };
	if (!ring().count()) return;
	int32_t k = 0;
	for (; k < ring().count(); ++k) {
		const int32_t tech = ring().items()[u32((ring().start() + k) % 256)];
		if (tech < 0 || tech >= count) continue;
		const uint32_t row = rc::rd32(c.mem, self + F::rows) + u32(tech) * R::size;
		rc::wr32(c.mem, row + R::order, u32(k + 1));
		rc::wr8(c.mem, row + R::goal, 1);
	}
	rc::wr32(c.mem, self + F::queued, u32(k));
}

void tech_tree_count_rows(rc::Cpu& c, uint32_t self) {
	const auto types = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types);
	const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
	const auto jobs = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs);
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
		// What the tech brings: the unit types of their own that the shown
		// player may build, the buildings it allows, the thirteen worker
		// jobs it allows and the buildings it makes obsolete.
		int32_t n = 0;
		for (int32_t u = 0; u < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++u) {
			if (types[u32(u)].base_type() != -1) continue;
			const Player shown = player(c, rc::rd32(c.mem, self + F::player));
			if (direct<players::may_build_unit_type>(c, shown, u, 0) && types[u32(u)].required_tech() == t) ++n;
		}
		const int32_t built = Field<int32_t>(c.mem, globals::scenario_building_count);
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].required_tech() == t) ++n;
		for (uint32_t j = 0; j < 13; ++j)
			if (jobs[j].required_tech() == t) ++n;
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == t) ++n;
		rc::wr32(c.mem, rc::rd32(c.mem, self + F::rows) + u32(t) * R::size + R::units, u32(n));
	}
}

int32_t tech_tree_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const auto techs = Ptr<biq::Tech>(c.mem, globals::scenario_techs);
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count); ++t) {
		const uint32_t row = rc::rd32(c.mem, self + F::rows) + u32(t) * R::size;
		if (rc::rd8(c.mem, row + R::off_chart)) continue;
		// The box's sprite: by how much the tech brings and the era.
		const auto units = static_cast<int32_t>(rc::rd32(c.mem, row + R::units));
		const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
		const Sprite box(c, self + F::box_widths - 0x18 + u32(style * 16 + static_cast<int32_t>(rc::rd32(c.mem, self + F::era))) * 0x2c);
		const int32_t left = techs[u32(t)].x(), top = techs[u32(t)].y();
		if (x < left || x > box.width() + left || y > box.height() + top || y < top) continue;
		const uint32_t jgl = box.jgl_sprite();
		const uint32_t pixels = call_virtual(c, jgl, jgl_sprite::pixels);
		if (!pixels) continue;
		// Over the box where its picture is not transparent (0xff).
		const int32_t px = x - techs[u32(t)].x() - box.origin_x(), py = y - techs[u32(t)].y() - box.origin_y();
		const bool over = px >= 0 && px < static_cast<int32_t>(call_virtual(c, jgl, jgl_sprite::width)) && py >= 0 &&
		                  py < static_cast<int32_t>(call_virtual(c, jgl, jgl_sprite::height)) &&
		                  rc::rd8(c.mem, pixels + call_virtual(c, jgl, jgl_sprite::pitch) * u32(py) + u32(px)) != 0xff;
		call_virtual(c, jgl, jgl_sprite::written, {1});
		if (over) return t;
	}
	return -1;
}

void tech_tree_draw_icon(rc::Cpu& c, uint32_t self, uint32_t sprite, gaddr<int32_t> place, int32_t slot, int32_t tech,
                         bool crossed) {
	constexpr uint32_t depth = 0xc;
	// Four to a line in a box of four, else three.
	const int32_t per_line = rdi(c, rd(c, self + F::rows) + u32(tech) * R::size + R::units) == 4 ? 4 : 3;
	const int32_t x = (slot % per_line) * 0x20 + rdi(c, place.addr) + slot + 0x32;
	const int32_t y = (slot / per_line + 1) * 0x20 + rdi(c, place.addr + 4);
	const uint32_t surface = self + Form::surface_at;
	method_at(c, depth, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
	if (!crossed) return;
	// Red, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each
	// line, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	constexpr uint32_t red = 0x80007c00u;
	method_at(c, depth + 4, civ3_surface_draw_line, surface, {u32(x), u32(y), u32(x + 0x1f), u32(y + 0x1f), red});
	method_at(c, depth + 4, civ3_surface_draw_line, surface, {u32(x), u32(y + 0x1f), u32(x + 0x1f), u32(y), red});
}

void tech_tree_draw_icons(rc::Cpu& c, uint32_t self, int32_t tech, gaddr<int32_t> place) {
	// The surface a unit's own picture is read into, where the original's
	// frame has it; the calls go below its frame.
	constexpr uint32_t depth = 0x2e4;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const uint32_t target = self ? self + Form::surface_at : 0;
	method_at(c, depth, civ3_sprite_draw, rd(c, self + F::icons) + u32(tech) * 0x2c,
	          {target, u32(rdi(c, place.addr) + 0xc), u32(rdi(c, place.addr + 4) + 0x20), 0});
	int32_t slot = 0;
	const auto room = [&] { return slot < rdi(c, rd(c, self + F::rows) + u32(tech) * R::size + R::units) && slot < 6; };
	const auto icon = [&](uint32_t sprite, bool crossed) {
		direct_at<tech_tree_draw_icon>(c, depth, self, sprite, place, slot, tech, crossed);
		++slot;
	};
	const auto types = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types);
	const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
	// The units of their own that the shown player may build: their
	// Civilopedia entry's own picture, else their icon.
	for (int32_t u = 0; u < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++u) {
		if (!room()) break;
		if (types[u32(u)].base_type() != -1) continue;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_player_may_build_unit_type, shown(c, self).addr, {u32(u), 0}))) continue;
		if (types[u32(u)].required_tech() != tech) continue;
		const auto picture = [&] {
			const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(u), 9});
			const uint32_t entry = rd(c, rd(c, globals::civilopedia + 0x9178) + link * 4);
			return method_at(c, depth, civ3_civilopedia_entry_small_picture, entry);
		};
		if (!rc::rd8(c.mem, picture())) {
			icon(rd(c, globals::unit_icons) + u32(types[u32(u)].icon()) * 0x2c, false);
			continue;
		}
		const uint32_t block = call_at(c, depth, civ3_operator_new, {0x2c});
		const uint32_t sprite = block ? method_at(c, depth, civ3_sprite_construct, block) : 0;
		const uint32_t path = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {picture(), 1});
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
		const uint32_t jgl = rd(c, surface + 4);
		const uint32_t height = jgl ? virtual_at(c, depth, jgl, 0xdc) : 0;
		const uint32_t width = jgl ? virtual_at(c, depth, rd(c, surface + 4), 0xd8) : 0;
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, 0, 0, width, height, 1, 1});
		icon(sprite, false);
		if (sprite) virtual_at(c, depth, sprite, 0, {1});
	}
	// The buildings it allows, in the colours of the thief or the player.
	const auto owner = [&] {
		const int32_t thief = rdi(c, self + F::thief);
		return u32(thief != -1 ? thief : rdi(c, self + F::player));
	};
	const auto building_icon = [&](int32_t b) {
		return method_at(c, depth, civ3_improvement_art_load_icon, rd(c, globals::improvement_art) + u32(b) * 0x40, {owner(), 0});
	};
	const int32_t built = Field<int32_t>(c.mem, globals::scenario_building_count);
	for (int32_t b = 0; b < built; ++b) {
		if (!room()) break;
		if (buildings[u32(b)].required_tech() == tech) icon(building_icon(b), false);
	}
	// The worker jobs it allows, and the buildings it makes obsolete,
	// crossed out, past the room their first one finds.
	const auto jobs = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs);
	if (room())
		for (int32_t j = 0; j < 13; ++j)
			if (jobs[u32(j)].required_tech() == tech)
				icon(method_at(c, depth, civ3_main_gui_job_icon, globals::main_gui, {u32(j)}), false);
	if (room())
		for (int32_t b = 0; b < built; ++b)
			if (buildings[u32(b)].obsolete_by() == tech) icon(building_icon(b), true);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void tech_tree_draw_box(rc::Cpu& c, uint32_t self, int32_t tech) {
	// Its frame's locals: the box's place (left, top, right, bottom) and two
	// texts of 0x100 bytes; the calls go below its frame.
	constexpr uint32_t depth = 0x288;
	const uint32_t place = c.esp - 0x270, cut_text = c.esp - 0x200, kept_text = c.esp - 0x100;
	const uint32_t row = rd(c, self + F::rows) + u32(tech) * R::size;
	if (rc::rd8(c.mem, row + R::off_chart)) return;
	const auto units = static_cast<int32_t>(rc::rd32(c.mem, row + R::units));
	const int32_t style = units < 2 ? 0 : units < 4 ? 1 : (units == 4) + 2;
	// The width its text may take, by its style.
	static constexpr int32_t text_room[4] = {0x58, 0x8a, 0x8c, 0xae};
	const int32_t room = text_room[style];
	const uint32_t box = u32(style * 16 + rdi(c, self + F::era)) * 0x2c;
	const auto techs = Ptr<biq::Tech>(c.mem, globals::scenario_techs);
	const int32_t left = techs[u32(tech)].x(), top = techs[u32(tech)].y();
	rc::wr32(c.mem, place, u32(left));
	rc::wr32(c.mem, place + 4, u32(top));
	rc::wr32(c.mem, place + 8, u32(left + rdi(c, self + F::box_widths + box)));
	rc::wr32(c.mem, place + 0xc, u32(top + rdi(c, self + F::box_heights + box)));
	const uint32_t surface = self + Form::surface_at;
	const Player shown = player(c, rd(c, self + F::player));
	const auto has = [&](Player p) { return static_cast<uint8_t>(method_at(c, depth, civ3_player_has_tech, p.addr, {u32(tech)})) != 0; };
	const auto researchable = [&](Player p) { return method_at(c, depth, civ3_player_can_research, p.addr, {u32(tech)}) != 0; };
	// Its box by what the player knows of it: known, a goal, researchable or
	// out of reach, in the colour its text takes; a thief's chart shows
	// what the thief may research that the player knows as known.
	uint32_t sprite, colour;
	const int32_t thief = rdi(c, self + F::thief);
	enum { known, goal, open, closed } kind;
	if (thief == -1)
		kind = has(shown) ? known : rc::rd8(c.mem, row + R::goal) ? goal : researchable(shown) ? open : closed;
	else
		kind = researchable(player(c, u32(thief))) && has(shown) ? known : closed;
	switch (kind) {
	case known: sprite = 0x28e4, colour = 0x279c; break;
	case goal: sprite = 0x2994, colour = 0x27a0; break;
	case open: sprite = 0x2a44, colour = 0x2798; break;
	default: sprite = 0x2af4, colour = 0x2794; break;
	}
	method_at(c, depth, civ3_sprite_draw, self + sprite + box, {surface, u32(left), u32(top), 0});
	method_at(c, depth, civ3_surface_set_style0, surface, {rd(c, self + colour), ~0u, 2, 2});
	direct_at<tech_tree_draw_icons>(c, depth, self, tech, gaddr<int32_t>(place));
	// The font: the one researched, and the marker of a tech flagged 0x20000.
	const bool flagged = (techs[u32(tech)].flags() & 0x20000) == 0x20000;
	const bool researched = shown.research() == tech;
	const uint32_t font = flagged ? (researched ? 0x2770 : 0x2774) : (researched ? 0x276c : 0x2778);
	method_at(c, depth, civ3_surface_set_font, surface, {rd(c, self + font), 0, 0, 0});
	if (flagged) {
		static constexpr int32_t marker_x[4] = {0x58, 0x91, 0x91, 0xac}, marker_y[4] = {0, -4, -4, -4};
		const uint32_t mx = u32(left + marker_x[style]), my = u32(top + marker_y[style]);
		method_at(c, depth, civ3_sprite_draw, self + 0x288c, {surface, mx, my, 0});
		method_at(c, depth, civ3_sprite_draw_filtered, self + 0x28b8, {surface, mx, my, rd(c, globals::explosion_shade_tables), 0});
	}
	// Its text: its goal's number, its name, in debug mode the players in
	// the game that know it, and where the player may research it, its turns.
	const uint32_t temp = globals::temp_str;
	rc::wr8(c.mem, temp, 0);
	const auto number = [&](int32_t v) {
		char digits[16];
		*std::to_chars(digits, digits + 15, v).ptr = 0;
		append(c, temp, digits);
	};
	if (rc::rd8(c.mem, row + R::goal)) {
		number(rdi(c, row + R::order));
		append(c, temp, ".");
	}
	append_guest(c, temp, techs[u32(tech)].name().addr);
	if (debugging(c)) {
		append(c, temp, " ");
		for (int32_t q = 1; q < 32; ++q) {
			const Player other = player(c, u32(q));
			if (!(the_game(c).player_bits() & (1u << (u32(other.id()) & 31))) || !has(other)) continue;
			number(q);
			append(c, temp, ",");
		}
	}
	if (thief == -1 && researchable(shown) && (!rc::rd8(c.mem, row + R::goal) || rdi(c, row + R::order) == 1)) {
		append(c, temp, " ");
		append(c, temp, "(");
		method_at(c, depth, civ3_player_research_turns_text, shown.addr, {temp, u32(tech), 1});
		append(c, temp, ")");
	}
	if (rc::rd8(c.mem, row + R::hovered))
		method_at(c, depth, civ3_surface_set_style0, surface, {rd(c, self + 0x2784), ~0u, 2, 2});
	// Cut to the room with an ellipsis, but in debug mode.
	const auto width = [&](uint32_t text) { return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {text})); };
	if (!debugging(c) && width(temp) + 0xa > room) {
		bool cut = false;
		for (uint32_t k = 0; !cut; ++k) {
			const uint32_t n = k + 1;
			if (length(c, temp) < n) {
				copy_string(c, kept_text, temp);
				break;
			}
			for (uint32_t j = 0; j < n; ++j) rc::wr8(c.mem, cut_text + j, rc::rd8(c.mem, temp + j));
			rc::wr8(c.mem, cut_text + n, 0);
			if (width(cut_text) + 0xa > room) {
				cut = true;
			} else {
				for (uint32_t j = 0; j < n; ++j) rc::wr8(c.mem, kept_text + j, rc::rd8(c.mem, cut_text + j));
				rc::wr8(c.mem, kept_text + n, 0);
			}
		}
		rc::wr8(c.mem, temp, 0);
		append_guest(c, temp, kept_text);
		if (cut) append(c, temp, "...");
	}
	method_at(c, depth, civ3_surface_draw_text, surface, {temp, u32(left + 0xf), u32(top + 0x12), length(c, temp)});
}

} // namespace civ3::ui

// The static form's constructor, and its destructor registered.
CIV3_CDECL(tech_tree_static_init) {
	civ3::direct<civ3::ui::tech_tree_construct>(c, civ3::globals::tech_tree);
	return civ3::call(c, civ3_atexit, {civ3::entries::tech_tree_static_destruct});
}

CIV3_ADAPTER(mp_send_goals, civ3::ui::mp_send_goals);
CIV3_ADAPTER(tech_tree_advisor, civ3::ui::tech_tree_advisor);
CIV3_ADAPTER(tech_tree_construct, civ3::ui::tech_tree_construct);
CIV3_ADAPTER(tech_tree_destruct, civ3::ui::tech_tree_destruct);
CIV3_ADAPTER(tech_tree_delete, civ3::ui::tech_tree_delete);
CIV3_ADAPTER(tech_tree_delete_from_surface, civ3::ui::tech_tree_delete_from_surface);
CIV3_ADAPTER(player_ring_of, civ3::ui::player_ring_of);
CIV3_ADAPTER(tech_tree_build, civ3::ui::tech_tree_build);
CIV3_ADAPTER(tech_tree_load_art, civ3::ui::tech_tree_load_art);
CIV3_ADAPTER(tech_tree_read_labels, civ3::ui::tech_tree_read_labels);
CIV3_ADAPTER(tech_tree_make_buttons, civ3::ui::tech_tree_make_buttons);
CIV3_ADAPTER(tech_tree_can_close, civ3::ui::tech_tree_can_close);
CIV3_ADAPTER(tech_tree_show, civ3::ui::tech_tree_show);
CIV3_ADAPTER(tech_tree_paint, civ3::ui::tech_tree_paint);
CIV3_ADAPTER(tech_tree_key, civ3::ui::tech_tree_key);
CIV3_ADAPTER(tech_tree_click, civ3::ui::tech_tree_click);
CIV3_ADAPTER(tech_tree_right_click, civ3::ui::tech_tree_right_click);
CIV3_ADAPTER(tech_tree_describe, civ3::ui::tech_tree_describe);
CIV3_ADAPTER(tech_tree_move, civ3::ui::tech_tree_move);
CIV3_ADAPTER(ring_remove_at, civ3::ui::ring_remove_at);
CIV3_ADAPTER(tech_tree_button, civ3::ui::tech_tree_button);
CIV3_ADAPTER(tech_tree_free, civ3::ui::tech_tree_free);
CIV3_ADAPTER(tech_tree_reset, civ3::ui::tech_tree_reset);
CIV3_ADAPTER(tech_row_queue, civ3::ui::tech_row_queue);
CIV3_ADAPTER(tech_tree_sync_rows, civ3::ui::tech_tree_sync_rows);
CIV3_ADAPTER(tech_tree_count_rows, civ3::ui::tech_tree_count_rows);
CIV3_ADAPTER(tech_tree_hit, civ3::ui::tech_tree_hit);
CIV3_ADAPTER(tech_tree_draw_icon, civ3::ui::tech_tree_draw_icon);
CIV3_ADAPTER(tech_tree_draw_icons, civ3::ui::tech_tree_draw_icons);
CIV3_ADAPTER(tech_tree_draw_box, civ3::ui::tech_tree_draw_box);
