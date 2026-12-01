// A player's production phase (civ3/include/civ3/game/player.h): the
// barbarians' new units
// at their camps, and for the others the end of a golden age, the AI's
// weights, contacts, the treasury's interest, deals and maintenance,
// research, government, culture, war weariness, rates, the palace and the
// warning of a low treasury.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. Locals whose addresses it passes (the
// direction toward the sea, neighbor_offset's offsets, and the popup of the
// palace's upgrade it constructs on its stack) stay where its frame has
// them, and the calls are below them. Its exception frames, whose handlers
// only unwinding runs, are left out. The treasury is two fields whose sum
// is the gold, split anew at each change by timeGetTime: the original
// calls it at each split, and so does this.

#include "civ3/game/interface.h"
#include "civ3/game/audio.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/senders.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include <bit>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_palace_view_upgrade, "PALACE_VIEW_UPGRADE");
CIV3_STRING(str_summary_end_golden_age, "SUMMARY_END_GOLDEN_AGE");
CIV3_STRING(str_summary_low_treasury, "SUMMARY_LOW_TREASURY");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::biq::Building;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
// The frame below the entry esp: the original's esp after its prologue, and
// its locals whose addresses it passes.

// The popup's part (0x0060f760's popup), and the vtable slot through
// which it sets its text.
// The popup's flags of the palace's upgrade [guess: no cancel].
constexpr uint32_t popup_flags_palace = 0x40;
// The palaces' records, one per player.
// The sound of the palace's upgrade.
constexpr uint32_t sound_palace = 0x10;
// The kind of war weariness under which a government falls to anarchy
// (Government::war_weariness), above the weariness it does at.
constexpr int32_t war_weariness_revolts = 2, revolt_weariness = 0x5a;
// The game type at which the network game's turn skips the cities' and
// units' upkeep [guess].
constexpr int32_t game_type_2 = 2;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
constexpr int32_t interest_divisor = 20, interest_cap = 50;
// A sea larger than this is no lake.
constexpr int32_t lake_tiles = 20;
// Below this the screen's player hears of a falling treasury.
constexpr int32_t low_treasury = 10;

int32_t players_in_game(civ3::GameState& rules_state) { return std::popcount(uint32_t{rules_state.game.player_bits}); }

// What its units of a class number, as a word.
int16_t units_of_class(civ3::GameState& rules_state, Player* p, int32_t unit_class) {
	int32_t sum = 0;
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t)
		if (civ3::scenario::unit_type(rules_state, t)->unit_class == unit_class) sum = sum + p->unit_type_counts[t];
	return static_cast<int16_t>(sum);
}

// Its cities' fields, summed.
template <class F> int32_t sum_cities(civ3::GameState& rules_state, Player* p, F field) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city{static_cast<City*>(civ3::id_list::object(&rules_state.city_list, i))};
		if (city && int32_t{city->owner} == p->id) sum = sum + field(city);
	}
	return sum;
}

// The tile at a camp's index, as the original inlines tile_at's.
Tile* camp_tile(civ3::GameState& rules_state, int32_t y, uint32_t half_x) {
	Map* map = &rules_state.scenario.map;
	const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + half_x) & 0xFFFF);
	return map->tile(rules_state, index);
}

