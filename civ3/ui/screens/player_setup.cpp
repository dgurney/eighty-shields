// The player setup screen's life, run and lists (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/guest/global.h"
#include "civ3/engine/text.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/picker.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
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
#include "civ3/raw.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(player_setup_current, player_setup_current, PlayerSetup*);

int32_t map_civs() { return civ3::the_map().civ_count; }
biq::Leader* leader_at(int32_t k) {
	return (civ3::the_scenario().leaders + k);
}
// Whether the scenario has leaders and one of them is the human's.
bool has_human_leader() { return civ3::the_scenario().leader_count > 0 && civ3::the_scenario().first_human_player > -1; }

// The other players the screen shows: as many as the map has players, of
// the scenario's civilizations less random, but the first.
int32_t players() { return std::min(map_civs(), civ3::the_scenario().civilization_count - 1) - 1; }

bool playable(int32_t civ) {
	return static_cast<uint32_t>(civ3::the_scenario().game_setup.is_playable(civ)) != 0;
}

int32_t& civ_of(PlayerSetup* self, int32_t k) { return self->civs[k]; }

} // namespace

PlayerSetup* player_setup_screen_construct(PlayerSetup* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	civ3::engine::surface_construct(&self->leader_surface);
	leader_art_construct(&self->leader);
	civ3::engine::sprite_construct(&self->background);
	civ3::engine::sprite_construct(&self->leader_frame);
	for (Sprite* sprites : {&self->description_box[0], &self->custom_leader_buttons[0]})
		crt::eh_vector_constructor_iterator(sprites, Sprite::size, 3, &::civ3::engine::sprite_construct, &::civ3::engine::sprite_destruct);
	for (Button* b : {&self->ok_button, &self->back_button, &self->description_button, &self->limits_button})
		button_construct(b);
	civ3::engine::surface_construct(&self->hit_map);
	crt::eh_vector_constructor_iterator(&self->pickers[0], PlayerSetupPicker::size, 32, &::civ3::ui::player_setup_picker_construct, &civ3::ui::picker_destruct_thunk);
	new (self) civ3::PlayerSetup;
	self->free_civs = nullptr;
	return self;
}

} // namespace civ3::ui

