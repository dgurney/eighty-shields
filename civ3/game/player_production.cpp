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
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
// The frame below the entry esp: the original's esp after its prologue, and
// its locals whose addresses it passes.
constexpr uint32_t depth = 0x26f4;
constexpr uint32_t direction_at = 0x26cc, dx_at = 0x26c8, dy_at = 0x26c4, popup_at = 0x26c0;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_do_production_phase");
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_do_production_phase");
	return a % b;
}

uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t players_in_game(const Cpu& c) { return std::popcount(uint32_t{civ3::the_game(c).player_bits()}); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; }
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
int32_t gold(const Player& p) { return plus(p.gold_key(), p.gold_rest()); }

UnitType unit_type(const Cpu& c, int32_t t) {
	return civ3::the_scenario(c).unit_types()[u32(t)];
}
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::the_scenario(c).governments()[u32(g)];
}
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }

void set_gold(Cpu& c, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, depth, p.gold_key(), p.gold_rest(), total);
}

// What its units of a class number, as a word.
int16_t units_of_class(const Cpu& c, const Player& p, int32_t unit_class) {
	int32_t sum = 0;
	for (int32_t t = 0; t < civ3::the_scenario(c).unit_type_count(); ++t)
		if (unit_type(c, t).unit_class() == unit_class) sum = plus(sum, p.unit_type_counts()[u32(t)]);
	return static_cast<int16_t>(sum);
}

// Its cities' fields, summed.
template <class F> int32_t sum_cities(Cpu& c, const Player& p, F field) {
	int32_t sum = 0;
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i) {
		const City city{c, civ3::direct_at<civ3::id_list::object>(c, depth, civ3::the_city_list(c), i)};
		if (city && int32_t{city.owner()} == p.id()) sum = plus(sum, field(city));
	}
	return sum;
}

// The tile at a camp's index, as the original inlines tile_at's.
Tile camp_tile(Cpu& c, int32_t y, uint32_t half_x) {
	const Map map = civ3::the_map(c);
	const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + half_x) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}

// A barbarian unit of the type at (x, y), of the camp's tribe, made a
// conscript.
void spawn(Cpu& c, const Player& p, int32_t type, int32_t x, int32_t y, const Tile& camp) {
	const auto tribe = static_cast<int16_t>(::civ3::Tile(c, camp.addr).get_barbarian_tribe_at(c, depth));
	const civ3::Unit u{c, civ3::direct_at<civ3::players::spawn_unit>(c, depth, civ3::Player(c, p.addr), type, x,
		y, int32_t{tribe}, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none)).addr};
	if (u) u.experience() = 0;
}