// A barbarian unit of the type at (x, y), of the camp's tribe, made a
// conscript.
void spawn(civ3::GameState& rules_state, Player* p, int32_t type, int32_t x, int32_t y, Tile* camp) {
	const auto tribe = static_cast<int16_t>(camp->get_barbarian_tribe());
	civ3::Unit* u = p->spawn_unit(rules_state, type, x, y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (u) u->experience = 0;
}

// The barbarians' turn: at each camp, while they have fewer land units than
// the activity allows, a land unit at one draw in 8, and late in the game a
// sea unit beside it on a sea that is no lake; a new camp where there are
// fewer camps than other players.
void barbarians(civ3::GameState& rules_state, Player* p) {

	Map* map = &rules_state.scenario.map;
	if (map->world.barbarian_activity <= 0) return;
	civ3::Game* game = &rules_state.game;
	if (game->city_count < players_in_game(rules_state) * 2 - 2) return;
	const bool late = game->city_count > players_in_game(rules_state) * 4 - 4;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const int32_t half = map->width >> 1;
		const int32_t y = civ3::checked_div(i & 0xFFFF, half, "Player::do_production_phase");
		const int32_t x = (y & 1) + civ3::checked_rem(i & 0xFFFF, half, "Player::do_production_phase") * 2;
		const uint32_t half_x = (static_cast<uint32_t>(x) & 0xFFFF) >> 1;
		if (!static_cast<uint8_t>(camp_tile(rules_state, y, half_x)->has_camp(0)))
			continue;
		++camps;
		const int32_t activity = map->world.barbarian_activity;
		if (units_of_class(rules_state, p, UnitType::land) < (players_in_game(rules_state) - 1) * activity * 2 &&
		    (game->random.draw(8) & 0xFFFF) == 0) {
			const int32_t type = late ? rules_state.scenario.rules.advanced_barbarian : rules_state.scenario.rules.basic_barbarian;
			spawn(rules_state, p, type, x & 0xFFFF, y & 0xFFFF, camp_tile(rules_state, y, half_x));
		}
		if (!late) continue;
		const int32_t sea = units_of_class(rules_state, p, UnitType::sea);
		if (sea >= ((players_in_game(rules_state) - 1) * map->world.barbarian_activity) / 2 ||
		    (game->random.draw(8) & 0xFFFF) != 0)
			continue;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		int32_t direction{};
		if (!map->sea_direction(rules_state, cx, cy, p->id, &direction, nullptr) ||
		    direction == 0)
			continue;
		int32_t dx{};
		int32_t dy{};
		civ3::map::neighbor_offset(direction, &dx, &dy);
		const int32_t nx = map->wrap_x(cx + dx);
		const int32_t ny = map->wrap_y(cy + dy);
		Tile* there = civ3::map::tile_at(rules_state, nx, ny);
		const int16_t landmass = static_cast<int16_t>(there->get_landmass());
		civ3::Continent*& continents = map->continents;
		if (continents[int32_t{landmass}].tile_count <= lake_tiles) continue;
		Tile* camp = camp_tile(rules_state, y, half_x);
		spawn(rules_state, p, rules_state.scenario.rules.barbarian_sea_unit, nx, ny, camp);
	}
	if (camps < players_in_game(rules_state) - 1) p->place_barbarian_camp(rules_state);
}

// The improvements' maintenance, from the treasury; one it cannot pay sells
// an improvement of a city at difficulties above the first.
void pay_improvements(civ3::GameState& rules_state, Player* p) {
	const int32_t cost =
		p->improvements_maintenance(rules_state, p->government);
	if (cost <= p->treasury()) {
		p->set_treasury(p->treasury() - cost);
		return;
	}
	p->set_treasury(0);
	if (p->difficulty >= 1) p->sell_improvement(rules_state);
}

// The popup's destructor as the original inlines it: its choices'
// members' and its lists' arena parts' inlined.

// The palace's upgrade that the screen's player chooses, on its stack's
// popup, and the palace's view unless it is cancelled.
void palace_popup(civ3::GameState& rules_state, civ3::Palace* palace) {
	civ3::game::play_sound_effect(rules_state, sound_palace);
	palace->upgrade();
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	popup.base_text(::source_literals::str_palace_view_upgrade.ptr(), popup_flags_palace);
	if (static_cast<uint32_t>(popup.show()) == 0) civ3::game::the_interface().palace_view(palace);
	civ3::game::the_interface().redraw_map();
	popup.end(civ3::game::PopupEnd::destruct);
}

// Whether next turn's gold, as the treasury's forecast has it, falls below
// what it has by more than it has, and below 10.
bool treasury_falls(civ3::GameState& rules_state, Player* p) {
	const int32_t commerce = sum_cities(rules_state, p, [](City* city) {
		return city->yields[City::commerce_net] + city->yields[City::corruption];
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::players::in_game(rules_state, civ3::player(rules_state, q)))
			paid_to_it = paid_to_it + civ3::player(rules_state, q)->unknown_e30[p->id];
	int32_t income = p->cities_gold(rules_state) + paid_to_it;
	income = income + commerce;
	const int32_t wonders = p->count_wonders_with_small_flag(rules_state, Building::treasury_interest, nullptr);
	income = income + std::min((wonders * p->treasury()) / interest_divisor, interest_cap);
	const int32_t science = sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::science]}; });
	const int32_t luxury = sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::luxury]}; });
	int32_t spent = p->cities_corruption(rules_state);
	spent = spent + luxury + science;
	const int32_t g = p->government;
	const int32_t units = p->units_maintenance(rules_state, g);
	const int32_t upkeep =
		units + p->improvements_maintenance(rules_state, g);
	const int32_t paid = p->gold_paid(rules_state);
	const int32_t net = income - upkeep - spent - paid;
	return net < 0 && p->treasury() + net < low_treasury;
}

} // namespace

