// The AI player's choices that its vtable holds (civ3/include/civ3/game/
// player.h): whether it takes a city whose people go over to it and whether
// it razes one it captures, whether a deal between two AIs ends, its rates,
// its espionage, the unit it would disband first, its landmasses' threats
// and target cities, and its units' standing orders.
//
// As in player_ai.cpp, another player's fields are read at the players_
// globals where the original indexes them by a player, and through the
// player's address where it has one.

#include "civ3/guest/bytes.h"
#include "civ3/game/ai.h"
#include "civ3/game/clamp.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"

#include <algorithm>
#include <climits>

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::TripleNode;
using civ3::Unit;
using civ3::gaddr;
namespace biq = civ3::biq;

// The deal items that end_deals weighs (as ai_diplomacy.cpp): a treaty of
// a pact, an alliance, an embargo, and the two kinds of resources.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_strategic = 5, item_luxury = 6;
constexpr int32_t treaty_pact = 1;
// The BLDG characteristic of a wonder.
constexpr uint32_t building_wonder = 4;
// The game's flags under which the AI's targets weigh the units of
// filters 0x12 and 0x13 and the tiles of a victory location.
constexpr uint32_t game_flag_0800 = 0x800, game_flag_1000 = 0x1000, game_flags_22000 = 0x22000, game_flags_24000 = 0x24000;
// The bits of a player's unknown_1600 by landmass: an enemy holds a tile of
// its territory there, it has a target there (best_target_city), and it
// has a weakest target there (weakest_target_city).
constexpr int32_t landmass_threatened = 1, landmass_target = 2, landmass_weakest = 4;
// The tiles of a city's area, its own among them.
constexpr int32_t city_area = 21;
// The bound of each of the two draws that weigh a city's foreign citizens.
constexpr uint32_t foreign_draw = 15;
// The passes of the standing orders' second run, and the unit state after
// the workers' jobs that it leaves to a person's units [what: not known].
constexpr int32_t order_passes = 15, state_0f = 0x0f;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
bool player_in_game(int32_t q) {
	return (civ3::the_game().player_bits() & bit(civ3::player(u32(q)).id())) != 0;
}
biq::Building building(int32_t b) { return civ3::the_scenario().buildings()[u32(b)]; }
int32_t building_count() { return civ3::the_scenario().building_count(); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

// A wonder of the city as p sees it: one that works for it (of its
// government or none, and not made obsolete by a tech it has), one that no
// longer does that it built, or one that another built.
enum class Wonder { absent, working, ours, theirs };
Wonder wonder_of(Player p, City city, int32_t b) {
	using namespace civ3;
	const biq::Building r = building(b);
	if ((r.characteristics() & building_wonder) != building_wonder) return Wonder::absent;
	if (!cities::has_improvement(city, b, false)) return Wonder::absent;
	if (r.required_government() == -1 || r.required_government() == p.government()) {
		if (r.obsolete_by() == -1 || !players::has_tech(p, r.obsolete_by())) return Wonder::working;
	}
	return city.buildings().entries()[u32(b)].civ() == p.id() ? Wonder::ours : Wonder::theirs;
}
bool counts(Wonder w) { return w == Wonder::working || w == Wonder::ours; }

// A city's defence as the AI sees it: the strength of the land units in it
// that p sees, not in armies, by the defence bonuses of its river and its
// buildings, in percent.
int32_t defence_of(const civ3::units::Stack& walk, Player p, City city) {
	using namespace civ3;
	const Map map = the_map();
	const IdList units = the_unit_list();
	const int32_t x = city.x(), y = city.y();
	int32_t strength = 0;
	if (map::in_bounds(map, x, y)) {
		for (int32_t id = walk.first(map::tile(map, index_of(map, x, y))); id != -1; id = walk.after()) {
			const Unit u = find_unit(units, id);
			if (!u || !units::is_visible_to(u, p.id(), 1u)) continue;
			const biq::UnitType type = civ3::the_scenario().unit_types()[u32(u.type())];
			if (type.unit_class() != biq::UnitType::land || units::containing_army(u)) continue;
			strength = plus(strength, units::defender_strength(u));
		}
	}
	int32_t bonus = civ3::map::river_defence_bonus(-1, -1, x, y);
	const Tile t = map::tile(map, index_of(map, x, y));
	if (static_cast<uint8_t>(t.has_river()))
		bonus = plus(bonus, the_scenario().rules().river_defence_bonus() / 2);
	const int32_t buildings = map::building_defence_bonus_at(x, y, int32_t{city.owner()});
	return static_cast<int32_t>(u32(plus(plus(buildings, bonus), 100)) * u32(strength)) / 100;
}

} // namespace