// The barbarians' turn: at each camp, while they have fewer land units than
// the activity allows, a land unit at one draw in 8, and late in the game a
// sea unit beside it on a sea that is no lake; a new camp where there are
// fewer camps than other players.
void barbarians(Cpu& c, const Player& p) {
	const civ3::Frame frame(c);
	const Map map = civ3::the_map(c);
	if (map.world().barbarian_activity() <= 0) return;
	const civ3::Game game = civ3::the_game(c);
	if (game.city_count() < minus(times(players_in_game(c), 2), 2)) return;
	const bool late = game.city_count() > minus(times(players_in_game(c), 4), 4);
	int32_t camps = 0;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, i & 0xFFFF, half);
		const int32_t x = plus(y & 1, times(remainder(c, i & 0xFFFF, half), 2));
		const uint32_t half_x = (u32(x) & 0xFFFF) >> 1;
		if (!static_cast<uint8_t>(::civ3::Tile(c, camp_tile(c, y, half_x).addr).has_camp_at(c, depth, 0)))
			continue;
		++camps;
		const int32_t activity = map.world().barbarian_activity();
		if (units_of_class(c, p, UnitType::land) < times(times(players_in_game(c) - 1, activity), 2) &&
		    (civ3::direct_at<civ3::random::draw>(c, depth, game.random(), 8) & 0xFFFF) == 0) {
			const int32_t type = late ? rules(c).advanced_barbarian() : rules(c).basic_barbarian();
			spawn(c, p, type, x & 0xFFFF, y & 0xFFFF, camp_tile(c, y, half_x));
		}
		if (!late) continue;
		const int32_t sea = units_of_class(c, p, UnitType::sea);
		if (sea >= times(players_in_game(c) - 1, map.world().barbarian_activity()) / 2 ||
		    (civ3::direct_at<civ3::random::draw>(c, depth, game.random(), 8) & 0xFFFF) != 0)
			continue;
		const int32_t cx = x & 0xFFFF, cy = y & 0xFFFF;
		const civ3::Local<int32_t> direction = frame.local<int32_t>(direction_at);
		if (!civ3::direct_at<civ3::map::sea_direction>(c, depth,
			map, cx, cy, p.id(), direction.ptr(), 0) ||
		    direction == 0)
			continue;
		const civ3::Local<int32_t> dx = frame.local<int32_t>(dx_at);
		const civ3::Local<int32_t> dy = frame.local<int32_t>(dy_at);
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, direction, dx.ptr(),
		                                            dy.ptr());
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(cx, dx));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(cy, dy));
		const Tile there = civ3::direct_at<civ3::map::tile_at>(c, depth, nx, ny);
		const int16_t landmass = static_cast<int16_t>(there.get_landmass_at(c, depth));
		const civ3::Ptr<civ3::Continent> continents = map.continents();
		if (continents[u32(int32_t{landmass})].tile_count() <= lake_tiles) continue;
		const Tile camp = camp_tile(c, y, half_x);
		spawn(c, p, rules(c).barbarian_sea_unit(), nx, ny, camp);
	}
	if (camps < players_in_game(c) - 1) civ3::direct_at<civ3::players::place_barbarian_camp>(c, depth, p);
}

// The improvements' maintenance, from the treasury; one it cannot pay sells
// an improvement of a city at difficulties above the first.
void pay_improvements(Cpu& c, const Player& p) {
	const int32_t cost =
		civ3::direct_at<civ3::players::improvements_maintenance>(c, depth, p, p.government());
	if (cost <= gold(p)) {
		civ3::direct_at<civ3::players::set_treasury>(c, depth, p, minus(gold(p), cost));
		return;
	}
	set_gold(c, p, 0);
	if (p.difficulty() >= 1) civ3::direct_at<civ3::players::sell_improvement>(c, depth, p);
}

// The popup's destructor as the original inlines it: its choices'
// members' and its lists' arena parts' inlined.
void destruct_popup(Cpu& c, civ3::GamePopup popup) {
	using civ3::ui::Inline;
	constexpr civ3::ui::GamePopupInlines inlines{Inline::once, Inline::once, Inline::once, Inline::none, Inline::none};
	civ3::ui::destruct_game_popup<inlines>(c, depth, popup);
}

// The palace's upgrade that the screen's player chooses, on its stack's
// popup, and the palace's view unless it is cancelled.
void palace_popup(Cpu& c, civ3::Palace palace) {
	const civ3::GamePopup popup = civ3::Frame(c).local<civ3::GamePopup>(popup_at);
	civ3::direct_at<civ3::game::play_sound_effect>(c, depth, sound_palace);
	civ3::direct_at<civ3::palaces::upgrade>(c, depth, palace);
	civ3::ui::construct_game_popup(c, depth, popup);
	civ3::net::set_base_script_text(c, depth, popup.popup(), ::source_literals::str_palace_view_upgrade.ptr(), popup_flags_palace);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.popup(), 0, 0)) == 0)
		civ3::direct_at<civ3::ui::palace_view_show>(c, depth, civ3::net::screens::palace_view(c),
		                                           palace);
	civ3::the_animator(c).map_redraw() = 1;
	destruct_popup(c, popup);
}