void civ3::PlayerSetup::destruct() {
	PlayerSetup* self = this;
	new (self) civ3::PlayerSetup;
	crt::eh_vector_destructor_iterator(&self->pickers[0], PlayerSetupPicker::size, 32, &civ3::ui::picker_destruct_thunk);
	civ3::engine::surface_destruct(&self->hit_map);
	for (Button* b : {&self->limits_button, &self->description_button, &self->back_button, &self->ok_button})
		ui::button_destruct(b);
	for (Sprite* sprites : {&self->custom_leader_buttons[0], &self->description_box[0]})
		crt::eh_vector_destructor_iterator(sprites, Sprite::size, 3, &::civ3::engine::sprite_destruct);
	for (Sprite* s : {&self->leader_frame, &self->background}) {
		civ3::engine::sprite_release(s);
	}
	self->leader.destruct();
	civ3::engine::surface_destruct(&self->leader_surface);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::PlayerSetup::delete_instance(uint32_t a0) {
	PlayerSetup* self = this;
	int32_t flags = static_cast<int32_t>(a0);
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::PlayerSetup::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<PlayerSetup*>(Form::from_surface(surface))->PlayerSetup::delete_instance(a0);
}

namespace civ3::ui {

PlayerSetupPicker* player_setup_picker_construct(PlayerSetupPicker* self) {
	civ3::ui::picker_construct(static_cast<civ3::Picker*>(self));
	new (self) PlayerSetupPicker;
	return self;
}

} // namespace civ3::ui

int32_t civ3::PlayerSetup::run_setup(int32_t* civ_out, int32_t* civs, CustomLeader* leader, uint8_t new_game) {
	PlayerSetup* self = this;
	ui::player_setup_current() = self;
	self->civs = civs;
	std::memmove(raw_bytes(&self->custom_leader), raw_bytes(leader), sizeof(CustomLeader));
	self->load_art(new_game);
	ui::window_open(static_cast<Window*>(self), 0u);
	for (Button* b : {&self->back_button, &self->ok_button, &self->description_button, &self->limits_button})
		static_cast<::civ3::Window*>(b)->open(0);
	civ3::ui::close_popups(false);
	static_cast<::civ3::Window*>(self)->run_polled(0, &::civ3::ui::player_setup_animate, nullptr);
	self->place_players();
	// The choices kept: the difficulty and the aggression, the limits (a
	// turn limit of 1 to 1000, 540 for none) and the victory conditions,
	// the defaults where they are 0, the rules (but 0x20000 in the new
	// game's) and the players' civilizations.
	Game* game = &the_game();
	NewGame* settings = &the_new_game();
	game->difficulty = self->difficulty;
	settings->difficulty = self->difficulty;
	game->aggression = self->aggression;
	settings->aggression = self->aggression;
	game->turn_limit = civ3::clamp_int(self->turn_limit ? self->turn_limit : 0x21c, 1, 1000);
	const auto or_else = [](int32_t v, int32_t fallback) { return v ? v : fallback; };
	game->victory_point_limit = or_else(self->victory[0], 50000);
	game->unknown_340[0] = or_else(self->victory[1], 1);
	game->unknown_340[1] = or_else(self->victory[2], 20000);
	game->unknown_340[2] = or_else(self->victory[3], 100000);
	game->unknown_340[3] = or_else(self->victory[4], 0x42);
	game->unknown_340[4] = or_else(self->victory[5], 0x42);
	for (uint32_t k = 5; k < 11; ++k) game->unknown_340[k] = self->victory[static_cast<int32_t>(1 + k)];
	game->gold_for_capture = self->victory[12];
	game->flags = 0;
	game->flags = self->rules;
	settings->rules = self->rules & ~0x20000u;
	if (self->civilization > civ3::the_scenario().civilization_count || self->civilization <= 0) self->civilization = civ3::the_scenario().civilization_count;
	(*civ_out) = self->civilization;
	settings->factions[0] = self->civilization;
	for (int32_t k = 1; k < std::min(ui::map_civs(), civ3::the_scenario().civilization_count - 1); ++k)
		settings->factions[k] = civs[k - 1];
	std::memmove(raw_bytes(leader), raw_bytes(&self->custom_leader), sizeof(CustomLeader));
	// Its art let go of.
	if (uint8_t* const list = self->free_civs) crt::operator_delete(static_cast<void*>(list));
	self->free_civs = nullptr;
	self->fixed_players = 0;
	civ3::engine::surface_release(&self->hit_map);
	civ3::engine::sprite_release(&self->leader_frame);
	for (uint32_t k = 0; k < 3; ++k) civ3::engine::sprite_release(&self->description_box[k]);
	if (self->civilization != civ3::the_scenario().civilization_count) self->leader.close();
	civ3::engine::sprite_release(&self->background);
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
	ui::player_setup_current() = 0;
	return self->result == 0 ? 1 : -1;
}

namespace civ3::ui {

uint32_t player_setup_animate() {
	PlayerSetup* self = player_setup_current();
	self->leader_time = self->leader.draw(self->leader_time, &self->leader_surface);
	if (self->civilization != civ3::the_scenario().civilization_count)
		civ3::engine::surface_copy_at(&self->leader_surface, self, 0x19e, 0x19);
	civ3::engine::pump_messages_idle();
	static_cast<::civ3::Window*>(self)->present();
	return 1;
}

} // namespace civ3::ui

void civ3::PlayerSetup::place_players() {
	PlayerSetup* self = this;
	int32_t& civ = self->civilization;
	// The players moved up over the gaps: the first gap from the front
	// takes the last player from the back, which the scenario swaps too (its
	// players by their numbers, the human leader's skipped).
	int32_t first = 0, last = std::min(ui::map_civs(), civ3::the_scenario().civilization_count - 1) - 2;
	while (first < last) {
		if (ui::civ_of(self, first) != 0)
			while (first < std::min(ui::map_civs(), civ3::the_scenario().civilization_count - 1) - 1 && ui::civ_of(self, first) != 0) ++first;
		while (ui::civ_of(self, last) == 0 && last > 0) --last;
		if (ui::civ_of(self, first) == 0 && ui::civ_of(self, last) != 0) {
			if (last <= first) break;
			ui::civ_of(self, first) = ui::civ_of(self, last);
			ui::civ_of(self, last) = 0;
			int32_t a = first + 1, b = last + 1;
			if (ui::has_human_leader()) {
				if (first < civ3::the_scenario().first_human_player) a = first;
				if (last < civ3::the_scenario().first_human_player) b = last;
			}
			civ3::the_scenario().swap_players(a, b);
		}
	}
	if (!ui::has_human_leader()) return;
	const auto humans = [&] {
		int32_t n = 0;
		for (int32_t k = 0; k < civ3::the_scenario().leader_count; ++k)
			if (ui::leader_at(k)->human) ++n;
		return n;
	};
	if (humans() <= 1) return;
	// A random civilization: one of the human leaders', drawn, where any is.
	if (civ == civ3::the_scenario().civilization_count) {
		const uint32_t n = static_cast<uint32_t>(humans()) & 0xffff;
		uint32_t pick = 0;
		if (n) pick = static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(n)) & 0xffff;
		for (int32_t k = 0; k < civ3::the_scenario().leader_count && static_cast<int32_t>(pick) > 0; ++k)
			if (ui::leader_at(k)->human) {
				--pick;
				civ = ui::leader_at(k)->civ;
			}
	}
	// The leader of the player's civilization made the first, and the
	// others' civilizations theirs.
	if (ui::leader_at(0)->civ == civ) return;
	for (int32_t k = 1; k < civ3::the_scenario().leader_count; ++k)
		if (ui::leader_at(k)->civ == civ) {
			civ3::the_scenario().swap_players(0, k);
			break;
		}
	for (int32_t k = 1; k < civ3::the_scenario().leader_count; ++k) ui::civ_of(self, k - 1) = ui::leader_at(k)->civ;
}