namespace civ3::players {

// Its slot 0x14: whether it takes a city whose people would go over to it.
// It does from an enemy, with a wonder that works for it or that it built,
// with people of its race, or while it has fewer than twice the cities it
// is best off with.
bool accepts_converted_city(Player p, City city) {
	if (p.at_war()[city.owner()]) return true;
	for (int32_t b = 0; b < building_count(); ++b)
		if (counts(wonder_of(p, city, b))) return true;
	if (cities::count_citizens_of_race(city, p.race()) > 0) return true;
	const int32_t best = optimal_city_count(p);
	return p.city_count() < plus(best, best);
}

// Its slot 0x18: whether it razes a city it captures. Never its owner's
// last city or the last of the two players' on its landmass, one whose
// area has a tradable resource that its capital lacks, one with a wonder
// that works for it or that it built, or one of whose people at least half
// are of its race. It razes one with a wonder that no longer works that
// another built, and one whose culture is more the owner's and half of
// whose people are of the owner's race where the owner has more than twice
// its culture or the owner's people outnumber its own by two draws. Any
// other it razes once it has twice the cities it is best off with.
bool razes_captured_city(Player p, City city) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map();
	const int32_t owner = city.owner();
	const int16_t land = map::tile_at(int32_t{city.x()}, int32_t{city.y()}).get_landmass();
	if (civ3::player(u32(owner)).city_count() == 1) return false;
	const civ3::Ptr<Field<int32_t>> owner_on_land = civ3::player(u32(owner)).cities_on_landmass();
	if (plus(owner_on_land[u32(int32_t{land})], p.cities_on_landmass()[u32(int32_t{land})]) == 1)
		return false;

