// The front end (civ3/include/civ3/ui/front_end.h).

#include "civ3/ui/front_end.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/mp_setup.h"
#include "civ3/game/new_game.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(world_setup_load_art);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_RECOMPILED(sprite_copy_surface);
CIV3_RECOMPILED(window_set_rect);
CIV3_RECOMPILED(font_get);
CIV3_RECOMPILED(surface_fill);
CIV3_RECOMPILED(surface_set_style0);
CIV3_RECOMPILED(surface_set_font);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_RECOMPILED(font_text_width);
CIV3_HAND_WRITTEN(text_field_create);
CIV3_HAND_WRITTEN(text_field_set_limit);
CIV3_RECOMPILED(_ultoa);
CIV3_RECOMPILED(sprite_from_surface);
CIV3_RECOMPILED(sprite_construct);
CIV3_RECOMPILED(popup_load_art);
CIV3_RECOMPILED(combo_set_topbar);
CIV3_RECOMPILED(combo_set_buttons);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_RECOMPILED(player_setup_list_civs);
CIV3_RECOMPILED(player_setup_fill_lists);
CIV3_RECOMPILED(player_setup_make_civ_list);
CIV3_RECOMPILED(player_setup_count_civs);
CIV3_RECOMPILED(player_setup_read_rules);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(prefs_read_int);
CIV3_RECOMPILED(prefs_read_string);
CIV3_HAND_WRITTEN(prefs_write_int);
CIV3_HAND_WRITTEN(prefs_read_setup);
CIV3_HAND_WRITTEN(prefs_write_setup);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(form_clear);
CIV3_RECOMPILED(window_blit);
CIV3_RECOMPILED(sound_mixer_set_volume);
CIV3_RECOMPILED(replay_clear);
CIV3_RECOMPILED(ui_styles_init);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_read_field);
CIV3_RECOMPILED(scenario_set_up);
CIV3_HAND_WRITTEN(labels_load);
CIV3_RECOMPILED(sprite_draw);
CIV3_RECOMPILED(font_table_get);
CIV3_RECOMPILED(surface_draw_text_at);
CIV3_RECOMPILED(surface_draw_text_lines);
CIV3_RECOMPILED(sound_is_playing);
CIV3_RECOMPILED(sound_fade_out);
CIV3_RECOMPILED(sound_play);
CIV3_RECOMPILED(main_menu_music);
CIV3_RECOMPILED(main_menu_choose);
CIV3_RECOMPILED(domestic_advisor_reset_for_game);
CIV3_RECOMPILED(trade_advisor_reset_for_game);
CIV3_RECOMPILED(military_advisor_reset_for_game);
CIV3_RECOMPILED(foreign_advisor_reset_for_game);
CIV3_RECOMPILED(main_menu_reset_culture);
CIV3_RECOMPILED(main_menu_reset_tutorial);
CIV3_RECOMPILED(scenario_load_default);
CIV3_RECOMPILED(scenario_load);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(form_construct);
CIV3_RECOMPILED(form_destruct);
CIV3_RECOMPILED(popup_destruct);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(message_log_begin_progress);
CIV3_HAND_WRITTEN(window_shown);
CIV3_RECOMPILED(cursor_refresh);
CIV3_HAND_WRITTEN(load_game_dialog);
CIV3_RECOMPILED(input_resume);
CIV3_RECOMPILED(campaign_screen_show);
CIV3_RECOMPILED(campaign_chosen);
CIV3_RECOMPILED(main_screen_hall_of_fame);
CIV3_RECOMPILED(credits_run);
CIV3_RECOMPILED(sound_open_device);
CIV3_RECOMPILED(sound_set_up);
CIV3_RECOMPILED(mp_game_type_reset);
CIV3_RECOMPILED(mp_session_reset);
CIV3_RECOMPILED(mp_session_close);
CIV3_RECOMPILED(mp_session_run);
CIV3_RECOMPILED(mp_reset_players);
CIV3_RECOMPILED(mp_reset);
CIV3_RECOMPILED(mp_host_begin);
CIV3_RECOMPILED(mp_host_end);
CIV3_RECOMPILED(mp_set_names);
CIV3_RECOMPILED(mp_lobby_run);
CIV3_RECOMPILED(mp_setup_screen);
CIV3_RECOMPILED(gamespy_connect);
CIV3_RECOMPILED(gamespy_qr_shutdown);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_RECOMPILED(world_setup_release_art);
CIV3_RECOMPILED(world_setup_construct);
CIV3_RECOMPILED(world_setup_destruct);
CIV3_RECOMPILED(window_open);
CIV3_RECOMPILED(close_popups);
CIV3_RECOMPILED(strtoul);
CIV3_HAND_WRITTEN(world_setup_run);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_RECOMPILED(play_sound_effect);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void world_setup_load_art(rc::Cpu& c, WorldSetup self, WorldCharacteristics, uint8_t new_game) {
	// The pictures' surface, the window's rectangle and the seed's digits,
	// where the original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2f0;
	const uint32_t surface = c.esp - 0x2c4, rect = c.esp - 0x2e0, digits = c.esp - 0x2d0;
	const uint32_t f = self.addr;
	const auto screen_w = [&] { return Field<int32_t>(c.mem, globals::screen_width).get(); };
	const auto screen_h = [&] { return Field<int32_t>(c.mem, globals::screen_height).get(); };
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_surface_init, surface, {u32(screen_w()), u32(screen_h()), 0, 1, 0, 0});
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	// The background, whole, and the window made its size in the middle of
	// the screen (none where that fails).
	read(globals::str_world_setup_background);
	{
		const auto jgl = [&] { return Surface(c, surface).jgl_surface(); };
		const int32_t h = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::height)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::width)) : 0;
		cut(f + 0x580, 0, 0, w, h);
	}
	const Sprite background(c, f + 0x580);
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rc::wr32(c.mem, rect, u32(left));
	rc::wr32(c.mem, rect + 4, u32(top));
	rc::wr32(c.mem, rect + 8, u32(background.width() + left));
	rc::wr32(c.mem, rect + 0xc, u32(background.height() + top));
	if (method_at(c, depth, civ3_window_set_rect, f, {rect, 0, 0, 0, 0, 0})) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return;
	}
	// The landmass and water's nine large pictures (three by three), and
	// their small buttons' plain, lit and pressed nine.
	read(globals::str_world_setup_landmass_large);
	for (int32_t k = 0; k < 9; ++k) cut(f + 0x5ac + Sprite::size * u32(k), k % 3 * 0x12d + 1, k / 3 * 0x113 + 1, 0x12c, 0xc8);
	for (const auto& [name, at] : {std::pair{globals::str_world_setup_landmass_small, 0x738u},
	                               std::pair{globals::str_world_setup_landmass_lit, 0xa50u},
	                               std::pair{globals::str_world_setup_landmass_pressed, 0x8c4u}}) {
		read(name);
		for (int32_t k = 0; k < 9; ++k) cut(f + at + Sprite::size * u32(k), 1 + 0x4c * k, 1, 0x4b, 0x32);
	}
	// The climate's, temperature's and age's three large pictures each, and
	// their small buttons, plain, lit and pressed.
	for (const auto& [name, at] : {std::pair{globals::str_world_setup_climate, 0xc60u},
	                               std::pair{globals::str_world_setup_temperature, 0xe70u},
	                               std::pair{globals::str_world_setup_age, 0x1080u}}) {
		read(name);
		for (int32_t k = 0; k < 3; ++k) {
			const uint32_t sprite = f + at + Sprite::size * u32(k);
			cut(sprite - 0x84, 1 + 0x12d * k, 1, 0x12c, 0xc8);
			cut(sprite, 1 + 0x4c * k, 0x153, 0x4b, 0x32);
		}
	}
	for (const auto& [name, at] : {std::pair{globals::str_world_setup_lit, 0xd68u},
	                               std::pair{globals::str_world_setup_pressed, 0xce4u}}) {
		read(name);
		for (const auto& [row, y] : {std::pair{0u, 1}, std::pair{0x210u, 0x7c}, std::pair{0x420u, 0x119}})
			for (int32_t k = 0; k < 3; ++k) cut(f + at + row + Sprite::size * u32(k), 1 + 0x4c * k, y, 0x4b, 0x32);
	}
	method_at(c, depth, civ3_surface_release, surface);
	rc::wr32(c.mem, f + 0x574, call_at(c, depth, civ3_font_get, {0x18, 0, 0}));
	rc::wr32(c.mem, f + 0x578, call_at(c, depth, civ3_font_get, {0xe, 0, 0}));
	rc::wr32(c.mem, f + 0x57c, call_at(c, depth, civ3_font_get, {0xe, 0, 0}));
	// Its own surface of the screen's size, filled with colour 0xff.
	const uint32_t own = f + 0x3958;
	method_at(c, depth, civ3_surface_init, own, {u32(screen_w()), u32(screen_h()), 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, own, {0, 0, u32(screen_w()), u32(screen_h()), 0xff});
	rc::wr32(c.mem, f + 0x3c2c, ~0u);
	// The choices: a new game's from the settings it last ended with
	// (conquests.ini's ActualWorld*), a scenario's from those chosen.
	const NewGame settings = the_new_game(c);
	if (new_game) {
		self.ocean_coverage() = settings.final_ocean_coverage();
		self.landmass() = settings.final_landmass();
		self.aridity() = settings.final_aridity();
		self.age() = settings.final_age();
		self.temperature() = settings.final_temperature();
		self.world_size() = settings.final_world_size();
		self.barbarian_activity() = settings.final_barbarian_activity() + 1;
	} else {
		self.ocean_coverage() = settings.ocean_coverage();
		self.landmass() = settings.landmass();
		self.aridity() = settings.aridity();
		self.age() = settings.age();
		self.temperature() = settings.temperature();
		self.world_size() = settings.world_size();
		self.barbarian_activity() = settings.barbarian_activity() + 1;
	}
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	// Its OK (Continue) and back buttons, their tooltips copied into the
	// screen first.
	const auto button = [&](uint32_t at, int32_t id, int32_t x, uint32_t pictures, uint32_t tip_at, uint32_t tip) {
		const Sprite p(c, pictures);
		direct_at<button_create>(c, depth, Button(c, f + at), gaddr<const char>(0), id, x, 0x2da, p.width(), p.height(),
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) Button(c, f + at).images()[k] = pictures + Sprite::size * k;
		rc::wr8(c.mem, f + tip_at, 0);
		copy_str(c, f + tip_at, label(tip));
		direct_at<button_set_tooltip>(c, depth, Button(c, f + at), gaddr<const char>(f + tip_at));
		virtual_at(c, depth, f + at, 8);
	};
	button(WorldSetup::hidden_at[0], 0, 0x3c0, globals::ok_button_sprites, 0x3c34, labels::continue_label);
	button(WorldSetup::hidden_at[1], -1, 0x3de, globals::close_button_sprites, 0x3d34, labels::back);
	// The seed's field: as wide as 11 W's, after "Enter Seed: ", with the
	// new game's seed (its name, or its number where the name is "0"), or
	// "0" for a scenario's.
	const TextField seed(c, f + 0x120c);
	const uint32_t font = rc::rd32(c.mem, f + 0x578);
	const int32_t w = static_cast<int32_t>(method_at(c, depth, civ3_font_text_width, font, {globals::str_widest_letter}));
	const int32_t x = static_cast<int32_t>(method_at(c, depth, civ3_font_text_width, font, {label(labels::enter_seed)}));
	method_at(c, depth, civ3_text_field_create, seed.addr, {u32(x + 0x267), 0x18, u32(w * 11), 0x14, f, 0});
	uint32_t text = globals::str_zero;
	if (new_game) {
		text = settings.seed_name().addr;
		if (settings.seed() && !std::strcmp(ptr(c, text), ptr(c, globals::str_zero)))
			text = call_at(c, depth, civ3__ultoa, {u32(settings.seed()), digits, 10});
	}
	direct_at<text_field_set_text>(c, depth, seed, gaddr<int8_t>(text));
	method_at(c, depth, civ3_text_field_set_limit, seed.addr, {10});
	// The field's colours, by the screen's pixel format (jgl's slot 0xb4
	// asked each time, 1 for 16 bits [guess]), and its text's style and font.
	const auto colour = [&](uint32_t other, uint32_t one) {
		return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1 ? one : other;
	};
	const uint32_t style = f + 0x1480;
	rc::wr32(c.mem, f + 0x2b50, colour(0x80007fdb, 0x8000ffbb));
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_surface_set_style0, style, {0x80000000, ~0u, 2, 2});
	rc::wr32(c.mem, f + 0x2b60, colour(0x800056b2, 0x8000ad72));
	rc::wr32(c.mem, f + 0x2b5c, colour(0x800056b2, 0x8000ad72));
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	rc::wr32(c.mem, f + 0x2b54, 0x80000000);
	rc::wr32(c.mem, f + 0x2b58, colour(0x80005b36, 0x8000b676));
	virtual_at(c, depth, seed.addr, 0xf0, {1});
	rc::wr32(c.mem, f + 0x2b68, 4);
	method_at(c, depth, civ3_surface_set_font, style, {rc::rd32(c.mem, f + 0x578), 0, 0, 0});
	virtual_at(c, depth, seed.addr, 4, {0});
	virtual_at(c, depth, seed.addr, 0x124);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void player_setup_load_art(rc::Cpu& c, uint32_t self, uint8_t new_game) {
	// The pictures' surface and the window's rectangle, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2e4;
	const uint32_t surface = c.esp - 0x2c4, rect = c.esp - 0x2d4;
	const uint32_t f = self;
	const auto get = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, f + at)); };
	const auto set = [&](uint32_t at, int32_t v) { rc::wr32(c.mem, f + at, u32(v)); };
	const auto screen_w = [&] { return Field<int32_t>(c.mem, globals::screen_width).get(); };
	const auto screen_h = [&] { return Field<int32_t>(c.mem, globals::screen_height).get(); };
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_surface_init, surface, {u32(screen_w()), u32(screen_h()), 0, 1, 0, 0});
	const auto read = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	const auto whole = [&](uint32_t sprite) {
		const auto jgl = [&] { return Surface(c, surface).jgl_surface(); };
		const int32_t h = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::height)) : 0;
		const int32_t w = jgl() ? static_cast<int32_t>(virtual_at(c, depth, jgl(), jgl_surface::width)) : 0;
		cut(sprite, 0, 0, w, h);
	};
	// The background, by whose size the window is put in the middle of the
	// screen (nothing more where that fails).
	read(globals::str_player_setup_background);
	whole(f + 0xeb0);
	const Sprite background(c, f + 0xeb0);
	const int32_t left = (screen_w() - background.width()) / 2, top = (screen_h() - background.height()) / 2;
	rc::wr32(c.mem, rect, u32(left));
	rc::wr32(c.mem, rect + 4, u32(top));
	rc::wr32(c.mem, rect + 8, u32(background.width() + left));
	rc::wr32(c.mem, rect + 0xc, u32(background.height() + top));
	if (method_at(c, depth, civ3_window_set_rect, f, {rect, 0, 0, 0, 0, 0})) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return;
	}
	// The leader's frame, the description box's three parts and the custom
	// leader's button's three.
	read(globals::str_player_setup_leader);
	whole(f + 0xedc);
	read(globals::str_civilopedia_description_box);
	for (int32_t k = 0; k < 3; ++k) cut(f + 0xf08 + Sprite::size * u32(k), 1 + 0x67 * k, 1, 0x66, 0x11);
	read(globals::str_player_setup_custom_leader);
	for (int32_t k = 0; k < 3; ++k) cut(f + 0xf8c + Sprite::size * u32(k), 1 + 0xc5 * k, 1, 0xc4, 0x5a);
	method_at(c, depth, civ3_surface_release, surface);
	set(0xea4, static_cast<int32_t>(call_at(c, depth, civ3_font_get, {0x18, 0, 0})));
	set(0xea8, static_cast<int32_t>(call_at(c, depth, civ3_font_get, {0x10, 0, 0})));
	set(0xeac, static_cast<int32_t>(call_at(c, depth, civ3_font_get, {0xe, 0, 0})));
	const uint32_t own = f + 0x2b60;
	method_at(c, depth, civ3_surface_init, own, {u32(screen_w()), u32(screen_h()), 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, own, {0, 0, u32(screen_w()), u32(screen_h()), 0xff});
	// The choices from the new game's settings: the difficulty, the
	// player's civilization (the last game's actual one for a new game; the
	// scenario's count, its random, where it is none or not playable), the
	// aggression, the rules (masked by those the screen offers [guess]),
	// the turn limit and the victory conditions.
	const NewGame settings = the_new_game(c);
	const auto setting = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, settings.addr + at)); };
	set(0x2e20, settings.difficulty());
	set(0x2e18, new_game ? settings.final_civs()[0].get() : settings.factions()[0].get());
	set(0x2e24, settings.aggression());
	const int32_t civs = Field<int32_t>(c.mem, globals::scenario_civilization_count);
	if (get(0x2e18) <= 0 || get(0x2e18) > civs ||
	    !method_at(c, depth, civ3_game_setup_is_playable, globals::game_setup, {u32(get(0x2e18))}))
		set(0x2e18, Field<int32_t>(c.mem, globals::scenario_civilization_count));
	settings.rules() = settings.rules() & ~0x20000u;
	set(0x2e1c, static_cast<int32_t>(settings.rules().get()));
	set(0x2e28, settings.turn_limit());
	for (uint32_t k = 0; k < 13; ++k) set(0x2e30 + 4 * k, setting(0x90 + 4 * k));
	the_game(c).flags() = the_game(c).flags() | 0x3ffff;
	method_at(c, depth, civ3_surface_init, f + 0x778, {0xc8, 0xf0, 0, 1, 0, 0});
	method_at(c, depth, civ3_player_setup_list_civs, f, {new_game});
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	// Its Continue and Back buttons, their tooltips through temp_str.
	const auto button = [&](uint32_t at, int32_t id, int32_t x, uint32_t pictures, uint32_t tip_at, uint32_t tip) {
		const Sprite p(c, pictures);
		direct_at<button_create>(c, depth, Button(c, f + at), gaddr<const char>(0), id, x, 0x2da, p.width(), p.height(),
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) Button(c, f + at).images()[k] = pictures + Sprite::size * k;
		rc::wr8(c.mem, globals::temp_str, 0);
		rc::wr8(c.mem, f + tip_at, 0);
		copy_str(c, globals::temp_str, label(tip));
		copy_str(c, f + tip_at, globals::temp_str);
		direct_at<button_set_tooltip>(c, depth, Button(c, f + at), gaddr<const char>(f + tip_at));
		set(at + 0x630, 0);
		virtual_at(c, depth, f + at, 8);
	};
	button(0x1010, 0, 0x3c0, globals::ok_button_sprites, 0x578, labels::continue_label);
	button(0x16e4, -1, 0x3de, globals::close_button_sprites, 0x678, labels::back);
	// Its two text buttons on the description box's parts, centred at
	// 0x202: Description and Game Limits (label 0x8c).
	const auto text_button = [&](uint32_t at, int32_t id, int32_t y, uint32_t text) {
		const int32_t w = get(0xf20), h = get(0xf24);
		direct_at<button_create>(c, depth, Button(c, f + at), gaddr<const char>(label(text)), id, 0x202 - w / 2, y, w, h,
		                         gaddr<void>(f), 0u);
		for (uint32_t k = 0; k < 3; ++k) Button(c, f + at).images()[k] = f + 0xf08 + Sprite::size * k;
		method_at(c, depth, civ3_surface_set_font, f + at + 0x274, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
		virtual_at(c, depth, f + at, 0x124);
		virtual_at(c, depth, f + at, 8);
	};
	text_button(0x1db8, 1, 0x181, labels::description);
	text_button(0x248c, 2, 0x1a9, 0x8c);
	// The scenario's civilizations made anew.
	if (const uint32_t list = rc::rd32(c.mem, f + 0x6ca2c)) direct_at<crt::operator_delete>(c, depth, gaddr<void>(list));
	set(0x6ca2c, 0);
	set(0x6ca30, 0);
	// A scenario's human leader [guess], where it has leaders: its name
	// and gender where it has its own, its civilization unless any (-2).
	const int32_t leader = Field<int32_t>(c.mem, globals::scenario_human_leader);
	if (Field<int32_t>(c.mem, globals::scenario_leader_count) > 0 && leader > -1) {
		method_at(c, depth, civ3_player_setup_make_civ_list, f);
		const auto lead = [&] { return rc::rd32(c.mem, globals::scenario_leaders) + 0x6c * u32(leader); };
		if (rc::rd32(c.mem, lead() + 4)) {
			copy_str(c, f + 0x2e70, lead() + 0xc);
			set(0x2f20, static_cast<int32_t>(rc::rd32(c.mem, lead() + 0x38)));
		}
		method_at(c, depth, civ3_player_setup_count_civs, f);
		if (static_cast<int32_t>(rc::rd32(c.mem, lead() + 0x40)) != -2) set(0x2e20, static_cast<int32_t>(rc::rd32(c.mem, lead() + 0x40)));
	}
	if (rc::rd32(c.mem, globals::game_setup_has_turn_limit)) set(0x2e28, Field<int32_t>(c.mem, globals::game_setup_turn_limit));
	method_at(c, depth, civ3_player_setup_read_rules, f);
	// The chosen civilization's leader, animated, but for random (the
	// count).
	if (get(0x2e18) < Field<int32_t>(c.mem, globals::scenario_civilization_count)) {
		set(0x574, static_cast<int32_t>(import_at(c, depth, imports::timeGetTime)));
		const LeaderArt art(c, f + 0xa30);
		direct_at<leader_art_load>(c, depth, art, get(0x2e18), true, Field<int32_t>(c.mem, globals::player_setup_leader_era));
		direct_at<leader_art_reset>(c, depth, art);
		direct_at<leader_art_set_mood>(c, depth, art, Field<int32_t>(c.mem, globals::player_setup_leader_mood));
	}
	method_at(c, depth, civ3_player_setup_fill_lists, f);
	method_at(c, depth, civ3_surface_destruct, surface);
}