// The direction toward the sea, neighbor_offset's offsets and the popup are
// locals below the entry esp (0x26cc, 0x26c8, 0x26c4 and 0x26c0). A deal's
// gold a turn from another player (unknown_e30 by the payer) is at most the
// payer's treasury in a network game where a person plays the payer, and
// the gold it pays at most its own where a person plays it. At one draw in 4
// its units' maintenance is paid before its improvements', else after.
void civ3::Player::do_production_phase(civ3::GameState& rules_state) {
	Player* p = this;
	if (p->id == 0) {
		barbarians(rules_state, p);
		return;
	}
	Game* game = &rules_state.game;
	if (p->golden_age_end == game->turn) {
		for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
			City* city{static_cast<City*>(id_list::object(&rules_state.city_list, i))};
			if (city && int32_t{city->owner} == p->id) city->recompute_yields_and_happiness(rules_state);
		}
		if (p->id == civ3::game::the_interface().screen_player())
			civ3::game::the_interface().notice(::source_literals::str_summary_end_golden_age.ptr(), civ3::game::NoticeAction::none);
	}
	if (civ3::game::player_is_human(rules_state, p->id)) {
		for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
			int16_t& w = p->unit_weights[t];
			if (w > 0) w = static_cast<int16_t>(w - 1);
			else if (w < 0) w = static_cast<int16_t>(w + 1);
		}
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			int16_t& w = p->improvement_weights[b];
			if (w > 0) w = static_cast<int16_t>(w - 1);
		}
	}
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p->id && (game->player_bits & civ3::bit(player(rules_state, q)->id)) &&
		    !(p->contact[q] & Player::has_contact))
			p->check_contact(rules_state, q);
	if (!civ3::game::player_is_human(rules_state, p->id)) p->balance_rates(rules_state);

	// The wonders' interest, then the deals' gold.
	const int32_t wonders = p->count_wonders_with_small_flag(rules_state, biq::Building::treasury_interest, nullptr);
	const int32_t had = p->treasury();
	p->set_treasury(had + std::min((wonders * had) / interest_divisor, interest_cap));
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p->id || !(game->player_bits & civ3::bit(player(rules_state, q)->id))) continue;
		const int32_t owed = player(rules_state, q)->unknown_e30[p->id];
		int32_t v = owed;
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, player(rules_state, q)->id)) {
			const int32_t has = player(rules_state, q)->treasury();
			if (has < owed) v = has;
		}
		p->set_treasury(p->treasury() + v);
	}
	p->collect_income(rules_state);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p->id || !(game->player_bits & civ3::bit(player(rules_state, q)->id))) continue;
		int32_t v = p->unknown_e30[q];
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, p->id)) {
			const int32_t has = player(rules_state, p->id)->treasury();
			if (has < v) v = has;
		}
		p->set_treasury(p->treasury() - v);
	}
	if ((game->random.draw(4) & 0xFFFF) == 0) {
		p->pay_unit_maintenance(rules_state);
		pay_improvements(rules_state, p);
	} else {
		pay_improvements(rules_state, p);
		p->pay_unit_maintenance(rules_state);
	}

	p->advance_research(rules_state);
	if (!(civ3::net::is_multiplayer() && net::game_type() == game_type_2))
		p->update_cities_and_units(rules_state);
	if (p->government == rules_state.scenario.transition_government) {
		if (p->anarchy_turns > 0) p->anarchy_turns = p->anarchy_turns - 1;
		if (p->anarchy_turns == 0) p->choose_government(rules_state);
	} else if (civ3::scenario::government(rules_state, p->government)->war_weariness == war_weariness_revolts &&
	           p->war_weariness(rules_state) > revolt_weariness) {
		p->start_revolution(rules_state);
	}
	p->culture.add_turn(rules_state);
	p->update_war_weariness(rules_state);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!(game->player_bits & civ3::bit(player(rules_state, q)->id))) continue;
		uint32_t& contact = p->contact[q];
		if (!(contact & Player::has_contact)) continue;
		contact = contact & ~Player::military_map;
		uint8_t& d90 = p->unknown_d90[q];
		if (d90 != 0 && (game->random.draw(3) & 0xFFFF) == 0) d90 = 0;
	}
	if (!civ3::game::player_is_human(rules_state, p->id)) p->plan_espionage(rules_state);
	if (!civ3::game::player_is_human(rules_state, p->id)) {
		p->consider_revolution(rules_state);
		p->consider_mobilization(rules_state);
	}
	p->limit_rates(rules_state);
	Palace* palace = &rules_state.palaces[p->id];
	palace->add_levels(rules_state, p->id);
	if (palace->can_upgrade() &&
	    p->id == civ3::game::the_interface().screen_player() && !civ3::net::is_multiplayer() && rules_state.scenario.game_setup.unknown_1a72 == 0) {
		palace_popup(rules_state, palace);
	}
	if (p->id == civ3::game::the_interface().screen_player() && treasury_falls(rules_state, p))
		civ3::game::the_interface().notice(::source_literals::str_summary_low_treasury.ptr(), civ3::game::NoticeAction::none);
}