	if (const City capital{the_city_list().object(p.capital()).as<City>()}) {
		for (int32_t n = 0; n < city_area; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, plus(int32_t{city.x()}, civ3::deref(dx)));
			const int32_t y = map::wrap_y(map, plus(int32_t{city.y()}, civ3::deref(dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const Tile t = map::tile(map, index_of(map, x, y));
			const int32_t good = static_cast<int32_t>(t.get_resource());
			if (good == -1) continue;
			const biq::Resource record = civ3::the_scenario().resources()[u32(good)];
			if (!civ3::biq::resource::is_tradable(record)) continue;
			if (!cities::has_resource(capital, good)) return false;
		}
	}

	const auto wonders = [&](auto stop) {
		for (int32_t b = 0; b < building_count(); ++b)
			if (stop(wonder_of(p, city, b))) return true;
		return false;
	};
	if (wonders(counts)) return false;
	if (cities::count_citizens_of_race(city, p.race()) >= (city.population().size() + 1) / 2) return false;
	if (wonders([](Wonder w) { return w == Wonder::theirs; })) return true;

	if (city.culture()[u32(owner)] > city.culture()[u32(p.id())]) {
		const int32_t owner_race = civ3::player(u32(owner)).race();
		if (cities::count_citizens_of_race(city, owner_race) >= (city.population().size() + 1) / 2) {
			const int32_t culture = p.culture().total();
			if (civ3::player(u32(owner)).culture().total() > plus(culture, culture)) return true;
			const int32_t a = random::draw(the_game().random(), foreign_draw) & 0xFFFF;
			const int32_t b = random::draw(the_game().random(), foreign_draw) & 0xFFFF;
			const int32_t ours = cities::count_citizens_of_race(city, p.race());
			const int32_t theirs = cities::count_citizens_of_race(city, owner_race);
			if (static_cast<int32_t>(u32(theirs) - u32(ours)) >= a + b) return true;
		}
	}
	const int32_t best = optimal_city_count(p);
	return p.city_count() >= plus(best, best);
}

// Its slot 0x38: whether a deal between two AIs whose turn has passed
// ends, by the items of `theirs`, the other's side (its header's count of
// items, then the items), and of `mine`. A pact ends where the other is
// at war with a third player in the game that it is not at war with, or
// where it is at war with none; an alliance always; an embargo once it is
// no longer at war with its target; a resource it receives once it uses
// it [guess: has its own]. And a resource it gives once it no longer
// imports it [guess: has it].
bool deal_ends(Player p, TripleNode theirs, TripleNode mine, int32_t other) {
	const int32_t count = theirs.item()[1];
	TripleNode node = *theirs.next();
	for (int32_t walked = 0; walked < count; ++walked, node = *node.next()) {
		const TripleNode n = node;
		const int32_t arg = n.item()[1];
		switch (n.item()[0]) {
		case item_treaty:
			if (arg != treaty_pact) break;
			for (int32_t q = 1; q < int32_t{Player::count}; ++q)
				if (player_in_game(q) && q != p.id() && q != other && civ3::player(u32(other)).at_war()[u32(q)] &&
				    !p.at_war()[u32(q)])
					return true;
			if (war_count(p, true) == 0) return true;
			break;
		case item_alliance: return true;
		case item_embargo:
			if (!p.at_war()[u32(arg)]) return true;
			break;
		case item_strategic:
		case item_luxury:
			if (uses_received_resource(p, arg)) return true;
			break;
		default: break;
		}
	}
	node = *mine.next();
	for (int32_t k = 0, given = mine.item()[1]; k < given; ++k, node = *node.next()) {
		const TripleNode n = node;
		if ((n.item()[0] == item_strategic || n.item()[0] == item_luxury) && !imports_resource(p, n.item()[1]))
			return true;
	}
	return false;
}

// Its slot 0x2c: its rates set a tenth at a time, each step recomputing
// its economy, toward science while it has a tech to research (none: a
// tenth of science, toward luxury instead). Science first rises to two
// tenths at more than one war, three at one and four at none, from luxury
// before taxes. Without expenses, taxes go to the boosted rate; with a
// treasury above 32 a city (and 1000 over its wonders of small flag 8) and
// income to spare, a tenth of taxes goes to it, for science only where
// its research takes more than the RULE's least turns; while it loses
// money, the boosted rate (science only above the floor of its wars) goes
// back to taxes. With science boosted, luxury then moves a tenth toward its
// government's war weariness's toll (a step per war of weariness above 30,
// 60 and 120, more under one of high weariness, at most four), to science
// or else taxes, or from taxes where it has money to spare, else from
// science above the toll and the floor of its wars. The tail calls of the
// last recomputation are at the entry esp.
void balance_rates(Player p) {
	const biq::Government gov = civ3::the_scenario().governments()[u32(p.government())];
	const int32_t cap = gov.rate_cap();
	const auto recompute = [&] { recompute_economy(p); };
	const auto income = [&] { return compute_income(p); };
	// The least science of its wars.
	const auto war_floor = [&] {
		const int32_t wars = war_count(p, true);
		return wars > 1 ? 2 : wars == 1 ? 3 : 4;
	};
	// Gold above the reserve it keeps: 32 a city, and 1000 over its wonders.
	const auto rich = [&] {
		int32_t reserve = static_cast<int32_t>(u32(p.city_count()) << 5);
		const int32_t wonders = count_wonders_with_small_flag(p, 8u, City{0});
		if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
		return plus(p.gold_rest(), p.gold_key()) > reserve;
	};
	// A tenth from one rate to another.
	const auto shift = [&](Field<int32_t> to, Field<int32_t> from) {
		to = plus(to, 1);
		recompute();
		from = plus(from, -1);
		recompute();
	};
	const auto shift_last = [&](Field<int32_t> to, Field<int32_t> from) {
		to = plus(to, 1);
		recompute();
		from = plus(from, -1);
		recompute_economy(p);
	};

	const bool science = p.research() != civ3::the_scenario().tech_count();
	const Field<int32_t> boosted = science ? p.science_rate() : p.luxury_rate();
	if (!science) {
		p.science_rate() = 1;
		recompute();
	} else {
		while (p.science_rate() < war_floor() && p.science_rate() < cap) {
			if (p.luxury_rate() > 0) shift(p.science_rate(), p.luxury_rate());
			else if (p.tax_rate() > 0) shift(p.science_rate(), p.tax_rate());
		}
	}

	if (expenses(p) == 0) {
		while (p.tax_rate() > 0 && boosted < cap) shift(boosted, p.tax_rate());
	} else if (rich() && plus(plus(income(), p.gold_rest()), p.gold_key()) > 0) {
		if (income() > 0 && p.tax_rate() > 0 && boosted < cap &&
		    (!science || research_turns(p, p.research(), false) > the_scenario().rules().min_research_turns()))
			shift(boosted, p.tax_rate());
	} else if (income() < 0) {
		do {
			if (boosted <= (science ? war_floor() : 0) || p.tax_rate() >= cap) break;
			shift(p.tax_rate(), boosted);
		} while (income() < 0);
	}
	if (!science) return;

	int32_t toll = 0;
	if (const int32_t kind = gov.war_weariness()) {
		const int32_t high = kind == 2 ? 1 : 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
			if (!player_in_game(q) || !p.at_war()[u32(q)]) continue;
			const int32_t w = p.unknown_cb0()[u32(q)];
			if (w > 120) toll += 2 + high;
			else if (w > 60) toll += 1 + high;
			else if (w > 30) toll += high;
		}
		if (toll > 4) toll = 4;
	}
	const int32_t luxury = p.luxury_rate();
	if (luxury > toll) {
		if (p.science_rate() < cap) shift_last(p.science_rate(), p.luxury_rate());
		else if (p.tax_rate() < cap) shift_last(p.tax_rate(), p.luxury_rate());
		return;
	}
	if (luxury == toll || luxury >= cap) return;
	if (rich() && income() > 0) {
		if (p.tax_rate() > 0) shift_last(p.luxury_rate(), p.tax_rate());
		return;
	}
	const int32_t sci = p.science_rate();
	if (sci > toll && sci > war_floor()) shift_last(p.luxury_rate(), p.science_rate());
}

// Its slot 0x30: its espionage toward each player in the game it has
// contact with. At peace and with a diplomat that can act and gold above
// 16 a city (and 1000 over its wonders of small flag 8), it sets up an
// embassy where it has none, the other has a capital and its diplomats may
// (with a person, one draw in 64), and with a person's where it has one, a
// mission (choose_espionage) with gold above 64 a city. Toward a person,
// with a spy that can act and gold above 32 a city, it plants a spy where
// it has none and nothing of unknown_d90, the other has a capital and its
// spies may, on one draw in 16 (4 at war), and where it has one, a mission
// with gold above 64 a city.
void plan_espionage(Player p) {
	const auto above = [&](uint32_t shift) {
		int32_t reserve = static_cast<int32_t>(u32(p.city_count()) << shift);
		const int32_t wonders = count_wonders_with_small_flag(p, 8u, City{0});
		if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
		return plus(p.gold_key(), p.gold_rest()) > reserve;
	};
	const auto may = [&](int32_t mission, Espionage e) {
		return (the_scenario().espionage()[u32(mission)].performed_by() & e.kind()) != 0;
	};
	const auto draw = [&](uint32_t n) { return random::draw(the_game().random(), n) & 0xFFFF; };
	const auto human = [&](int32_t q) { return (the_game().human_players() & bit(civ3::player(u32(q)).id())) != 0; };
	const auto can_act = [&](Espionage e) { return e.can_run_mission() != 0; };
	const gaddr<EspionageChoice> none(nullptr);
	const Espionage diplomat = p.espionage()[0], spy = p.espionage()[1];
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!player_in_game(q) || !(p.contact()[u32(q)] & Player::has_contact)) continue;
		if (!p.at_war()[u32(q)] && can_act(diplomat) && above(4)) {
			if (!p.embassy()[u32(q)] && civ3::player(u32(q)).capital() != -1 &&
			    may(espionage::mission::establish_embassy, diplomat) && (!human(q) || draw(0x40) == 0))
				espionage::start(diplomat, int32_t{espionage::mission::establish_embassy}, q, none);
			if (human(q) && p.embassy()[u32(q)] && !p.at_war()[u32(q)] && above(6))
				choose_espionage(p, diplomat, q);
		}
		if (!human(q) || !can_act(spy) || !above(5)) continue;
		if (!p.spy()[u32(q)]) {
			if (!p.unknown_d90()[u32(q)] && civ3::player(u32(q)).capital() != -1 &&
			    may(espionage::mission::plant_spy, spy) && draw(p.at_war()[u32(q)] ? 4 : 16) == 0)
				espionage::start(spy, int32_t{espionage::mission::plant_spy}, q, none);
			if (!p.spy()[u32(q)]) continue;
		}
		if (above(6)) choose_espionage(p, spy, q);
	}
}