// Whether next turn's gold, as the treasury's forecast has it, falls below
// what it has by more than it has, and below 10.
bool treasury_falls(Cpu& c, const Player& p) {
	const int32_t commerce = sum_cities(c, p, [](const City& city) {
		return plus(city.yields()[City::commerce_net], city.yields()[City::corruption]);
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::direct_at<civ3::players::in_game>(c, depth,
			civ3::player(c, u32(q))))
			paid_to_it = plus(paid_to_it, civ3::player(c, u32(q)).unknown_e30()[u32(p.id())]);
	int32_t income = plus(civ3::direct_at<civ3::players::cities_gold>(c, depth, p), paid_to_it);
	income = plus(income, commerce);
	const int32_t wonders = civ3::direct_at<civ3::players::count_wonders_with_small_flag>(
		c, depth, p, Building::treasury_interest, City{c, 0});
	income = plus(income, std::min(times(wonders, gold(p)) / interest_divisor, interest_cap));
	const int32_t science = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::science]}; });
	const int32_t luxury = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::luxury]}; });
	int32_t spent = civ3::direct_at<civ3::players::cities_corruption>(c, depth, p);
	spent = plus(plus(spent, luxury), science);
	const int32_t g = p.government();
	const int32_t units = civ3::direct_at<civ3::players::units_maintenance>(c, depth, p, g);
	const int32_t upkeep =
		plus(units, civ3::direct_at<civ3::players::improvements_maintenance>(c, depth, p, g));
	const int32_t paid = civ3::direct_at<civ3::players::gold_paid>(c, depth, p);
	const int32_t net = minus(minus(minus(income, upkeep), spent), paid);
	return net < 0 && plus(gold(p), net) < low_treasury;
}

} // namespace

