// The player setup screen's life, run and lists (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/text.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/picker.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/player_setup.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/guest/override.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(player_setup_current, player_setup_current, gaddr<PlayerSetup>);

int32_t map_civs() { return civ3::the_map().civ_count(); }
biq::Leader leader_at(int32_t k) {
	return biq::Leader(civ3::the_scenario().leaders().get().plus(k));
}
// Whether the scenario has leaders and one of them is the human's.
bool has_human_leader() { return civ3::the_scenario().leader_count().get() > 0 && civ3::the_scenario().first_human_player().get() > -1; }

// The other players the screen shows: as many as the map has players, of
// the scenario's civilizations less random, but the first.
int32_t players() { return std::min(map_civs(), civ3::the_scenario().civilization_count().get() - 1) - 1; }

bool playable(int32_t civ) {
	return static_cast<uint32_t>(civ3::biq::game_setup::is_playable(civ3::the_scenario().game_setup(), civ)) != 0;
}

Field<int32_t> civ_of(PlayerSetup self, int32_t k) { return self.civs()[k]; }

} // namespace

PlayerSetup player_setup_screen_construct(PlayerSetup self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	civ3::engine::surface_construct(self.leader_surface());
	leader_art_construct(self.leader());
	civ3::engine::sprite_construct(self.background());
	civ3::engine::sprite_construct(self.leader_frame());
	for (const Sprite sprites : {self.description_box()[0], self.custom_leader_buttons()[0]})
		crt::eh_vector_constructor_iterator(sprites.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	for (const Button b : {self.ok_button(), self.back_button(), self.description_button(), self.limits_button()})
		button_construct(b);
	civ3::engine::surface_construct(self.hit_map());
	crt::eh_vector_constructor_iterator(self.pickers()[0].ptr(), PlayerSetupPicker::size, 32, ::civ3::code_of<&::civ3::ui::player_setup_picker_construct>(), civ3::code_of<&civ3::ui::picker_destruct_thunk>());
	self.form().window().vtable() = CIV3_VTABLE(player_setup_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(player_setup_surface_vtable);
	self.free_civs().set(nullptr);
	return self;
}

void player_setup_screen_destruct(PlayerSetup self) {
	self.form().window().vtable() = CIV3_VTABLE(player_setup_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(player_setup_surface_vtable);
	crt::eh_vector_destructor_iterator(self.pickers()[0].ptr(), PlayerSetupPicker::size, 32, civ3::code_of<&civ3::ui::picker_destruct_thunk>());
	civ3::engine::surface_destruct(self.hit_map());
	for (const Button b : {self.limits_button(), self.description_button(), self.back_button(), self.ok_button()})
		button_destruct(b);
	for (const Sprite sprites : {self.custom_leader_buttons()[0], self.description_box()[0]})
		crt::eh_vector_destructor_iterator(sprites.ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	for (const Sprite s : {self.leader_frame(), self.background()}) {
		s.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::engine::sprite_release(s);
	}
	leader_art_destruct(self.leader());
	civ3::engine::surface_destruct(self.leader_surface());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

PlayerSetup player_setup_delete(PlayerSetup self, int32_t flags) {
	player_setup_screen_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

PlayerSetup player_setup_delete_from_surface(Surface surface, int32_t flags) {
	return player_setup_delete(Form::from_surface(surface).as<PlayerSetup>(), flags);
}

PlayerSetupPicker player_setup_picker_construct(PlayerSetupPicker self) {
	civ3::ui::picker_construct(self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(player_setup_picker_vtable);
	return self;
}

int32_t player_setup_screen_run(PlayerSetup self, gaddr<int32_t> civ_out, gaddr<int32_t> civs, gaddr<CustomLeaderLayout> leader, uint8_t new_game) {
	player_setup_current().set(self);
	self.civs().set(civs);
	civ3::bytes_of(self.custom_leader()).copy(::civ3::Bytes(leader), sizeof(CustomLeaderLayout));
	player_setup_load_art(self, new_game);
	window_open(self.as<Window>(), 0u);
	for (const Button b : {self.back_button(), self.ok_button(), self.description_button(), self.limits_button()})
		b.as<::civ3::Window>().open(0);
	civ3::ui::close_popups(false);
	self.as<::civ3::Window>().run_polled(0, ::civ3::code_of<&::civ3::ui::player_setup_animate>(), nullptr);
	player_setup_place_players(self);
	// The choices kept: the difficulty and the aggression, the limits (a
	// turn limit of 1 to 1000, 540 for none) and the victory conditions,
	// the defaults where they are 0, the rules (but 0x20000 in the new
	// game's) and the players' civilizations.
	const Game game = the_game();
	const NewGame settings = the_new_game();
	game.difficulty() = self.difficulty();
	settings.difficulty() = self.difficulty();
	game.aggression() = self.aggression();
	settings.aggression() = self.aggression();
	game.turn_limit() = civ3::clamp_int(self.turn_limit() ? self.turn_limit() : 0x21c, 1, 1000);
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
	if (self.civilization() > civ3::the_scenario().civilization_count().get() || self.civilization() <= 0) self.civilization() = civ3::the_scenario().civilization_count().get();
	deref(civ_out) = self.civilization().get();
	settings.factions()[0] = self.civilization();
	const auto opponents = Bytes(civs).at<int32_t[decltype(settings.factions())::count]>(0);
	for (int32_t k = 1; k < std::min(map_civs(), civ3::the_scenario().civilization_count().get() - 1); ++k)
		settings.factions()[k] = opponents[k - 1].get();
	::civ3::Bytes(leader).copy(civ3::bytes_of(self.custom_leader()), sizeof(CustomLeaderLayout));
	// Its art let go of.
	if (const gaddr<uint8_t> list = self.free_civs().get()) crt::operator_delete(gaddr<void>(list));
	self.free_civs().set(nullptr);
	self.fixed_players() = 0;
	civ3::engine::surface_release(self.hit_map());
	civ3::engine::sprite_release(self.leader_frame());
	for (uint32_t k = 0; k < 3; ++k) civ3::engine::sprite_release(self.description_box()[k]);
	if (self.civilization() != civ3::the_scenario().civilization_count().get()) leader_art_close(self.leader());
	civ3::engine::sprite_release(self.background());
	civ3::engine::form_reset(self.as<civ3::Form>());
	player_setup_current().set(0);
	return self.result() == 0 ? 1 : -1;
}

uint32_t player_setup_animate() {
	const PlayerSetup self = *player_setup_current();
	self.leader_time() = leader_art_draw(self.leader(), self.leader_time().get(), self.leader_surface());
	if (self.civilization() != civ3::the_scenario().civilization_count().get())
		civ3::engine::surface_copy_at(self.leader_surface(), self.form().surface(), 0x19e, 0x19);
	civ3::engine::pump_messages_idle();
	self.as<::civ3::Window>().present();
	return 1;
}

void player_setup_place_players(PlayerSetup self) {
	Field<int32_t> civ = self.civilization();
	// The players moved up over the gaps: the first gap from the front
	// takes the last player from the back, which the scenario swaps too (its
	// players by their numbers, the human leader's skipped).
	int32_t first = 0, last = std::min(map_civs(), civ3::the_scenario().civilization_count().get() - 1) - 2;
	while (first < last) {
		if (civ_of(self, first) != 0)
			while (first < std::min(map_civs(), civ3::the_scenario().civilization_count().get() - 1) - 1 && civ_of(self, first) != 0) ++first;
		while (civ_of(self, last) == 0 && last > 0) --last;
		if (civ_of(self, first) == 0 && civ_of(self, last) != 0) {
			if (last <= first) break;
			civ_of(self, first) = civ_of(self, last).get();
			civ_of(self, last) = 0;
			int32_t a = first + 1, b = last + 1;
			if (has_human_leader()) {
				if (first < civ3::the_scenario().first_human_player().get()) a = first;
				if (last < civ3::the_scenario().first_human_player().get()) b = last;
			}
			civ3::scenario::swap_players(civ3::the_scenario(), a, b);
		}
	}
	if (!has_human_leader()) return;
	const auto humans = [&] {
		int32_t n = 0;
		for (int32_t k = 0; k < civ3::the_scenario().leader_count().get(); ++k)
			if (leader_at(k).human()) ++n;
		return n;
	};
	if (humans() <= 1) return;
	// A random civilization: one of the human leaders', drawn, where any is.
	if (civ == civ3::the_scenario().civilization_count().get()) {
		const uint32_t n = static_cast<uint32_t>(humans()) & 0xffff;
		uint32_t pick = 0;
		if (n) pick = static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(n)) & 0xffff;
		for (int32_t k = 0; k < civ3::the_scenario().leader_count().get() && static_cast<int32_t>(pick) > 0; ++k)
			if (leader_at(k).human()) {
				--pick;
				civ = leader_at(k).civ().get();
			}
	}
	// The leader of the player's civilization made the first, and the
	// others' civilizations theirs.
	if (leader_at(0).civ() == civ) return;
	for (int32_t k = 1; k < civ3::the_scenario().leader_count().get(); ++k)
		if (leader_at(k).civ() == civ) {
			civ3::scenario::swap_players(civ3::the_scenario(), 0, k);
			break;
		}
	for (int32_t k = 1; k < civ3::the_scenario().leader_count().get(); ++k) civ_of(self, k - 1) = leader_at(k).civ().get();
}

void player_setup_list_civs(PlayerSetup self, uint8_t new_game) {
	const NewGame settings = the_new_game();
	uint32_t taken = self.civilization() != civ3::the_scenario().civilization_count().get() && self.civilization() != 0 ? civ3::bit(self.civilization()) : 0;
	for (int32_t k = 0; k < players(); ++k) {
		if (civ_of(self, k) != -1) continue;
		const int32_t v = new_game ? settings.final_civs()[1 + static_cast<uint32_t>(k)].get() : settings.factions()[1 + static_cast<uint32_t>(k)].get();
		const int32_t count = civ3::the_scenario().civilization_count().get();
		if (v == 0 || v == count) {
			civ_of(self, k) = v;
		} else if (v >= 0 && v <= count && playable(v) && !(taken & civ3::bit(v))) {
			civ_of(self, k) = v;
			if (civ_of(self, k) != civ3::the_scenario().civilization_count().get() && civ_of(self, k) != 0) taken |= civ3::bit(civ_of(self, k));
		} else if (k >= 7 && !game::has_setup_kind(the_game(), uint8_t{2})) {
			civ_of(self, k) = 0;
		} else {
			civ_of(self, k) = civ3::the_scenario().civilization_count().get();
		}
	}
}

void player_setup_make_civ_list(PlayerSetup self) {
	const uint32_t n = static_cast<uint32_t>(civ3::the_scenario().civilization_count().get() + 1);
	const gaddr<void> list = crt::operator_new(n);
	self.free_civs().set(list.as<uint8_t>());
	::civ3::Bytes(list).fill(1, n);
	for (int32_t k = 0; k < civ3::the_scenario().leader_count().get(); ++k) {
		const biq::Leader l = leader_at(k);
		if (!l.human() && l.civ() > -1) self.free_civs()[l.civ().get()].set(0);
	}
	const int32_t civ = self.civilization();
	const bool kept = (civ == civ3::the_scenario().civilization_count().get() || playable(civ)) &&
	                  !(has_human_leader() && self.free_civs().get() &&
	                    !self.free_civs()[civ].get());
	if (!kept) self.civilization() = civ3::the_scenario().civilization_count().get();
}

void player_setup_count_civs(PlayerSetup self) {
	uint32_t leaders_civs = 0;
	for (int32_t k = 0; k < civ3::the_scenario().leader_count().get(); ++k)
		if (const int32_t v = leader_at(k).civ(); v > -1) leaders_civs |= civ3::bit(v);
	for (int32_t k = 0; k < players(); ++k) {
		const int32_t v = leader_at(k < civ3::the_scenario().first_human_player().get() ? k : k + 1).civ();
		if (v == -3) {
			const int32_t own = civ_of(self, k);
			if (own == 0 || (leaders_civs & civ3::bit(own)) || !playable(own)) civ_of(self, k) = civ3::the_scenario().civilization_count().get();
			continue;
		}
		civ_of(self, k) = v == -2 ? civ3::the_scenario().civilization_count().get() : v;
		self.fixed_players() = self.fixed_players() | civ3::bit(k);
	}
}

void player_setup_read_rules(PlayerSetup self) {
	const biq::GameSetup rules_of = civ3::the_scenario().game_setup();
	const uint32_t settings = the_new_game().rules();
	if (rules_of.default_victory_conditions() && rules_of.use_default_rules()) {
		self.rules() = settings;
		self.rules() = settings & ~0x20000u;
	} else {
		self.rules() = 0;
		const uint32_t low = (rules_of.default_victory_conditions() ? settings : rules_of.rules().get()) & 0x1001f;
		self.rules() = low;
		self.rules() = ((rules_of.use_default_rules() ? the_new_game().rules().get() : rules_of.rules().get()) & 0x6ffe0) | low;
	}
	const int32_t victory[] = {
		rules_of.victory_point_limit(), rules_of.city_elimination_count(), rules_of.one_city_culture_win_limit(),
		rules_of.all_cities_culture_win_limit(), rules_of.domination_terrain_percent(), rules_of.domination_population_percent(),
		rules_of.wonder_vp(), rules_of.defeating_unit_vp(), rules_of.advancement_vp(), rules_of.city_conquest_vp(),
		rules_of.victory_location_vp(), rules_of.capture_special_unit_vp(), rules_of.gold_for_capture(),
	};
	for (uint32_t k = 0; k < self.victory().count; ++k) self.victory()[k] = victory[k];
}

void player_setup_fill_lists(PlayerSetup self) {
	const int32_t n = players();
	if (n > 0) {
		// Columns of up to eight, each as wide as 0x111 shares out, its rows
		// as high as 0x140 shares out.
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		const int32_t width = 0x111 / columns, row = 0x140 / per_column;
		for (int32_t k = 0; k < n; ++k) {
			const PlayerSetupPicker p = self.pickers()[k];
			const int32_t x = k / per_column * width + 0x295, y = k % per_column * row + 0x77;
			const auto add = [&](gaddr<const char> text, int32_t value) {
				civ3::ui::picker_add(p.picker(), text, value);
			};
			const auto none = [&] { add(civ3::labels::get(0x354), 0); };
			const auto random = [&] { add(civ3::labels::get(0x884), civ3::the_scenario().civilization_count().get()); };
			const int32_t v = civ_of(self, k);
			// Its own civilization first (none, random or its name), then random
			// and none.
			if (v == 0) {
				none();
				random();
			} else if (v == civ3::the_scenario().civilization_count().get()) {
				random();
				none();
			} else {
				// Its name and random, or random alone past the scenario's.
				if (v < civ3::the_scenario().civilization_count().get()) {
					const biq::Civilization record = civ3::the_scenario().civilizations()[v];
					add(record.get_name(), v);
				}
				random();
			}
			p.width() = width;
			p.player() = k;
			p.screen() = self;
			p.x() = x;
			p.y() = y;
			p.height() = 100;
			civ3::ui::picker_create(p.picker(), x, y, width, 100, self.as<civ3::Window>(), 0);
			// The drop list's row area, by its vbtable's third entry.
			const ListBoxBase font_list = p.picker().drop().box().base();
			const DrawingFont list_font = civ3::ui::font_get(0xe, 0);
			ui::list_part_set_fonts(font_list, list_font, civ3::DrawingFont::none(), civ3::DrawingFont::none());
			const Surface font_surface = p.picker().field().form().surface();
			const DrawingFont main_font = civ3::ui::font_get(0xe, 0);
			engine::surface_set_font(font_surface, main_font, DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
			civ3::ui::picker_reset(p.as<civ3::Picker>());
			if (has_human_leader() && (self.fixed_players() & civ3::bit(k))) {
				civ3::ui::picker_enable(p.as<civ3::Picker>(), 0);
				civ3::ui::picker_field_close(p.picker());
			}
		}
	}
	self.open_picker() = -1;
}

} // namespace civ3::ui