// Its slot 0x34: the unit it would disband first, the one of the highest
// score of its units of its own race (not in an army, carrying none,
// escorting only in a city, of neither ability 0x1d nor 0xd); none without
// one. A
// unit's worth (10000; 625 for offence, 312 on a landmass of bit 0 of
// unknown_1600) falls for a defender that its city needs (its capital's,
// the city's best defender while it has no more of them than it wants,
// and by the defenders on its tile, the fewer the more, and with an enemy
// near), a landmass of that bit, and its type's strategies (some by its
// counts of units of strategies 10, 12 and 13); it rises with a fighter's
// experience. The score is the worth over the type's population cost plus
// one (a sixteenth for a named unit), the distance to its nearest city (a
// quarter for a fighter at sea or on a landmass of bit 1), one, and 500
// over its cost but for the battle-created type; doubled on a landmass
// without its cities, but for a type of strategy 13 or a unit at sea.
Unit unit_to_disband(Player p) {
	const IdList units = the_unit_list();
	const Map map = the_map();
	int32_t best = 0;
	Unit chosen = Unit::none();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (!u || u.owner() != p.id()) continue;
		if (units::containing_army(u) || units::carried_count(u) != 0) continue;
		if (u.race() != p.race()) continue;
		const auto tile = [&] { return map::tile(map, index_of(map, u.x(), u.y())); };
		if (units::escortee(u) != -1 && !tile::has_city(tile())) continue;
		if (units::has_ability(u, 0x1d) || units::has_ability(u, 0xd)) continue;
		const int32_t land = tile().get_landmass();
		const auto landmass_bits = [&] { return p.unknown_1600()[u32(land)].get(); };
		const biq::UnitType type = civ3::the_scenario().unit_types()[u32(u.type())];

		int32_t v = 10000;
		if (type.ai_strategies() & 1) v = (landmass_bits() & 1) ? 312 : 625;
		if (type.ai_strategies() & 2) {
			if (const City city = map::city_at(u.x(), u.y())) {
				if (city.id() == civ3::player(u32(city.owner())).capital()) v /= 2;
				const int32_t defender = static_cast<int32_t>(city.best_defender(0, 0));
				if (u.type() == defender) {
					const int32_t have = map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, 1u, defender, -1, -1);
					if (have <= static_cast<int32_t>(city.defenders_wanted())) v /= 8;
				}
				const int32_t guards = civ3::units::count_at(u, 3, 1, -1, -1);
				if (guards <= 1) v /= 256;
				else if (guards == 2) v /= 64;
				else if (static_cast<uint8_t>(civ3::players::find_enemy_near(p, u32(int32_t{city.x()}), u32(int32_t{city.y()}), true, true, false, false, false, 0x31, gaddr<int32_t>(nullptr))))
					v /= 64;
				else if (guards == 3) v /= 16;
				else if (guards == 4) v /= 8;
				else if (guards == 5) v /= 4;
				else if (guards == 6) v /= 2;
			} else {
				v /= 16;
			}
			if (landmass_bits() & 1) v /= 2;
		}
		const uint32_t s = type.ai_strategies();
		const auto has = [&](int k) { return (s >> k) & 1; };
		if (has(2)) v /= 2;
		if (has(4)) v /= 128;
		if (has(5)) v /= 2;
		if (has(6)) v /= 4;
		if (has(7)) v /= 8;
		if (has(8)) v /= 16;
		if (has(9)) v /= 2;
		if (has(10)) {
			const int16_t n = p.units_by_strategy()[10];
			v /= n > 2 ? 8 : n > 1 ? 16 : 32;
		}
		if (has(11)) v /= 32;
		if (has(12)) {
			const int32_t cities = p.city_count(), n = p.units_by_strategy()[12];
			const auto above = [&](int32_t k) { return n > static_cast<int32_t>(u32(cities) * u32(k)) / 6 + 1; };
			if (!above(6)) v /= above(5) ? 2 : above(4) ? 4 : above(3) ? 8 : above(2) ? 16 : above(1) ? 32 : 64;
		}
		if (has(13)) {
			const int16_t n = p.units_by_strategy()[13];
			v /= n < 2 ? 64 : n < 4 ? 32 : n < 8 ? 16 : 8;
		}
		if (has(14)) v /= 256;
		if (has(15)) v /= 64;
		if (has(16)) v /= 64;
		if (has(17)) v /= 16;
		const auto fighter = [&] {
			return units::attack_strength(u) > 0 || units::defence_strength(u) > 0;
		};
		if (fighter()) {
			switch (u.experience()) {
			case 0: v = plus(v, v); break;
			case 2: v /= 2; break;
			case 3: v /= 4; break;
			default: break;
			}
		}
		int32_t worth = quotient(v, plus(type.population_cost(), 1), "player_unit_to_disband");
		if (!u.name().get().empty()) worth /= 16;
		civ3::map::nearest_city(u.x(), u.y(), p.id(), -1, -1, -1, civ3::City(0));
		int32_t score = civ3::map::nearest_city_distance();
		const auto at_sea = [&] { return static_cast<uint8_t>(tile().is_water()) != 0; };
		if (fighter() && (at_sea() || (landmass_bits() & 2))) score /= 4;
		score = plus(plus(score, worth), 1);
		if (u.type() != the_scenario().rules().battle_created_unit())
			score = plus(score, quotient(500, unit_cost(p, u.type(), false), "player_unit_to_disband"));
		if (!at_sea() && !has(13) && p.cities_on_landmass()[u32(land)] == 0) score = plus(score, score);
		if (score > best) best = score, chosen = u;
	}
	return chosen;
}

