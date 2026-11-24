// The player setup screen's life, run and lists (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/player_setup.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/guest/override.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_enable);
CIV3_HAND_WRITTEN(picker_field_close);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(pump_messages_idle);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(scenario_swap_players);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_civilization_count); }
int32_t map_civs(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::map_civ_count); }
int32_t leader_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_leader_count); }
int32_t human_leader(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_human_leader); }
biq::Leader leader_at(rc::Cpu& c, int32_t k) {
	return biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) + sizeof(biq::LeaderLayout) * u32(k));
}
// Whether the scenario has leaders and one of them is the human's.
bool has_human_leader(const rc::Cpu& c) { return leader_count(c) > 0 && human_leader(c) > -1; }

// The other players the screen shows: as many as the map has players, of
// the scenario's civilizations less random, but the first.
int32_t players(const rc::Cpu& c) { return std::min(map_civs(c), civ_count(c) - 1) - 1; }

bool playable(rc::Cpu& c, int32_t civ) {
	return call_method(c, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)}) != 0;
}

Field<int32_t> civ_of(PlayerSetup self, int32_t k) { return self.civs()[u32(k)]; }

uint32_t bit(int32_t k) { return 1u << (u32(k) & 31); }

uint32_t label(rc::Cpu& c, uint32_t offset) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                   {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

} // namespace

PlayerSetup player_setup_screen_construct(rc::Cpu& c, PlayerSetup self) {
	call_method(c, civ3_form_construct, self.addr);
	call_method(c, civ3_surface_construct, self.leader_surface().addr);
	direct<leader_art_construct>(c, self.leader());
	call_method(c, civ3_sprite_construct, self.background().addr);
	call_method(c, civ3_sprite_construct, self.leader_frame().addr);
	for (const uint32_t sprites : {self.description_box()[0].addr, self.custom_leader_buttons()[0].addr})
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, entries::sprite_construct,
		                                            entries::sprite_destruct);
	for (const Button b : {self.ok_button(), self.back_button(), self.description_button(), self.limits_button()})
		direct<button_construct>(c, b);
	call_method(c, civ3_surface_construct, self.hit_map().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), PlayerSetupPicker::size, 32,
	                                            entries::player_setup_picker_construct, entries::picker_destruct_thunk);
	self.form().window().vtable() = globals::player_setup_vtable;
	self.form().surface().vtable() = globals::player_setup_surface_vtable;
	self.free_civs().set(0);
	return self;
}

void player_setup_screen_destruct(rc::Cpu& c, PlayerSetup self) {
	self.form().window().vtable() = globals::player_setup_vtable;
	self.form().surface().vtable() = globals::player_setup_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), PlayerSetupPicker::size, 32,
	                                           entries::picker_destruct_thunk);
	call_method(c, civ3_surface_destruct, self.hit_map().addr);
	for (const Button b : {self.limits_button(), self.description_button(), self.back_button(), self.ok_button()})
		destruct_popup_button<Inline::once>(c, 0, b);
	for (const uint32_t sprites : {self.custom_leader_buttons()[0].addr, self.description_box()[0].addr})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, entries::sprite_destruct);
	for (const Sprite s : {self.leader_frame(), self.background()}) {
		s.vtable() = globals::sprite_vtable;
		call_method(c, civ3_sprite_release, s.addr);
	}
	direct<leader_art_destruct>(c, self.leader());
	call_method(c, civ3_surface_destruct, self.leader_surface().addr);
	call_method(c, civ3_form_destruct, self.addr);
}

uint32_t player_setup_delete(rc::Cpu& c, PlayerSetup self, int32_t flags) {
	direct<player_setup_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t player_setup_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<player_setup_delete>(c, PlayerSetup(c, surface - Form::surface_at), flags);
}

PlayerSetupPicker player_setup_picker_construct(rc::Cpu& c, PlayerSetupPicker self) {
	call_method(c, civ3_picker_construct, self.addr);
	self.picker().vtable() = globals::player_setup_picker_vtable;
	return self;
}

