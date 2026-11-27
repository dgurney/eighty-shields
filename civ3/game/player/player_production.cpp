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

#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/audio.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/popup_text.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/senders.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/popup.h"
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
#include "civ3/ui/game_popup.h"
#include "civ3/ui/palace_view.h"

namespace {
namespace source_literals {

CIV3_STRING(str_palace_view_upgrade, "PALACE_VIEW_UPGRADE");
CIV3_STRING(str_summary_end_golden_age, "SUMMARY_END_GOLDEN_AGE");
CIV3_STRING(str_summary_low_treasury, "SUMMARY_LOW_TREASURY");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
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


int32_t players_in_game() { return std::popcount(uint32_t{civ3::the_game().player_bits()}); }



// What its units of a class number, as a word.
int16_t units_of_class(const Player& p, int32_t unit_class) {
	int32_t sum = 0;
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t)
		if (civ3::scenario::unit_type(t).unit_class() == unit_class) sum = sum + p.unit_type_counts()[t];
	return static_cast<int16_t>(sum);
}

// Its cities' fields, summed.
template <class F> int32_t sum_cities(const Player& p, F field) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= civ3::the_city_list().last(); ++i) {
		const City city{civ3::id_list::object(civ3::the_city_list(), i).as<City>()};
		if (city && int32_t{city.owner()} == p.id()) sum = sum + field(city);
	}
	return sum;
}

// The tile at a camp's index, as the original inlines tile_at's.
Tile camp_tile(int32_t y, uint32_t half_x) {
	const Map map = civ3::the_map();
	const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + half_x) & 0xFFFF);
	return civ3::map::tile(map, index);
}

// A barbarian unit of the type at (x, y), of the camp's tribe, made a
// conscript.
void spawn(const Player& p, int32_t type, int32_t x, int32_t y, const Tile& camp) {
	const auto tribe = static_cast<int16_t>(camp.get_barbarian_tribe());
	const civ3::Unit u = civ3::players::spawn_unit(p, type, x, y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (u) u.experience() = 0;
}

// The barbarians' turn: at each camp, while they have fewer land units than
// the activity allows, a land unit at one draw in 8, and late in the game a
// sea unit beside it on a sea that is no lake; a new camp where there are
// fewer camps than other players.
void barbarians(const Player& p) {

	const Map map = civ3::the_map();
	if (map.world().barbarian_activity() <= 0) return;
	const civ3::Game game = civ3::the_game();
	if (game.city_count() < players_in_game() * 2 - 2) return;
	const bool late = game.city_count() > players_in_game() * 4 - 4;
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = civ3::checked_div(i & 0xFFFF, half, "player_do_production_phase");
		const int32_t x = (y & 1) + civ3::checked_rem(i & 0xFFFF, half, "player_do_production_phase") * 2;
		const uint32_t half_x = (static_cast<uint32_t>(x) & 0xFFFF) >> 1;
		if (!static_cast<uint8_t>(camp_tile(y, half_x).has_camp(0)))
			continue;
		++camps;
		const int32_t activity = map.world().barbarian_activity();
		if (units_of_class(p, UnitType::land) < (players_in_game() - 1) * activity * 2 &&
		    (civ3::random::draw(game.random(), 8) & 0xFFFF) == 0) {
			const int32_t type = late ? civ3::the_scenario().rules().advanced_barbarian() : civ3::the_scenario().rules().basic_barbarian();
			spawn(p, type, x & 0xFFFF, y & 0xFFFF, camp_tile(y, half_x));
		}
		if (!late) continue;
		const int32_t sea = units_of_class(p, UnitType::sea);
		if (sea >= ((players_in_game() - 1) * map.world().barbarian_activity()) / 2 ||
		    (civ3::random::draw(game.random(), 8) & 0xFFFF) != 0)
			continue;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		civ3::storage_t<int32_t> direction_storage{};
		const civ3::Local<int32_t> direction = civ3::local_view<int32_t>(direction_storage);
		if (!civ3::map::sea_direction(map, cx, cy, p.id(), direction.ptr(), nullptr) ||
		    direction == 0)
			continue;
		civ3::storage_t<int32_t> dx_storage{};
		const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
		civ3::storage_t<int32_t> dy_storage{};
		const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
		civ3::map::neighbor_offset(direction, dx.ptr(), dy.ptr());
		const int32_t nx = civ3::map::wrap_x(map, cx + dx);
		const int32_t ny = civ3::map::wrap_y(map, cy + dy);
		const Tile there = civ3::map::tile_at(nx, ny);
		const int16_t landmass = static_cast<int16_t>(there.get_landmass());
		const civ3::Ptr<civ3::Continent> continents = map.continents();
		if (continents[int32_t{landmass}].tile_count() <= lake_tiles) continue;
		const Tile camp = camp_tile(y, half_x);
		spawn(p, civ3::the_scenario().rules().barbarian_sea_unit(), nx, ny, camp);
	}
	if (camps < players_in_game() - 1) civ3::players::place_barbarian_camp(p);
}