int32_t world_setup_run(rc::Cpu& c, WorldSetup self, WorldCharacteristics world, uint8_t new_game) {
	constexpr uint32_t depth = 0x8;
	direct_at<world_setup_load_art>(c, depth, self, world, new_game);
	method_at(c, depth, civ3_window_open, self.addr, {0});
	for (const uint32_t at : WorldSetup::hidden_at) virtual_at(c, depth, self.addr + at, 4, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self.addr, 0x110, {0, 0, 0});
	const NewGame settings = the_new_game(c);
	settings.aridity() = self.aridity();
	settings.barbarian_activity() = self.barbarian_activity() - 1;
	settings.landmass() = self.landmass();
	settings.ocean_coverage() = self.ocean_coverage();
	settings.temperature() = self.temperature();
	settings.age() = self.age();
	settings.world_size() = self.world_size();
	const uint32_t text = self.seed_text();
	std::strncpy(ptr(c, settings.seed_name().addr), ptr(c, text), 10);
	auto seed = static_cast<int32_t>(call_at(c, depth, civ3_strtoul, {self.seed_text(), 0, 10}));
	if (seed == 0) {
		const char* s = ptr(c, text);
		bool other = false;
		for (const char* p = s; *p && !other; ++p) other = *p != '0';
		if (other)
			for (const char* p = s; *p; ++p) seed = static_cast<int32_t>(u32(seed) * 33 + u32(int32_t{*p}));
	}
	settings.seed() = seed;
	if (self.world_size() == 5) self.world_size() = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 5;
	world.world_size() = std::clamp(self.world_size().get(), 0, 4);
	world.ocean_coverage() = std::clamp(self.ocean_coverage().get(), 0, 4);
	world.aridity() = std::clamp(self.aridity().get(), 0, 3);
	world.age() = std::clamp(self.age().get(), 0, 3);
	world.landmass() = std::clamp(self.landmass().get(), 0, 3);
	world.temperature() = std::clamp(self.temperature().get(), 0, 3);
	world.chosen_barbarian_activity() = std::clamp(self.barbarian_activity().get() - 1, -1, 4);
	method_at(c, depth, civ3_world_setup_release_art, self.addr);
	return self.result();
}