int32_t player_setup_screen_run(rc::Cpu& c, PlayerSetup self, gaddr<int32_t> civ_out, gaddr<int32_t> civs,
                                gaddr<CustomLeaderLayout> leader, uint8_t new_game) {
	Field<uint32_t>(c.mem, globals::player_setup_current) = self.addr;
	self.civs().set(civs.addr);
	civ3::guest_copy(c, self.custom_leader().addr, leader.addr, sizeof(CustomLeaderLayout));
	direct<player_setup_load_art>(c, self.addr, new_game);
	direct<window_open>(c, Window(c, self.addr), 0u);
	for (const Button b : {self.back_button(), self.ok_button(), self.description_button(), self.limits_button()})
		call_virtual(c, b.addr, Window::open_slot, {0});
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run_slot, {0, entries::player_setup_animate, 0});
	direct<player_setup_place_players>(c, self);
	// The choices kept: the difficulty and the aggression, the limits (a
	// turn limit of 1 to 1000, 540 for none) and the victory conditions,
	// the defaults where they are 0, the rules (but 0x20000 in the new
	// game's) and the players' civilizations.
	const Game game = the_game(c);
	const NewGame settings = the_new_game(c);
	game.difficulty() = self.difficulty();
	settings.difficulty() = self.difficulty();
	game.aggression() = self.aggression();
	settings.aggression() = self.aggression();
	game.turn_limit() = static_cast<int32_t>(call(c, civ3_clamp_int, {u32(self.turn_limit() ? self.turn_limit() : 0x21c), 1, 1000}));
	const auto or_else = [](int32_t v, int32_t fallback) { return v ? v : fallback; };
	game.victory_point_limit() = or_else(self.victory()[0], 50000);
	game.unknown_340()[0] = or_else(self.victory()[1], 1);
	game.unknown_340()[1] = or_else(self.victory()[2], 20000);
	game.unknown_340()[2] = or_else(self.victory()[3], 100000);
	game.unknown_340()[3] = or_else(self.victory()[4], 0x42);
	game.unknown_340()[4] = or_else(self.victory()[5], 0x42);
	for (uint32_t k = 5; k < 11; ++k) game.unknown_340()[k] = self.victory()[1 + k];
	game.gold_for_capture() = self.victory()[12];
	game.flags() = 0;
	game.flags() = self.rules();
	settings.rules() = self.rules() & ~0x20000u;
	if (self.civilization() > civ_count(c) || self.civilization() <= 0) self.civilization() = civ_count(c);
	Field<int32_t>(c.mem, civ_out.addr) = self.civilization();
	settings.factions()[0] = self.civilization();
	for (int32_t k = 1; k < std::min(map_civs(c), civ_count(c) - 1); ++k)
		settings.factions()[u32(k)] = Field<int32_t>(c.mem, civs.addr + 4 * u32(k - 1));
	civ3::guest_copy(c, leader.addr, self.custom_leader().addr, sizeof(CustomLeaderLayout));
	// Its art let go of.
	if (const uint32_t list = self.free_civs().get()) direct<crt::operator_delete>(c, gaddr<void>(list));
	self.free_civs().set(0);
	self.fixed_players() = 0;
	call_method(c, civ3_surface_release, self.hit_map().addr);
	call_method(c, civ3_sprite_release, self.leader_frame().addr);
	for (uint32_t k = 0; k < 3; ++k) call_method(c, civ3_sprite_release, self.description_box()[k].addr);
	if (self.civilization() != civ_count(c)) direct<leader_art_close>(c, self.leader());
	call_method(c, civ3_sprite_release, self.background().addr);
	call_method(c, civ3_form_reset, self.addr);
	Field<uint32_t>(c.mem, globals::player_setup_current) = 0;
	return self.result() == 0 ? 1 : -1;
}

uint32_t player_setup_animate(rc::Cpu& c) {
	const PlayerSetup self(c, rc::rd32(c.mem, globals::player_setup_current));
	self.leader_time() = direct<leader_art_draw>(c, self.leader(), self.leader_time().get(), self.leader_surface().addr);
	if (self.civilization() != civ_count(c))
		call_method(c, civ3_surface_copy_at, self.leader_surface().addr, {self.addr + Form::surface_at, 0x19e, 0x19});
	call(c, civ3_pump_messages_idle);
	call_virtual(c, self.addr, Window::present_slot);
	return 1;
}