// The improvements' maintenance, from the treasury; one it cannot pay sells
// an improvement of a city at difficulties above the first.
void pay_improvements(const Player& p) {
	const int32_t cost =
		civ3::players::improvements_maintenance(p, p.government());
	if (cost <= civ3::players::treasury(p)) {
		civ3::players::set_treasury(p, civ3::players::treasury(p) - cost);
		return;
	}
	civ3::players::set_treasury(p, 0);
	if (p.difficulty() >= 1) civ3::players::sell_improvement(p);
}

// The popup's destructor as the original inlines it: its choices'
// members' and its lists' arena parts' inlined.

// The palace's upgrade that the screen's player chooses, on its stack's
// popup, and the palace's view unless it is cancelled.
void palace_popup(civ3::Palace palace) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	civ3::game::play_sound_effect(sound_palace);
	civ3::palaces::upgrade(palace);
	civ3::ui::construct_game_popup(popup);
	civ3::net::set_base_script_text(popup.popup(), ::source_literals::str_palace_view_upgrade.ptr(), popup_flags_palace);
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0)) == 0)
		civ3::ui::palace_view_show(civ3::net::screens::palace_view(), palace);
	civ3::the_animator().map_redraw() = 1;
	civ3::ui::game_popup_destruct(popup);
}

// Whether next turn's gold, as the treasury's forecast has it, falls below
// what it has by more than it has, and below 10.
bool treasury_falls(const Player& p) {
	const int32_t commerce = sum_cities(p, [](const City& city) {
		return city.yields()[City::commerce_net] + city.yields()[City::corruption];
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::players::in_game(civ3::player(q)))
			paid_to_it = paid_to_it + civ3::player(q).unknown_e30()[p.id()];
	int32_t income = civ3::players::cities_gold(p) + paid_to_it;
	income = income + commerce;
	const int32_t wonders = civ3::players::count_wonders_with_small_flag(p, Building::treasury_interest, City{0});
	income = income + std::min((wonders * civ3::players::treasury(p)) / interest_divisor, interest_cap);
	const int32_t science = sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::science]}; });
	const int32_t luxury = sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::luxury]}; });
	int32_t spent = civ3::players::cities_corruption(p);
	spent = spent + luxury + science;
	const int32_t g = p.government();
	const int32_t units = civ3::players::units_maintenance(p, g);
	const int32_t upkeep =
		units + civ3::players::improvements_maintenance(p, g);
	const int32_t paid = civ3::players::gold_paid(p);
	const int32_t net = income - upkeep - spent - paid;
	return net < 0 && civ3::players::treasury(p) + net < low_treasury;
}

} // namespace