namespace {

// The sounds of a world size's or the barbarians' choice and of the
// others', and of the screen's acceptance and cancelling.
constexpr uint32_t sound_size = 0x1b, sound_world = 0x1c, sound_accept = 0, sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;

uint32_t spot_at(rc::Cpu& c, uint32_t depth, WorldSetup self, int32_t x, int32_t y) {
	return method_at(c, depth, civ3_surface_get_pixel, self.addr + WorldSetup::hit_map_at, {u32(x), u32(y)});
}
void refresh(rc::Cpu& c, uint32_t depth, WorldSetup self) { virtual_at(c, depth, self.addr, Window::refresh); }
void finish(rc::Cpu& c, uint32_t depth, WorldSetup self, int32_t result, uint32_t sound) {
	self.result() = result;
	call_at(c, depth, civ3_play_sound_effect, {sound});
	virtual_at(c, depth, self.addr, Window::close);
}

} // namespace

void world_setup_mouse_move(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	const int32_t before = self.hovered();
	const uint32_t spot = spot_at(c, depth, self, x, y);
	self.hovered() = static_cast<int32_t>(spot);
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
	refresh(c, depth, self);
}

void world_setup_left_down(rc::Cpu& c, WorldSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	using S = WorldSetup;
	const auto sound = [&](uint32_t s) { call_at(c, depth, civ3_play_sound_effect, {s}); };
	const int32_t spot = static_cast<int32_t>(spot_at(c, depth, self, x, y));
	self.hovered() = spot;
	if (spot < S::spot_barbarians) {
		self.world_size() = spot;
		sound(sound_size);
	} else if (spot < S::spot_landmass) {
		self.barbarian_activity() = spot - S::spot_barbarians;
		sound(sound_size);
	} else if (spot < S::spot_climate) {
		sound(sound_world);
		if (self.hovered() == S::spot_landmass_random) {
			self.landmass() = S::random_choice;
			self.ocean_coverage() = S::random_choice;
		} else {
			// The nine by water across and landmass down, the landmass's rows
			// from the largest.
			const int32_t n = self.hovered() - S::spot_landmass;
			self.ocean_coverage() = n % 3;
			self.landmass() = n / 3;
			if (n / 3 != S::random_choice) self.landmass() = 2 - n / 3;
		}
	} else if (spot < S::spot_temperature) {
		const int32_t chosen = spot - S::spot_climate;
		if (chosen == S::random_choice) {
			if (self.aridity() != S::random_choice) self.temperature() = S::random_choice, self.age() = S::random_choice;
		} else if (self.aridity() == S::random_choice) {
			self.temperature() = 1, self.age() = 1;
		}
		self.aridity() = chosen;
		sound(sound_world);
	} else if (spot < S::spot_age) {
		if (self.temperature() == S::random_choice) self.aridity() = 1, self.age() = 1;
		self.temperature() = spot - S::spot_temperature;
		sound(sound_world);
		if (self.temperature() != S::random_choice) self.temperature() = 2 - self.temperature();
	} else if (spot < S::spot_end) {
		if (self.age() == S::random_choice) self.aridity() = 1, self.temperature() = 1;
		self.age() = spot - S::spot_age;
		sound(sound_world);
	} else {
		self.hovered() = -1;
	}
	refresh(c, depth, self);
}