void player_setup_place_players(rc::Cpu& c, PlayerSetup self) {
	Field<int32_t> civ = self.civilization();
	// The players moved up over the gaps: the first gap from the front
	// takes the last player from the back, which the scenario swaps too (its
	// players by their numbers, the human leader's skipped).
	int32_t first = 0, last = std::min(map_civs(c), civ_count(c) - 1) - 2;
	while (first < last) {
		if (civ_of(self, first) != 0)
			while (first < std::min(map_civs(c), civ_count(c) - 1) - 1 && civ_of(self, first) != 0) ++first;
		while (civ_of(self, last) == 0 && last > 0) --last;
		if (civ_of(self, first) == 0 && civ_of(self, last) != 0) {
			if (last <= first) break;
			civ_of(self, first) = civ_of(self, last).get();
			civ_of(self, last) = 0;
			int32_t a = first + 1, b = last + 1;
			if (has_human_leader(c)) {
				if (first < human_leader(c)) a = first;
				if (last < human_leader(c)) b = last;
			}
			call_method(c, civ3_scenario_swap_players, globals::scenario, {u32(a), u32(b)});
		}
	}
	if (!has_human_leader(c)) return;
	const auto humans = [&] {
		int32_t n = 0;
		for (int32_t k = 0; k < leader_count(c); ++k)
			if (leader_at(c, k).human()) ++n;
		return n;
	};
	if (humans() <= 1) return;
	// A random civilization: one of the human leaders', drawn, where any is.
	if (civ == civ_count(c)) {
		const uint32_t n = u32(humans()) & 0xffff;
		uint32_t pick = 0;
		if (n) pick = u32(static_cast<int32_t>(call(c, civ3_rand)) % static_cast<int32_t>(n)) & 0xffff;
		for (int32_t k = 0; k < leader_count(c) && static_cast<int32_t>(pick) > 0; ++k)
			if (leader_at(c, k).human()) {
				--pick;
				civ = leader_at(c, k).civ().get();
			}
	}
	// The leader of the player's civilization made the first, and the
	// others' civilizations theirs.
	if (leader_at(c, 0).civ() == civ) return;
	for (int32_t k = 1; k < leader_count(c); ++k)
		if (leader_at(c, k).civ() == civ) {
			call_method(c, civ3_scenario_swap_players, globals::scenario, {0, u32(k)});
			break;
		}
	for (int32_t k = 1; k < leader_count(c); ++k) civ_of(self, k - 1) = leader_at(c, k).civ().get();
}

void player_setup_list_civs(rc::Cpu& c, PlayerSetup self, uint8_t new_game) {
	const NewGame settings = the_new_game(c);
	uint32_t taken = self.civilization() != civ_count(c) && self.civilization() != 0 ? bit(self.civilization()) : 0;
	for (int32_t k = 0; k < players(c); ++k) {
		if (civ_of(self, k) != -1) continue;
		const int32_t v = new_game ? settings.final_civs()[1 + u32(k)].get() : settings.factions()[1 + u32(k)].get();
		const int32_t count = civ_count(c);
		if (v == 0 || v == count) {
			civ_of(self, k) = v;
		} else if (v >= 0 && v <= count && playable(c, v) && !(taken & bit(v))) {
			civ_of(self, k) = v;
			if (civ_of(self, k) != civ_count(c) && civ_of(self, k) != 0) taken |= bit(civ_of(self, k));
		} else if (k >= 7 && !direct<game::has_setup_kind>(c, the_game(c), uint8_t{2})) {
			civ_of(self, k) = 0;
		} else {
			civ_of(self, k) = civ_count(c);
		}
	}
}

void player_setup_make_civ_list(rc::Cpu& c, PlayerSetup self) {
	const uint32_t n = u32(civ_count(c) + 1);
	const uint32_t list = direct<crt::operator_new>(c, n).addr;
	self.free_civs().set(list);
	civ3::guest_fill(c, list, 1, n);
	for (int32_t k = 0; k < leader_count(c); ++k) {
		const biq::Leader l = leader_at(c, k);
		if (!l.human() && l.civ() > -1) rc::wr8(c.mem, self.free_civs().get() + u32(l.civ().get()), 0);
	}
	const int32_t civ = self.civilization();
	const bool kept = (civ == civ_count(c) || playable(c, civ)) &&
	                  !(has_human_leader(c) && self.free_civs().get() &&
	                    !rc::rd8(c.mem, self.free_civs().get() + u32(civ)));
	if (!kept) self.civilization() = civ_count(c);
}

void player_setup_count_civs(rc::Cpu& c, PlayerSetup self) {
	uint32_t leaders_civs = 0;
	for (int32_t k = 0; k < leader_count(c); ++k)
		if (const int32_t v = leader_at(c, k).civ(); v > -1) leaders_civs |= bit(v);
	for (int32_t k = 0; k < players(c); ++k) {
		const int32_t v = leader_at(c, k < human_leader(c) ? k : k + 1).civ();
		if (v == -3) {
			const int32_t own = civ_of(self, k);
			if (own == 0 || (leaders_civs & bit(own)) || !playable(c, own)) civ_of(self, k) = civ_count(c);
			continue;
		}
		civ_of(self, k) = v == -2 ? civ_count(c) : v;
		self.fixed_players() = self.fixed_players() | bit(k);
	}
}