namespace civ3::players {

// The direction toward the sea, neighbor_offset's offsets and the popup are
// locals below the entry esp (0x26cc, 0x26c8, 0x26c4 and 0x26c0). A deal's
// gold a turn from another player (unknown_e30 by the payer) is at most the
// payer's treasury in a network game where a person plays the payer, and
// the gold it pays at most its own where a person plays it. At one draw in 4
// its units' maintenance is paid before its improvements', else after.
void do_production_phase(rc::Cpu& c, Player p) {
	if (p.id() == 0) {
		barbarians(c, p);
		return;
	}
	const Game game = the_game(c);
	if (p.golden_age_end() == game.turn()) {
		for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
			const City city{c, direct_at<id_list::object>(c, depth, the_city_list(c), i)};
			if (city && int32_t{city.owner()} == p.id()) direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
		}
		if (p.id() == screen_player(c))
			(civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, civ3::MainGui(c, civ3::the_main_gui(c).addr),
				::source_literals::str_summary_end_golden_age.ptr().addr, nullptr), civ3::previous_result(c));
	}
	if (human(c, p.id())) {
		for (int32_t t = 0; t < civ3::the_scenario(c).unit_type_count(); ++t) {
			Field<int16_t> w = p.unit_weights()[u32(t)];
			if (w > 0) w = static_cast<int16_t>(w - 1);
			else if (w < 0) w = static_cast<int16_t>(w + 1);
		}
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
			Field<int16_t> w = p.improvement_weights()[u32(b)];
			if (w > 0) w = static_cast<int16_t>(w - 1);
		}
	}
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && (game.player_bits() & bit(player(c, u32(q)).id())) &&
		    !(p.contact()[u32(q)] & Player::has_contact))
			direct_at<check_contact>(c, depth, p, q);
	if (!human(c, p.id())) p.balance_rates_at(c, depth);

	// The wonders' interest, then the deals' gold.
	const int32_t wonders = direct_at<count_wonders_with_small_flag>(c, depth, p, biq::Building::treasury_interest, City{c, 0});
	const int32_t had = gold(p);
	set_gold(c, p, plus(had, std::min(times(wonders, had) / interest_divisor, interest_cap)));
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & bit(player(c, u32(q)).id()))) continue;
		const int32_t owed = player(c, u32(q)).unknown_e30()[u32(p.id())];
		int32_t v = owed;
		if (multiplayer(c) && human(c, player(c, u32(q)).id())) {
			const int32_t has = plus(player(c, u32(q)).gold_key(), player(c, u32(q)).gold_rest());
			if (has < owed) v = has;
		}
		set_gold(c, p, plus(gold(p), v));
	}
	direct_at<collect_income>(c, depth, p);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !(game.player_bits() & bit(player(c, u32(q)).id()))) continue;
		int32_t v = p.unknown_e30()[u32(q)];
		if (multiplayer(c) && human(c, p.id())) {
			const int32_t id = p.id();
			const int32_t has = plus(player(c, u32(id)).gold_rest(), player(c, u32(id)).gold_key());
			if (has < v) v = plus(player(c, u32(id)).gold_rest(), player(c, u32(id)).gold_key());
		}
		set_gold(c, p, plus(minus(p.gold_key(), v), p.gold_rest()));
	}
	if ((direct_at<random::draw>(c, depth, game.random(), 4) & 0xFFFF) == 0) {
		direct_at<pay_unit_maintenance>(c, depth, p);
		pay_improvements(c, p);
	} else {
		pay_improvements(c, p);
		direct_at<pay_unit_maintenance>(c, depth, p);
	}

	civ3::direct_at<civ3::players::advance_research>(c, depth, civ3::Player(c, p.addr));
	if (!(multiplayer(c) && net::game_type(c) == game_type_2))
		direct_at<players::update_cities_and_units>(c, depth, p);
	if (p.government() == the_scenario(c).transition_government()) {
		if (p.anarchy_turns() > 0) p.anarchy_turns() = p.anarchy_turns() - 1;
		if (p.anarchy_turns() == 0) direct_at<players::choose_government>(c, depth, p);
	} else if (government(c, p.government()).war_weariness() == war_weariness_revolts &&
	           direct_at<players::war_weariness>(c, depth, p) > revolt_weariness) {
		direct_at<players::start_revolution>(c, depth, p);
	}
	civ3::direct_at<civ3::culture::add_turn>(c, depth, civ3::Culture(c, p.culture().addr));
	direct_at<players::update_war_weariness>(c, depth, p);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!(game.player_bits() & bit(player(c, u32(q)).id()))) continue;
		Field<uint32_t> contact = p.contact()[u32(q)];
		if (!(contact & Player::has_contact)) continue;
		contact = contact & ~Player::military_map;
		Field<uint8_t> d90 = p.unknown_d90()[u32(q)];
		if (d90 != 0 && (direct_at<random::draw>(c, depth, game.random(), 3) & 0xFFFF) == 0) d90 = 0;
	}
	if (!human(c, p.id())) p.plan_espionage_at(c, depth);
	if (!human(c, p.id())) {
		p.consider_revolution_at(c, depth);
		p.consider_mobilization_at(c, depth);
	}
	direct_at<limit_rates>(c, depth, p);
	const Palace palace = the_palaces(c)[u32(p.id())];
	direct_at<palaces::add_levels>(c, depth, palace, p.id());
	if (direct_at<palaces::can_upgrade>(c, depth, palace) &&
	    p.id() == screen_player(c) && !multiplayer(c) && the_scenario(c).game_setup().unknown_1a72() == 0) {
		palace_popup(c, palace);
	}
	if (p.id() == screen_player(c) && treasury_falls(c, p))
		(civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, civ3::MainGui(c, civ3::the_main_gui(c).addr),
			::source_literals::str_summary_low_treasury.ptr().addr, nullptr), civ3::previous_result(c));
}

} // namespace civ3::players

CIV3_ADAPTER(player_do_production_phase, civ3::players::do_production_phase);