void civ3::PlayerSetup::list_civs(uint8_t new_game) {
	PlayerSetup* self = this;
	NewGame* settings = &the_new_game();
	uint32_t taken = self->civilization != civ3::the_scenario().civilization_count && self->civilization != 0 ? civ3::bit(self->civilization) : 0;
	for (int32_t k = 0; k < ui::players(); ++k) {
		if (ui::civ_of(self, k) != -1) continue;
		const int32_t v = new_game ? settings->final_civs[static_cast<int32_t>(1 + static_cast<uint32_t>(k))] : settings->factions[static_cast<int32_t>(1 + static_cast<uint32_t>(k))];
		const int32_t count = civ3::the_scenario().civilization_count;
		if (v == 0 || v == count) {
			ui::civ_of(self, k) = v;
		} else if (v >= 0 && v <= count && ui::playable(v) && !(taken & civ3::bit(v))) {
			ui::civ_of(self, k) = v;
			if (ui::civ_of(self, k) != civ3::the_scenario().civilization_count && ui::civ_of(self, k) != 0) taken |= civ3::bit(ui::civ_of(self, k));
		} else if (k >= 7 && !the_game().has_setup_kind(uint8_t{2})) {
			ui::civ_of(self, k) = 0;
		} else {
			ui::civ_of(self, k) = civ3::the_scenario().civilization_count;
		}
	}
}

void civ3::PlayerSetup::make_civ_list() {
	PlayerSetup* self = this;
	const uint32_t n = static_cast<uint32_t>(civ3::the_scenario().civilization_count + 1);
	void* const list = crt::operator_new(n);
	self->free_civs = static_cast<uint8_t*>(list);
	std::memset(raw_bytes(list), 1, n);
	for (int32_t k = 0; k < civ3::the_scenario().leader_count; ++k) {
		biq::Leader* l = ui::leader_at(k);
		if (!l->human && l->civ > -1) self->free_civs[l->civ] = 0;
	}
	const int32_t civ = self->civilization;
	const bool kept = (civ == civ3::the_scenario().civilization_count || ui::playable(civ)) &&
	                  !(ui::has_human_leader() && self->free_civs &&
	                    !self->free_civs[civ]);
	if (!kept) self->civilization = civ3::the_scenario().civilization_count;
}