uint32_t world_setup_key(rc::Cpu& c, WorldSetup self, int32_t, int32_t key) {
	constexpr uint32_t depth = 4;
	if (key == key_return) finish(c, depth, self, 0, sound_accept);
	else if (key == key_escape) finish(c, depth, self, -1, sound_cancel);
	return 1;
}

void world_setup_command(rc::Cpu& c, WorldSetup self, int32_t id) {
	constexpr uint32_t depth = 4;
	if (id == -1) finish(c, depth, self, -1, sound_cancel);
	else if (id == 0) finish(c, depth, self, 0, sound_accept);
}

void title_load_art(rc::Cpu& c) {
	// The pictures' surface and the combo boxes' three sprites, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2e4;
	const uint32_t surface = c.esp - 0x2c4, parts = c.esp - 0x2d0;
	method_at(c, depth, civ3_surface_construct, surface);
	rc::wr32(c.mem, globals::popup_background_hook, entries::popup_paint_background);
	// A picture's path, where the scenario resolves it to another than the
	// one kept at `loaded` (kept there anew), else none.
	const auto changed = [&](uint32_t name, uint32_t loaded) -> uint32_t {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		if (crt::same_ignoring_case(c, path, loaded)) return 0;
		copy_str(c, loaded, path);
		return path;
	};
	const auto read = [&](uint32_t into, uint32_t path) {
		return method_at(c, depth, civ3_pcx_read, into, {path, 0, 0, 0x100, 2});
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t flag) {
		method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, flag});
	};
	const auto jgl_size = [&](uint32_t slot) {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
	};
	const auto release = [&] { method_at(c, depth, civ3_surface_release, surface); };
	const auto done = [&] { method_at(c, depth, civ3_surface_destruct, surface); };
	// The popups' and menus' background, a surface of its own that the
	// popups take (a failed read ends it all).
	if (const uint32_t path = changed(globals::str_popup_background, globals::loaded_popup_background)) {
		if (read(globals::popup_background_surface, path)) return done();
		rc::wr32(c.mem, globals::popup_13dc, globals::popup_background_surface);
	}
	// The title's background, whole.
	if (const uint32_t path = changed(globals::str_title_background, globals::loaded_title_background)) {
		read(surface, path);
		const int32_t h = jgl_size(jgl_surface::height), w = jgl_size(jgl_surface::width);
		cut(globals::title_background_sprite, 0, 0, w, h, 0);
		release();
	}
	// Its three buttons, side by side, and their alpha.
	if (const uint32_t path = changed(globals::str_title_buttons, globals::loaded_title_buttons)) {
		read(surface, path);
		for (int32_t k = 0; k < 3; ++k)
			cut(globals::title_button_sprites + Sprite::size * u32(k), jgl_size(jgl_surface::width) / 3 * k, 0, 0x27, 0x27, 0);
		release();
	}
	if (const uint32_t path = changed(globals::str_title_alpha, globals::loaded_title_alpha)) {
		read(surface, path);
		cut(globals::title_alpha_sprite, 0, 0, 0x26, 0x26, 0);
		release();
	}
	// The popups' and the buttons' first row of colours, their styles and
	// sizes [guess].
	for (const uint32_t at : {globals::popup_button_colors, globals::button_colors}) {
		rc::wr32(c.mem, at + 4, globals::control_styles + 0x28);
		rc::wr32(c.mem, at + 8, globals::control_styles + 0x50);
		rc::wr32(c.mem, at, globals::control_styles);
	}
	const uint32_t m = globals::control_metrics;
	for (const uint32_t at : {0x10u, 0x0u, 0xcu}) rc::wr32(c.mem, m + at, 0x23);
	rc::wr32(c.mem, globals::unknown_0074cedc, 0x23);
	for (const uint32_t at : {0x18u, 0x14u, 0x8u, 0x4u}) rc::wr32(c.mem, m + at, 0xa);
	// The OK and close buttons' three states each, which the popups' table
	// of their images takes.
	if (const uint32_t path = changed(globals::str_ok_close_states, globals::loaded_ok_close_states)) {
		if (!read(surface, path)) {
			for (int32_t k = 0, x = 1; x < 0x6d; x += 0x24, ++k) {
				cut(globals::ok_button_sprites + Sprite::size * u32(k), x, 1, 0x14, 0x14, 1);
				cut(globals::close_button_sprites + Sprite::size * u32(k), x + 0x14, 1, 0x10, 0x14, 1);
			}
			for (uint32_t k = 0; k < 3; ++k) {
				rc::wr32(c.mem, globals::popup_button_images + 4 * k, globals::ok_button_sprites + Sprite::size * k);
				rc::wr32(c.mem, globals::popup_button_images + 0xc + 4 * k, globals::close_button_sprites + Sprite::size * k);
			}
		}
		release();
	}
	// The check boxes' three states.
	if (const uint32_t path = changed(globals::str_check_boxes, globals::loaded_check_boxes)) {
		read(surface, path);
		for (int32_t k = 0, x = 1; k < 3; ++k, x += 0x10) cut(globals::check_box_sprites + Sprite::size * u32(k), x, 1, 0x10, 0x10, 1);
		for (uint32_t k = 0; k < 3; ++k)
			rc::wr32(c.mem, globals::check_box_images + 4 * k, globals::check_box_sprites + Sprite::size * k);
		release();
	}
	call_at(c, depth, civ3_popup_load_art);
	// The combo boxes' top bar and buttons, three sprites each made on the
	// heap (a sprite's constructor is sprite_construct's) and handed
	// over (a failed read ends it all).
	const auto combo = [&](uint32_t name, uint32_t loaded, auto at, auto& take) {
		const uint32_t path = changed(name, loaded);
		if (!path) return true;
		if (read(surface, path)) return false;
		const int32_t h = jgl_size(jgl_surface::height);
		for (uint32_t k = 0; k < 3; ++k) {
			const uint32_t sprite = direct_at<crt::operator_new>(c, depth, 0x2cu).addr;
			if (sprite) method_at(c, depth, civ3_sprite_construct, sprite);
			rc::wr32(c.mem, parts + 4 * k, sprite);
			const auto [x, y, w, sh] = at(k, h);
			cut(sprite, x, y, w, sh, 1);
		}
		call_at(c, depth, take, {parts});
		release();
		return true;
	};
	if (!combo(globals::str_combo_topbar, globals::loaded_combo_topbar,
	           [](uint32_t k, int32_t h) { return std::array{1 + 0x55 * static_cast<int32_t>(k), 0, 0x54, h}; },
	           civ3_combo_set_topbar))
		return done();
	combo(globals::str_combo_buttons, globals::loaded_combo_buttons,
	      [](uint32_t k, int32_t) { return std::array{1 + 0x14 * static_cast<int32_t>(k), 1, 0x13, 0x14}; },
	      civ3_combo_set_buttons);
	done();
}