// Its slot 0x4c: the weakest city on a landmass of the players it is at
// war with or plots war against (contact bit 0x20), by the strength of the
// land units in it that it sees (not in armies) and the defence bonuses of
// its river and buildings; its id, or -1 for none.
int32_t weakest_target_city(Player p, int32_t landmass) {

	civ3::storage_t<int32_t> walk_storage{};
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	const IdList cities = the_city_list();
	int32_t weakest = INT32_MAX;
	City found = City::none();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city) continue;
		const int32_t owner = city.owner();
		if (!p.at_war()[u32(owner)] && !(p.contact()[u32(owner)] & Player::war_plotted)) continue;
		if (map::tile_at(int32_t{city.x()}, int32_t{city.y()}).get_landmass() != landmass) continue;
		const int32_t v = defence_of(walk, p, city);
		if (v < weakest) weakest = v, found = city;
	}
	return found ? found.id() : -1;
}

// Its slot 0x60 (#63): its units' standing orders, those with moves left
// that a network game is not busy with. The first pass carries out the
// workers' jobs (states first_job to last_job, Unit::take_turn_slot); the other
// runs passes 0 to 14 of the others' orders (Unit::standing_orders_slot), but
// for a person's units not automated that are without orders, fortified or
// of state 0x0f.
void run_unit_orders(Player p, bool first) {
	const IdList units = the_unit_list();
	const auto moves_left = [&](Unit u) {
		const int32_t used = u.moves_used();
		return minus(units::max_move_points(u), used);
	};
	const auto busy = [&](Unit u) {
		if (!civ3::net::is_multiplayer()) return false;
		if (!civ3::net::is_multiplayer()) return true;
		return static_cast<uint8_t>(net::unit_busy(the_mp_object(), u.id())) != 0;
	};
	const auto job = [](int32_t state) { return state >= Unit::first_job && state <= Unit::last_job; };
	if (first) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (!u || u.owner() != p.id()) continue;
			if (civ3::clamp_int(moves_left(u), 0, 9999) <= 0) continue;
			if (busy(u)) continue;
			if (job(u.state())) u.take_turn();
		}
		return;
	}
	for (int32_t pass = 0; pass < order_passes; ++pass) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (!u || u.owner() != p.id()) continue;
			if (moves_left(u) <= 0) continue;
			if (job(u.state()) || busy(u)) continue;
			if ((the_game().human_players() & bit(civ3::player(u32(u.owner())).id())) && !u.automated()) {
				const int32_t state = u.state();
				if (state == Unit::no_orders || state == Unit::fortified || state == state_0f) continue;
			}
			u.standing_orders(pass);
		}
	}
}