void civ3::PlayerSetup::count_civs() {
	PlayerSetup* self = this;
	uint32_t leaders_civs = 0;
	for (int32_t k = 0; k < civ3::the_scenario().leader_count; ++k)
		if (const int32_t v = ui::leader_at(k)->civ; v > -1) leaders_civs |= civ3::bit(v);
	for (int32_t k = 0; k < ui::players(); ++k) {
		const int32_t v = ui::leader_at(k < civ3::the_scenario().first_human_player ? k : k + 1)->civ;
		if (v == -3) {
			const int32_t own = ui::civ_of(self, k);
			if (own == 0 || (leaders_civs & civ3::bit(own)) || !ui::playable(own)) ui::civ_of(self, k) = civ3::the_scenario().civilization_count;
			continue;
		}
		ui::civ_of(self, k) = v == -2 ? civ3::the_scenario().civilization_count : v;
		self->fixed_players = self->fixed_players | civ3::bit(k);
	}
}

void civ3::PlayerSetup::read_rules() {
	PlayerSetup* self = this;
	biq::GameSetup* rules_of = &civ3::the_scenario().game_setup;
	const uint32_t settings = the_new_game().rules;
	if (rules_of->default_victory_conditions && rules_of->use_default_rules) {
		self->rules = settings;
		self->rules = settings & ~0x20000u;
	} else {
		self->rules = 0;
		const uint32_t low = (rules_of->default_victory_conditions ? settings : rules_of->rules) & 0x1001f;
		self->rules = low;
		self->rules = ((rules_of->use_default_rules ? the_new_game().rules : rules_of->rules) & 0x6ffe0) | low;
	}
	const int32_t victory[] = {
		rules_of->victory_point_limit, rules_of->city_elimination_count, rules_of->one_city_culture_win_limit,
		rules_of->all_cities_culture_win_limit, rules_of->domination_terrain_percent, rules_of->domination_population_percent,
		rules_of->wonder_vp, rules_of->defeating_unit_vp, rules_of->advancement_vp, rules_of->city_conquest_vp,
		rules_of->victory_location_vp, rules_of->capture_special_unit_vp, rules_of->gold_for_capture,
	};
	for (uint32_t k = 0; k < std::size(self->victory); ++k) self->victory[k] = victory[k];
}

void civ3::PlayerSetup::fill_lists() {
	PlayerSetup* self = this;
	const int32_t n = ui::players();
	if (n > 0) {
		// Columns of up to eight, each as wide as 0x111 shares out, its rows
		// as high as 0x140 shares out.
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		const int32_t width = 0x111 / columns, row = 0x140 / per_column;
		for (int32_t k = 0; k < n; ++k) {
			PlayerSetupPicker* p = &self->pickers[k];
			const int32_t x = k / per_column * width + 0x295, y = k % per_column * row + 0x77;
			const auto add = [&](const char* text, int32_t value) {
				p->add(text, value);
			};
			const auto none = [&] { add(civ3::labels::get(0x354), 0); };
			const auto random = [&] { add(civ3::labels::get(0x884), civ3::the_scenario().civilization_count); };
			const int32_t v = ui::civ_of(self, k);
			// Its own civilization first (none, random or its name), then random
			// and none.
			if (v == 0) {
				none();
				random();
			} else if (v == civ3::the_scenario().civilization_count) {
				random();
				none();
			} else {
				// Its name and random, or random alone past the scenario's.
				if (v < civ3::the_scenario().civilization_count) {
					biq::Civilization* record = &civ3::the_scenario().civilizations[v];
					add(record->get_name(), v);
				}
				random();
			}
			p->width = width;
			p->player = k;
			p->screen = self;
			p->x = x;
			p->y = y;
			p->height = 100;
			p->create(x, y, width, 100, static_cast<civ3::Window*>(self), 0);
			// The drop list's row area, by its vbtable's third entry.
			ListBoxBase* font_list = p->drop()->box()->base();
			DrawingFont* list_font = civ3::ui::font_get(0xe, 0);
			ui::list_part_set_fonts(font_list, list_font, nullptr, nullptr);
			Surface* font_surface = &p->field;
			DrawingFont* main_font = civ3::ui::font_get(0xe, 0);
			engine::surface_set_font(font_surface, main_font, nullptr, nullptr, nullptr);
			static_cast<civ3::Picker*>(p)->reset();
			if (ui::has_human_leader() && (self->fixed_players & civ3::bit(k))) {
				static_cast<civ3::Picker*>(p)->enable(0);
				p->close_field();
			}
		}
	}
	self->open_picker = -1;
}