bool main_menu_new_game(rc::Cpu& c, int32_t mode) {
	// The world setup screen, where the original's frame has it; the calls
	// go below it.
	constexpr uint32_t depth = 0x3e4c;
	const WorldSetup screen(c, c.esp - 0x3e40);
	const bool interactive =
	    mode == 1 || mode == 0 || (mode == 3 && rc::rd32(c.mem, globals::scenario_unknown_84c) == 0);
	const WorldCharacteristics world = the_map(c).world();
	const NewGame settings = the_new_game(c);
	for (;;) {
		if (interactive) {
			method_at(c, depth, civ3_world_setup_construct, screen.addr);
			const int32_t result = direct_at<world_setup_run>(c, depth, screen, world, uint8_t{mode == 0});
			method_at(c, depth, civ3_world_setup_destruct, screen.addr);
			if (result == -1) return true;
		} else {
			world.aridity() = std::clamp(settings.aridity().get(), 0, 3);
			world.chosen_barbarian_activity() = std::clamp(settings.barbarian_activity().get(), -1, 4);
			world.landmass() = std::clamp(settings.landmass().get(), 0, 3);
			world.ocean_coverage() = std::clamp(settings.ocean_coverage().get(), 0, 4);
			world.temperature() = std::clamp(settings.temperature().get(), 0, 3);
			world.age() = std::clamp(settings.age().get(), 0, 3);
			world.world_size() = settings.world_size() == 5
			                         ? std::clamp(static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 5, 0, 4)
			                         : std::clamp(settings.world_size().get(), 0, 4);
		}
		if (!direct_at<game::set_up>(c, depth, mode)) return false;
		if (!interactive) return true;
	}
}