namespace civ3::players {

// The direction toward the sea, neighbor_offset's offsets and the popup are
// locals below the entry esp (0x26cc, 0x26c8, 0x26c4 and 0x26c0). A deal's
// gold a turn from another player (unknown_e30 by the payer) is at most the
// payer's treasury in a network game where a person plays the payer, and
// the gold it pays at most its own where a person plays it. At one draw in 4
// its units' maintenance is paid before its improvements', else after.
void do_production_phase(Player p) {
	if (p.id() == 0) {
		barbarians(p);
		return;
	}
	const Game game = the_game();
	if (p.golden_age_end() == game.turn()) {
		for (int32_t i = 0; i <= the_city_list().last(); ++i) {
			const City city{id_list::object(the_city_list(), i).as<City>()};
			if (city && int32_t{city.owner()} == p.id()) cities::recompute_yields_and_happiness(city);
		}
		if (p.id() == civ3::ui::screen_player().get())
			civ3::ui::main_gui_show_notice(civ3::the_main_gui(), ::source_literals::str_summary_end_golden_age.ptr(), nullptr);
	}
	if (civ3::game::player_is_human(p.id())) {
		for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
			Field<int16_t> w = p.unit_weights()[t];
			if (w > 0) w = static_cast<int16_t>(w - 1);
			else if (w < 0) w = static_cast<int16_t>(w + 1);
		}
		for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
			Field<int16_t> w = p.improvement_weights()[b];
			if (w > 0) w = static_cast<int16_t>(w - 1);
		}
	}
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && (game.player_bits() & civ3::bit(player(q).id())) &&
		    !(p.contact()[q] & Player::has_contact))
			check_contact(p, q);
	if (!civ3::game::player_is_human(p.id())) p.balance_rates();

	// The wonders' interest, then the deals' gold.
	const int32_t wonders = count_wonders_with_small_flag(p, biq::Building::treasury_interest, City{0});
	const int32_t had = civ3::players::treasury(p);
	civ3::players::set_treasury(p, had + std::min((wonders * had) / interest_divisor, interest_cap));
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & civ3::bit(player(q).id()))) continue;
		const int32_t owed = player(q).unknown_e30()[p.id()];
		int32_t v = owed;
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(player(q).id())) {
			const int32_t has = players::treasury(player(q));
			if (has < owed) v = has;
		}
		civ3::players::set_treasury(p, civ3::players::treasury(p) + v);
	}
	collect_income(p);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & civ3::bit(player(q).id()))) continue;
		int32_t v = p.unknown_e30()[q];
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(p.id())) {
			const int32_t has = players::treasury(player(p.id()));
			if (has < v) v = has;
		}
		civ3::players::set_treasury(p, players::treasury(p) - v);
	}
	if ((random::draw(game.random(), 4) & 0xFFFF) == 0) {
		pay_unit_maintenance(p);
		pay_improvements(p);
	} else {
		pay_improvements(p);
		pay_unit_maintenance(p);
	}

	civ3::players::advance_research(p);
	if (!(civ3::net::is_multiplayer() && net::game_type() == game_type_2))
		players::update_cities_and_units(p);
	if (p.government() == the_scenario().transition_government()) {
		if (p.anarchy_turns() > 0) p.anarchy_turns() = p.anarchy_turns() - 1;
		if (p.anarchy_turns() == 0) players::choose_government(p);
	} else if (civ3::scenario::government(p.government()).war_weariness() == war_weariness_revolts &&
	           players::war_weariness(p) > revolt_weariness) {
		players::start_revolution(p);
	}
	civ3::culture::add_turn(p.culture());
	players::update_war_weariness(p);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!(game.player_bits() & civ3::bit(player(q).id()))) continue;
		Field<uint32_t> contact = p.contact()[q];
		if (!(contact & Player::has_contact)) continue;
		contact = contact & ~Player::military_map;
		Field<uint8_t> d90 = p.unknown_d90()[q];
		if (d90 != 0 && (random::draw(game.random(), 3) & 0xFFFF) == 0) d90 = 0;
	}
	if (!civ3::game::player_is_human(p.id())) p.plan_espionage();
	if (!civ3::game::player_is_human(p.id())) {
		p.consider_revolution();
		p.consider_mobilization();
	}
	limit_rates(p);
	const Palace palace = the_palaces()[p.id()];
	palaces::add_levels(palace, p.id());
	if (palaces::can_upgrade(palace) &&
	    p.id() == civ3::ui::screen_player().get() && !civ3::net::is_multiplayer() && the_scenario().game_setup().unknown_1a72() == 0) {
		palace_popup(palace);
	}
	if (p.id() == civ3::ui::screen_player().get() && treasury_falls(p))
		civ3::ui::main_gui_show_notice(civ3::the_main_gui(), ::source_literals::str_summary_low_treasury.ptr(), nullptr);
}

} // namespace civ3::players