void player_setup_read_rules(rc::Cpu& c, PlayerSetup self) {
	const uint32_t setup = globals::game_setup;
	const biq::GameSetup rules_of(c, setup);
	const uint32_t settings = the_new_game(c).rules();
	if (rules_of.default_victory_conditions() && rules_of.use_default_rules()) {
		self.rules() = settings;
		self.rules() = settings & ~0x20000u;
	} else {
		self.rules() = 0;
		const uint32_t low = (rules_of.default_victory_conditions() ? settings : rules_of.rules().get()) & 0x1001f;
		self.rules() = low;
		self.rules() = ((rules_of.use_default_rules() ? the_new_game(c).rules().get() : rules_of.rules().get()) & 0x6ffe0) | low;
	}
	for (uint32_t k = 0; k < 13; ++k)
		self.victory()[k] = Field<int32_t>(c.mem, setup + offsetof(biq::GameSetupLayout, victory_point_limit) + 4 * k).get();
}

void player_setup_fill_lists(rc::Cpu& c, PlayerSetup self) {
	const int32_t n = players(c);
	if (n > 0) {
		// Columns of up to eight, each as wide as 0x111 shares out, its rows
		// as high as 0x140 shares out.
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		const int32_t width = 0x111 / columns, row = 0x140 / per_column;
		for (int32_t k = 0; k < n; ++k) {
			const PlayerSetupPicker p = self.pickers()[u32(k)];
			const int32_t x = k / per_column * width + 0x295, y = k % per_column * row + 0x77;
			const auto add = [&](uint32_t text, int32_t value) {
				call_method(c, civ3_picker_add, p.addr, {text, u32(value)});
			};
			const auto none = [&] { add(label(c, 0x354), 0); };
			const auto random = [&] { add(label(c, 0x884), civ_count(c)); };
			const int32_t v = civ_of(self, k);
			// Its own civilization first (none, random or its name), then random
			// and none.
			if (v == 0) {
				none();
				random();
			} else if (v == civ_count(c)) {
				random();
				none();
			} else {
				// Its name and random, or random alone past the scenario's.
				if (v < civ_count(c)) {
					const uint32_t record = rc::rd32(c.mem, globals::scenario_civilizations) + 0x974 * u32(v);
					add(call_virtual(c, record, 0xc), v);
				}
				random();
			}
			p.width() = width;
			p.player() = k;
			p.screen() = self.addr;
			p.x() = x;
			p.y() = y;
			p.height() = 100;
			call_method(c, civ3_picker_create, p.addr, {u32(x), u32(y), u32(width), 100, self.addr, 0});
			// The drop list's form, by its vbtable's third entry.
			const uint32_t vbptr = p.addr + Picker::drop_list_vbptr;
			const uint32_t form = vbptr + rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + 8);
			call_method(c, civ3_window_set_font, form, {call(c, civ3_font_get, {0xe, 0, 0}), 0, 0});
			call_method(c, civ3_surface_set_font, p.addr + 0x23d0, {call(c, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
			call_method(c, civ3_picker_reset, p.addr);
			if (has_human_leader(c) && (self.fixed_players() & bit(k))) {
				call_method(c, civ3_picker_enable, p.addr, {0});
				call_method(c, civ3_picker_field_close, p.addr);
			}
		}
	}
	self.open_picker() = -1;
}

} // namespace civ3::ui

CIV3_ADAPTER(player_setup_screen_construct, civ3::ui::player_setup_screen_construct);
CIV3_ADAPTER(player_setup_screen_destruct, civ3::ui::player_setup_screen_destruct);
CIV3_ADAPTER(player_setup_delete, civ3::ui::player_setup_delete);
CIV3_ADAPTER(player_setup_delete_from_surface, civ3::ui::player_setup_delete_from_surface);
CIV3_ADAPTER(player_setup_picker_construct, civ3::ui::player_setup_picker_construct);
CIV3_ADAPTER(player_setup_screen_run, civ3::ui::player_setup_screen_run);
CIV3_ADAPTER(player_setup_animate, civ3::ui::player_setup_animate);
CIV3_ADAPTER(player_setup_place_players, civ3::ui::player_setup_place_players);
CIV3_ADAPTER(player_setup_list_civs, civ3::ui::player_setup_list_civs);
CIV3_ADAPTER(player_setup_make_civ_list, civ3::ui::player_setup_make_civ_list);
CIV3_ADAPTER(player_setup_count_civs, civ3::ui::player_setup_count_civs);
CIV3_ADAPTER(player_setup_read_rules, civ3::ui::player_setup_read_rules);
CIV3_ADAPTER(player_setup_fill_lists, civ3::ui::player_setup_fill_lists);