int32_t game_start(rc::Cpu& c, uint8_t quick) {
	// The text reader, the popup of the choice of the default rules, the
	// scenarios' choices and a hotseat game's names, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c48;
	const uint32_t reader = c.esp - 0x28dc;
	const GamePopup rules_popup(c, c.esp - 0x26c0);
	const uint32_t none = ~0u;
	const auto prefs_int = [&](uint32_t key, int32_t fallback) {
		return static_cast<int32_t>(call_at(c, depth, civ3_prefs_read_int, {key, u32(fallback), 0}));
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto jgl_format = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4); };
	// The music's and the effects' volumes, each its setting's share of
	// the main one's (of 127).
	const auto volumes = [&] {
		const double main = static_cast<double>(prefs_int(globals::str_main_volume, 0x7f)) * (1.0 / 127.0);
		const int32_t music = prefs_int(globals::str_music_volume, 0x7f);
		method_at(c, depth, civ3_sound_mixer_set_volume, globals::sound_wave_manager,
		          {0, u32(static_cast<int32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(music) * main)))});
		const int32_t effects = prefs_int(globals::str_sfx_volume, 0x7f);
		method_at(c, depth, civ3_sound_mixer_set_volume, globals::sound_wave_manager,
		          {1, u32(static_cast<int32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(effects) * main)))});
	};
	const auto playing = [&](uint32_t sound) { return method_at(c, depth, civ3_sound_is_playing, sound) != 0; };
	const auto fade = [&](uint32_t sound, uint32_t ms) { method_at(c, depth, civ3_sound_fade_out, sound, {ms}); };
	const auto end = [&](int32_t result) {
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
		return result;
	};
	method_at(c, depth, civ3_text_reader_construct, reader);
	const bool grand = prefs_int(globals::str_grand_choice, 0) == 0xd5b;
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	jgl_format();
	const uint32_t screen = globals::main_screen;
	method_at(c, depth, civ3_form_clear, screen, {0x80000000});
	call_at(c, depth, civ3_prefs_read_setup, {0});
	volumes();
	method_at(c, depth, civ3_replay_clear, globals::replay);
	rc::wr32(c.mem, globals::unknown_0074cf90, rc::rd32(c.mem, globals::unknown_0074cf90) & ~4u);
	call_at(c, depth, civ3_ui_styles_init);
	// The version ("%d.%02d%c") and the remark of Text\version.txt.
	call_at(c, depth, civ3_sprintf,
	        {globals::version_text, globals::str_version_number, rc::rd32(c.mem, globals::version_major),
	         rc::rd32(c.mem, globals::version_minor), u32(int32_t{static_cast<int8_t>(rc::rd8(c.mem, globals::version_letter))})});
	const uint32_t version_file =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(globals::str_version_txt), true).addr;
	if (!call_at(c, depth, civ3_text_open, {version_file, globals::str_remark}) && call_at(c, depth, civ3_text_read_line))
		import_at(c, depth, imports::lstrcpynA, {globals::version_remark, call_at(c, depth, civ3_text_read_field), 0x100});
	method_at(c, depth, civ3_scenario_set_up, globals::scenario);
	call_at(c, depth, civ3_labels_load);
	const NewGame settings = the_new_game(c);
	const uint32_t surface = screen + Form::surface_at;
	const uint32_t music = globals::menu_music, credits_music = globals::credits_music;
	for (;;) {
		rc::wr8(c.mem, globals::loading, 0);
		call_at(c, depth, civ3_close_popups, {0});
		call_at(c, depth, civ3_prefs_read_setup, {0});
		if (!settings.top_menu() && !settings.seed()) settings.top_menu() = 1;
		// The title: its background, the version and remark at the
		// bottom left, and the copyright's four lines under the middle.
		const Sprite title(c, globals::title_background_sprite);
		const auto screen_w = [&] { return Field<int32_t>(c.mem, globals::screen_width).get(); };
		const auto screen_h = [&] { return Field<int32_t>(c.mem, globals::screen_height).get(); };
		the_game(c).is_offline_mp() = 0;
		the_game(c).is_pbem() = 0;
		method_at(c, depth, civ3_sprite_draw, title.addr,
		          {surface, u32((screen_w() - title.width()) / 2), u32((screen_h() - title.height()) / 2), 0});
		const auto style = [&](uint32_t colour) { method_at(c, depth, civ3_surface_set_style0, surface, {colour, none, 2, 2}); };
		style(jgl_format() == 1 ? 0x8000ffff : 0x80007fff);
		rc::wr8(c.mem, globals::version_line, 0);
		copy_str(c, globals::version_line, globals::version_text);
		if (rc::rd8(c.mem, globals::version_remark)) {
			copy_str(c, globals::version_line + u32(std::strlen(ptr(c, globals::version_line))), globals::str_dash);
			copy_str(c, globals::version_line + u32(std::strlen(ptr(c, globals::version_line))), globals::version_remark);
		}
		{
			const int32_t y = screen_h() - 0xd;
			const uint32_t font = method_at(c, depth, civ3_font_table_get, globals::font_table, {0xc, 0});
			method_at(c, depth, civ3_surface_draw_text_at, surface,
			          {font, globals::version_line, 1, u32(y), u32(std::strlen(ptr(c, globals::version_line)))});
		}
		style(jgl_format() == 1 ? 0x8000ffff : 0x80007fff);
		{
			const int32_t x = (screen_w() - title.width()) / 2;
			int32_t y = (screen_h() - title.height()) / 2 + 0x2c3;
			for (const uint32_t line : {labels::copyright_1, labels::copyright_2, labels::copyright_3, labels::copyright_4}) {
				const uint32_t font = method_at(c, depth, civ3_font_table_get, globals::font_table, {0xa, 0});
				y = static_cast<int32_t>(
				    method_at(c, depth, civ3_surface_draw_text_lines, surface, {font, label(line), u32(x), u32(y), 0x400}));
			}
		}
		jgl_format();
		style(0x80000000);
		method_at(c, depth, civ3_window_blit, screen);
		// The choice: a quick start where asked (2), a game being joined
		// [guess] (8), else the menu's.
		int32_t choice;
		if (quick) {
			choice = 2;
			rc::wr8(c.mem, globals::keys_off, 0);
		} else if (rc::rd8(c.mem, globals::mp_join_pending)) {
			choice = 8;
			rc::wr8(c.mem, globals::keys_off, 0);
		} else {
			rc::wr32(c.mem, globals::main_menu_choice, none);
			rc::wr8(c.mem, globals::main_menu_shown, 1);
			rc::wr8(c.mem, globals::keys_off, 0);
			if (settings.preferences() & 8) {
				if (playing(credits_music)) fade(credits_music, 0x7d0);
				call_at(c, depth, civ3_main_menu_music);
				method_at(c, depth, civ3_sound_play, music);
			}
			call_at(c, depth, civ3_main_menu_choose);
			choice = static_cast<int32_t>(rc::rd32(c.mem, globals::main_menu_choice));
			rc::wr8(c.mem, globals::main_menu_shown, 0);
			if (choice < 0 || choice == 10) return end(1);
		}
		settings.top_menu() = choice;
		call_at(c, depth, civ3_prefs_write_setup);
		method_at(c, depth, civ3_domestic_advisor_reset_for_game, globals::domestic_advisor);
		method_at(c, depth, civ3_trade_advisor_reset_for_game, globals::trade_advisor);
		method_at(c, depth, civ3_military_advisor_reset_for_game, globals::military_advisor);
		method_at(c, depth, civ3_foreign_advisor_reset_for_game, globals::foreign_advisor);
		method_at(c, depth, civ3_main_menu_reset_culture, globals::culture_advisor);
		method_at(c, depth, civ3_main_menu_reset_tutorial, globals::tutorial, {0});
		const auto load_default = [&](uint32_t flag) { return method_at(c, depth, civ3_scenario_load_default, globals::scenario, {flag}) != 0; };
		const auto new_game = [&](int32_t mode) { return direct_at<main_menu_new_game>(c, depth, mode); };
		// A scenario's choices (five words of -1) and its load.
		const auto load_scenario = [&](uint32_t choices, uint32_t path, uint32_t flag) {
			for (uint32_t k = 0; k < 5; ++k) rc::wr32(c.mem, choices + 4 * k, none);
			return method_at(c, depth, civ3_scenario_load, globals::scenario, {path, 0, choices, flag}) != 0;
		};
		const auto mp_end = [&] { method_at(c, depth, civ3_mp_host_end, globals::mp_host); };
		const auto close_session = [&] { method_at(c, depth, civ3_mp_session_close, globals::mp_session); };
		const auto leave = [&] { import_at(c, depth, imports::DeleteCriticalSection, {globals::mp_lock}); };
		// One of the network's messages (kicked, cancelled, full, a bad
		// version) in the game's popup.
		const auto message = [&](int32_t r) {
			const uint32_t texts[] = {globals::str_mp_got_kicked, globals::str_mp_game_cancelled, globals::str_mp_game_full,
			                          globals::str_mp_bad_version};
			virtual_at(c, depth, form, Popup::text_slot, {globals::script_path, texts[r - 2], none, 0, 0, 0});
			method_at(c, depth, civ3_popup_show, form, {0, 0});
		};
		// Whether the menu shows again (the choice came back to it), or ends
		// with the game it started.
		bool again = false;
		switch (choice) {
		case 0: again = load_default(1) || new_game(0); break;
		case 1:
			if (grand) {
				construct_game_popup(c, depth, rules_popup);
				virtual_at(c, depth, rules_popup.addr, Popup::text_slot,
				           {globals::script_path, globals::str_choose_default, none, 0, 0, 0});
				const uint32_t r = method_at(c, depth, civ3_popup_show, rules_popup.addr, {0, 0});
				rc::wr8(c.mem, globals::scenario_rules_choice, r ? 2 : 1);
				destroy_game_popup(c, depth, rules_popup);
			}
			again = load_default(1) || new_game(1);
			break;
		case 2: {
			settings.seed() = 0;
			const uint8_t rules = rc::rd8(c.mem, globals::scenario_rules_choice);
			const bool same = rc::rd8(c.mem, globals::scenario_rules_choice + 2) && rules &&
			                  rc::rd8(c.mem, globals::scenario_rules_choice + 1) == rules;
			method_at(c, depth, civ3_message_log_begin_progress, globals::main_gui, {same ? 0x23u : 0x16u, 1, 0});
			again = load_default(0) || new_game(2);
			if (rc::rd8(c.mem, globals::cursor_busy_flag) || method_at(c, depth, civ3_window_shown, globals::cursor_object)) {
				import_at(c, depth, imports::SetCursor, {rc::rd32(c.mem, globals::cursor_handle)});
				rc::wr8(c.mem, globals::cursor_busy_flag, 0);
			}
			method_at(c, depth, civ3_cursor_refresh, globals::cursor_object);
			break;
		}
		case 3:
			again = call_at(c, depth, civ3_load_game_dialog, {0}) != 0;
			if (!again) {
				if (rc::rd32(c.mem, globals::start_pending)) {
					call_at(c, depth, civ3_input_resume);
					the_game(c).flags() = settings.rules();
				}
			} else if (!playing(music)) {
				volumes();
				method_at(c, depth, civ3_sound_play, music);
			}
			break;
		case 4: again = load_scenario(c.esp - 0x2c24, 0, 0) || new_game(3); break;
		case 5: again = load_scenario(c.esp - 0x2bfc, 0, 1) || new_game(3); break;
		case 6:
			if (load_default(0) || method_at(c, depth, civ3_campaign_screen_show, globals::campaign_screen, {1}) != 1 ||
			    !static_cast<uint8_t>(method_at(c, depth, civ3_campaign_chosen, globals::campaign_screen))) {
				again = true;
					break;
			}
			again = load_scenario(c.esp - 0x2c10, globals::campaign_path, 0) || new_game(3);
			break;
		case 7:
			rc::wr8(c.mem, globals::main_menu_shown, 1);
			method_at(c, depth, civ3_main_screen_hall_of_fame, screen);
			rc::wr8(c.mem, globals::main_menu_shown, 0);
			again = true;
			break;
		case 8: {
			// A network game.
			rc::wr8(c.mem, globals::mp_hotseat_chosen, 0);
			rc::wr8(c.mem, globals::mp_email_chosen, 0);
			rc::wr32(c.mem, globals::mp_game_type + 8, 0);
			if (!rc::rd8(c.mem, globals::sound_opened) && prefs_int(globals::str_no_sound, 0)) {
				const uint32_t device = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::window);
				call_at(c, depth, civ3_sound_open_device, {device, 2});
				method_at(c, depth, civ3_sound_set_up, globals::sound_system);
				rc::wr8(c.mem, globals::sound_opened, 1);
			}
			rc::wr32(c.mem, globals::unknown_00b64a00, 0);
			method_at(c, depth, civ3_mp_game_type_reset, globals::mp_game_type, {1});
			method_at(c, depth, civ3_mp_session_reset, globals::mp_session);
			close_session();
			method_at(c, depth, civ3_mp_reset_players, globals::mp_players_state);
			method_at(c, depth, civ3_mp_reset, globals::mp_object);
			load_default(0);
			rc::wr32(c.mem, globals::map_civ_count, mp_setup::slots);
			mp_setup::clear_slots(c);
			rc::wr8(c.mem, globals::mp_lock_held, 1);
			import_at(c, depth, imports::InitializeCriticalSection, {globals::mp_lock});
			if (!rc::rd8(c.mem, globals::mp_join_pending)) {
				// The game's type: on the Internet or a LAN (Location 1, 0),
				// hotseat (3) or by e-mail (4).
				virtual_at(c, depth, form, Popup::text_slot, {globals::script_path, globals::str_mp_choose_gametype, none, 0, 0x40, 0});
				const auto r = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, form, {0, 0}));
				if (r < 0 || r > 3) {
					if (rc::rd32(c.mem, globals::quit_game)) return end(static_cast<int32_t>(rc::rd32(c.mem, globals::quit_game)));
					continue;
				}
				const int32_t location = r == 0 ? 1 : r == 1 ? 0 : -1;
				if (r == 2) {
					rc::wr8(c.mem, globals::mp_hotseat_chosen, 1);
					rc::wr32(c.mem, globals::mp_game_type, 3);
				} else if (r == 3) {
					rc::wr8(c.mem, globals::mp_email_chosen, 1);
					rc::wr32(c.mem, globals::mp_game_type, 4);
				}
				if (location != -1) call_at(c, depth, civ3_prefs_write_int, {globals::str_location, u32(location), 0});
			}
			method_at(c, depth, civ3_mp_host_begin, globals::mp_host, {globals::mp_guid, 0});
			bool bl = true;
			if (rc::rd8(c.mem, globals::mp_join_pending)) {
				// A game being joined [guess]: its address, and the player's
				// names or the session's.
				copy_str(c, globals::mp_session_address, globals::mp_join_address);
				if (rc::rd8(c.mem, globals::mp_join_direct)) {
					close_session();
					call_at(c, depth, civ3_mp_set_names, {globals::mp_join_name, globals::mp_join_address});
					rc::wr32(c.mem, globals::mp_game_type, rc::rd32(c.mem, globals::mp_join_type));
				} else {
					copy_str(c, globals::mp_session_name, globals::mp_join_name);
					rc::wr32(c.mem, globals::mp_session_name_flag, 0);
					rc::wr8(c.mem, globals::mp_session_joining, 1);
				}
				const auto r = static_cast<int32_t>(method_at(c, depth, civ3_mp_session_run, globals::mp_session));
				if (r == 0) {
					mp_end();
					close_session();
				} else if (r == 1) {
					bl = false;
					call_at(c, depth, civ3_mp_setup_screen, {0, u32(prefs_int(globals::str_mp_quick, 0))});
				} else if (r >= 2 && r <= 5) {
					mp_end();
					close_session();
					message(r);
				}
				leave();
				again = bl;
				break;
			}
			// The lobby, or a hotseat or e-mail game's names (the
			// player's net name and "'s_Game" after it).
			for (;;) {
				int32_t lobby;
				if (!rc::rd8(c.mem, globals::mp_email_chosen) && !rc::rd8(c.mem, globals::mp_hotseat_chosen)) {
					lobby = static_cast<int32_t>(method_at(c, depth, civ3_mp_lobby_run, globals::mp_lobby));
				} else {
					const uint32_t game_name = c.esp - 0x2be8, player_name = c.esp - 0x2ae4, fallback = c.esp - 0x29e0;
					rc::wr8(c.mem, game_name, 0);
					rc::wr8(c.mem, player_name, 0);
					rc::wr8(c.mem, fallback, 0);
					copy_str(c, fallback, label(0x5c));
					call_at(c, depth, civ3_prefs_read_string, {globals::str_net_name, fallback, 0});
					copy_str(c, player_name, rc::rd32(c.mem, globals::prefs_value));
					copy_str(c, game_name, player_name);
					rc::wr8(c.mem, globals::temp_str, 0);
					copy_str(c, globals::temp_str, label(0x94));
					copy_str(c, game_name + u32(std::strlen(ptr(c, game_name))), globals::temp_str);
					copy_str(c, globals::mp_session_address, game_name);
					close_session();
					call_at(c, depth, civ3_mp_set_names, {player_name, game_name});
					lobby = 2;
				}
				bl = lobby != 0;
				if (!bl) break;
				// The Internet's (1) or a LAN's (3) through GameSpy, which
				// back to the lobby where it fails; then the session, after
				// which the lobby is done.
				bool connected = true;
				if (lobby == 1 || lobby == 3) {
					bl = static_cast<uint8_t>(method_at(c, depth, civ3_gamespy_connect, globals::gamespy, {lobby == 3 ? 1u : 0u})) != 0;
					connected = bl;
					call_at(c, depth, civ3_gamespy_qr_shutdown, {rc::rd32(c.mem, globals::gamespy_qr)});
				} else {
					rc::wr8(c.mem, globals::mp_session_joining, 0);
				}
				if (!connected) continue;
				const auto r = static_cast<int32_t>(method_at(c, depth, civ3_mp_session_run, globals::mp_session));
				bl = r == 1;
				if (r >= 2 && r <= 5) message(r);
				break;
			}
			mp_setup::clear_slots(c);
			if (the_game(c).is_offline_mp()) {
				if (bl) {
					bl = false;
					mp_end();
					leave();
					again = false;
					break;
				}
			} else if (bl) {
				call_at(c, depth, civ3_mp_setup_screen, {0, u32(prefs_int(globals::str_mp_quick, 0))});
				leave();
				again = false;
				break;
			}
			mp_end();
			leave();
			again = true;
			break;
		}
		case 9:
			if (playing(music)) fade(music, 0x7d0);
			if (settings.preferences() & 8) {
				volumes();
				method_at(c, depth, civ3_sound_play, credits_music);
			}
			method_at(c, depth, civ3_credits_run, globals::credits);
			if (playing(credits_music)) fade(credits_music, 0x7d0);
			again = true;
			break;
		default: break;
		}
		if (!again) {
			if (!rc::rd32(c.mem, globals::quit_game) && (settings.preferences() & 8)) fade(music, 0x1388);
			return end(static_cast<int32_t>(rc::rd32(c.mem, globals::quit_game)));
		}
		if (rc::rd32(c.mem, globals::quit_game)) return end(static_cast<int32_t>(rc::rd32(c.mem, globals::quit_game)));
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(world_setup_load_art, civ3::ui::world_setup_load_art);
CIV3_ADAPTER(world_setup_run, civ3::ui::world_setup_run);
CIV3_ADAPTER(world_setup_mouse_move, civ3::ui::world_setup_mouse_move);
CIV3_ADAPTER(world_setup_left_down, civ3::ui::world_setup_left_down);
CIV3_ADAPTER(world_setup_key, civ3::ui::world_setup_key);
CIV3_ADAPTER(world_setup_command, civ3::ui::world_setup_command);
CIV3_ADAPTER(main_menu_new_game, civ3::ui::main_menu_new_game);
CIV3_ADAPTER(title_load_art, civ3::ui::title_load_art);
CIV3_ADAPTER(game_start, civ3::ui::game_start);
CIV3_ADAPTER(player_setup_load_art, civ3::ui::player_setup_load_art);