// The city it would attack on a landmass (0x00443f80), of the players it
// is at war with or plots war against: the one whose value most outweighs
// its defence. The value is its units' attack on the landmass by their hit
// points over their distance (doubled where the steps sum to one), raised
// by a tradable resource in the city's area (an eighth each) and a wonder
// that works for it (a quarter each), and by the game's flags: units of
// filter 0x12 in it (0x800: half, 0x1000: a quarter each up to four), a
// tile of victory_location (0x22000: doubled), units of filter 0x13 (0x24000:
// doubled). The defence is defence_of in elite hit points, rounded and at
// least one, or itself where none; the value is over it plus three. Its id,
// or -1 for none.
int32_t best_target_city(Player p, int32_t landmass) {

	civ3::storage_t<int32_t> walk_storage{};
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map();
	const IdList cities = the_city_list(), units = the_unit_list();
	int32_t best = 0;
	City found = City::none();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city) continue;
		const int32_t owner = city.owner();
		if (!p.at_war()[u32(owner)] && !(p.contact()[u32(owner)] & Player::war_plotted)) continue;
		const int32_t cx = city.x(), cy = city.y();
		if (map::tile_at(cx, cy).get_landmass() != landmass) continue;

		int32_t value = 0;
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || u.owner() != p.id()) continue;
			if (map::tile_at(u.x(), u.y()).get_landmass() != landmass) continue;
			if (u.x() == cx && u.y() == cy) continue;
			const biq::UnitType type = civ3::the_scenario().unit_types()[u32(u.type())];
			if (type.unit_class() != biq::UnitType::land || units::containing_army(u)) continue;
			const int32_t left = minus(units::max_hit_points(u), u.damage());
			const int32_t hp = civ3::clamp_int(left, 0, 9999);
			const int32_t attack = static_cast<int32_t>(u32(units::attack_strength(u)) * u32(hp));
			const int32_t distance = map::distance(map, u.x(), u.y(), cx, cy);
			const int32_t steps =
			    civ3::map::distance_sum(map, u.x(), u.y(), cx, cy);
			const int32_t reach = quotient(static_cast<int32_t>(u32(attack) * 100), distance, "player_best_target_city");
			value = plus(value, static_cast<int32_t>(u32(steps == 1 ? 2 : 1) * u32(reach)));
		}
		for (int32_t n = 0; n < city_area; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, plus(cx, civ3::deref(dx)));
			const int32_t y = map::wrap_y(map, plus(cy, civ3::deref(dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const Tile t = map::tile(map, index_of(map, x, y));
			const int32_t good = static_cast<int32_t>(t.get_resource());
			if (good == -1) continue;
			const biq::Resource record = civ3::the_scenario().resources()[u32(good)];
			if (civ3::biq::resource::is_tradable(record))
				value = static_cast<int32_t>(u32(value) * 9) / 8;
		}
		for (int32_t b = 0; b < building_count(); ++b) {
			const biq::Building r = building(b);
			if ((r.characteristics() & building_wonder) != building_wonder) continue;
			if (!cities::has_improvement(city, b, false)) continue;
			if (r.required_government() != -1 && r.required_government() != p.government()) continue;
			if (r.obsolete_by() == -1 || !has_tech(p, r.obsolete_by()))
				value = static_cast<int32_t>(u32(value) * 5) / 4;
		}
		const auto here = [&](uint32_t filter) {
			return map::count_units_at(cx, cy, filter, p.id(), -1, -1);
		};
		const uint32_t flags = the_game().flags();
		if (flags & game_flag_0800) {
			if (here(0x12) > 0) value = static_cast<int32_t>(u32(value) * 3) / 2;
		} else if (flags & game_flag_1000) {
			const int32_t n = here(0x12);
			if (n > 0) value = static_cast<int32_t>(u32(std::min(n, 4) + 4) * u32(value)) / 4;
		}
		if ((the_game().flags() & game_flags_22000) &&
		    static_cast<uint8_t>(map::tile(map, index_of(map, cx, cy)).has_victory_location()))
			value = plus(value, value);
		if ((the_game().flags() & game_flags_24000) && here(0x13) > 0) value = plus(value, value);

		int32_t defence = defence_of(walk, p, city);
		if (defence > 0) {
			const int32_t elite = the_scenario().experience()[3].base_hit_points();
			const int32_t rounded = quotient(plus(elite / 2, defence), elite, "player_best_target_city");
			defence = rounded >= 1 ? rounded : 1;
		}
		const int32_t score = quotient(value, plus(defence, 3), "player_best_target_city");
		if (score > best) best = score, found = city;
	}
	return found ? found.id() : -1;
}

// Its slot 0x44: its landmasses' bits (unknown_1600). Each with its cities
// is threatened where an enemy at war with it holds a tile of its
// territory there (map_military_owner_at). With `targets`, its targets are
// chosen anew: where it has cities or units of offence there, the city it
// would attack (best_target_city, bit 2), else its foes' weakest city
// (weakest_target_city, bit 4), in unknown_1608; and its foes' weakest city
// again in unknown_160c.
void recompute_landmasses(Player p, bool targets) {
	const Map map = the_map();
	const IdList units = the_unit_list();
	const auto bits = [&](int32_t land) -> civ3::Field<int32_t> { return p.unknown_1600()[u32(land)]; };
	for (int32_t land = 0; land < continent_count(map); ++land) {
		bits(land) = bits(land) & ~landmass_threatened;
		if (p.cities_on_landmass()[u32(land)] > 0) {
			for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t y = quotient(i & 0xFFFF, half, "player_recompute_landmasses");
				const int32_t x = (y & 1) + 2 * ((i & 0xFFFF) % half);
				const int32_t at = index_of(map, x, y);
				if (map::tile(map, at).get_landmass() != land || (bits(land) & landmass_threatened)) continue;
				const int32_t own = p.id();
				const Tile t = map::tile(map, at);
				if ((static_cast<uint32_t>(t.get_territory()) & 0xFF) != u32(own)) continue;
				const int32_t holder = static_cast<int32_t>(
				    static_cast<uint32_t>(civ3::map::military_owner_at(static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), p.id(), true)));
				if (holder != -1 && holder != p.id() && p.at_war()[u32(holder)]) bits(land) = bits(land) | landmass_threatened;
			}
		}
		if (!targets) continue;
		bits(land) = bits(land) & ~(landmass_target | landmass_weakest);
		p.unknown_1608()[u32(land)] = -1;
		p.unknown_160c()[u32(land)] = -1;
		bool attackers = p.cities_on_landmass()[u32(land)] != 0;
		for (int32_t id = 0; !attackers && id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (!u || u.owner() != p.id()) continue;
			if (!(civ3::the_scenario().unit_types()[u32(u.type())].ai_strategies() & 1)) continue;
			if (map::tile(map, index_of(map, u.x(), u.y())).get_landmass() == land) attackers = true;
		}
		if (attackers) {
			const int32_t target = best_target_city(p, land);
			if (target != -1) {
				p.unknown_1608()[u32(land)] = target;
				bits(land) = bits(land) | landmass_target;
			}
		} else {
			const int32_t target = static_cast<int32_t>(p.weakest_target_city(land));
			if (target != -1) {
				p.unknown_1608()[u32(land)] = target;
				bits(land) = bits(land) | landmass_weakest;
			}
		}
		const int32_t weakest = static_cast<int32_t>(p.weakest_target_city(land));
		if (weakest != -1) p.unknown_160c()[u32(land)] = weakest;
	}
}

} // namespace civ3::players

