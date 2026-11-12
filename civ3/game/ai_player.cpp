// The AI player's choices that its vtable holds (civ3/include/civ3/game/
// player.h): whether it takes a city whose people go over to it and whether
// it razes one it captures, whether a deal between two AIs ends, its rates,
// its espionage, the unit it would disband first, its landmasses' threats
// and target cities, and its units' standing orders.
//
// As in player_ai.cpp, another player's fields are read at the players_
// globals where the original indexes them by a player, and through the
// player's address where it has one.

#include "civ3/game/ai.h"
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
#include "civ3/override.h"

#include <algorithm>
#include <climits>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(player_find_enemy_near);
CIV3_RECOMPILED(clamp_int);
CIV3_RECOMPILED(mp_unit_busy);
CIV3_RECOMPILED(count_units_at_unit);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(map_distance_sum);
CIV3_RECOMPILED(map_military_owner_at);
CIV3_RECOMPILED(map_river_defence_bonus);
CIV3_HAND_WRITTEN(resource_is_tradable);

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
using rc::Cpu;
namespace biq = civ3::biq;
namespace globals = civ3::globals;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The deal items that end_deals weighs (as ai_diplomacy.cpp): a treaty of
// a pact, an alliance, an embargo, and the two kinds of resources.
constexpr int32_t item_treaty = 0, item_alliance = 1, item_embargo = 2, item_strategic = 5, item_luxury = 6;
constexpr int32_t treaty_pact = 1;
// The BLDG characteristic of a wonder.
constexpr uint32_t building_wonder = 4;
// The game's flags under which the AI's targets weigh the units of
// filters 0x12 and 0x13 and the tiles of unknown_22 [what: not known].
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
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * player_size + offset};
}
bool in_game(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).player_bits() & bit(others<int32_t>(c, globals::players_id, q))) != 0;
}
biq::Building building(const Cpu& c, int32_t b) { return Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)]; }
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_building_count); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

// A wonder of the city as p sees it: one that works for it (of its
// government or none, and not made obsolete by a tech it has), one that no
// longer does that it built, or one that another built.
enum class Wonder { absent, working, ours, theirs };
Wonder wonder_of(Cpu& c, uint32_t depth, Player p, City city, int32_t b) {
	using namespace civ3;
	const biq::Building r = building(c, b);
	if ((r.characteristics() & building_wonder) != building_wonder) return Wonder::absent;
	if (!direct_at<cities::has_improvement>(c, depth, city, b, false)) return Wonder::absent;
	if (r.required_government() == -1 || r.required_government() == p.government()) {
		if (r.obsolete_by() == -1 || !direct_at<players::has_tech>(c, depth, p, r.obsolete_by())) return Wonder::working;
	}
	return city.buildings().entries()[u32(b)].civ() == p.id() ? Wonder::ours : Wonder::theirs;
}
bool counts(Wonder w) { return w == Wonder::working || w == Wonder::ours; }

// A city's defence as the AI sees it: the strength of the land units in it
// that p sees, not in armies, by the defence bonuses of its river and its
// buildings, in percent.
int32_t defence_of(Cpu& c, uint32_t depth, const civ3::units::Stack& walk, Player p, City city) {
	using namespace civ3;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const int32_t x = city.x(), y = city.y();
	int32_t strength = 0;
	if (direct_at<map::in_bounds>(c, depth, map, x, y)) {
		for (int32_t id = walk.first(direct_at<map::tile>(c, depth, map, index_of(map, x, y)), depth); id != -1; id = walk.after()) {
			const Unit u{c.mem, units.object(id)};
			if (!u || !direct_at<units::is_visible_to>(c, depth, u, p.id(), 1u)) continue;
			const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
			if (type.unit_class() != biq::UnitType::land || direct_at<units::containing_army>(c, depth, u)) continue;
			strength = plus(strength, units::defender_strength(c, u, depth));
		}
	}
	int32_t bonus = static_cast<int32_t>(call_at(c, depth, civ3_map_river_defence_bonus, {~0u, ~0u, u32(x), u32(y)}));
	const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, x, y));
	if (static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_river)))
		bonus = plus(bonus, the_scenario(c).rules().river_defence_bonus() / 2);
	const int32_t buildings = direct_at<map::building_defence_bonus_at>(c, depth, x, y, int32_t{city.owner()});
	return static_cast<int32_t>(u32(plus(plus(buildings, bonus), 100)) * u32(strength)) / 100;
}

} // namespace

namespace civ3::players {

// Its slot 0x14: whether it takes a city whose people would go over to it.
// It does from an enemy, with a wonder that works for it or that it built,
// with people of its race, or while it has fewer than twice the cities it
// is best off with.
bool accepts_converted_city(Cpu& c, Player p, City city) {
	constexpr uint32_t depth = 0x10;
	if (p.at_war()[city.owner()]) return true;
	for (int32_t b = 0; b < building_count(c); ++b)
		if (counts(wonder_of(c, depth, p, city, b))) return true;
	if (direct_at<cities::count_citizens_of_race>(c, depth, city, p.race()) > 0) return true;
	const int32_t best = direct_at<optimal_city_count>(c, depth, p);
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
//
// The original keeps its capital, then the wonders' offset in the city's
// records, then its race and its people's count in the city's argument slot.
bool razes_captured_city(Cpu& c, Player p, City city) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t entry = c.esp;
	Field<uint32_t> slot(c.mem, entry + 4);
	const gaddr<int32_t> dx(entry - 8), dy(entry - 4);
	const Map map = the_map(c);
	const int32_t owner = city.owner();
	const int16_t land = direct_at<map::tile_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}).landmass_of(c);
	if (others<int32_t>(c, globals::players_city_count, owner) == 1) return false;
	const uint32_t owner_on_land = others<uint32_t>(c, globals::players_cities_on_landmass, owner);
	if (plus(Field<int32_t>(c.mem, owner_on_land + u32(int32_t{land}) * 4), p.cities_on_landmass()[u32(int32_t{land})]) == 1)
		return false;

	if (const City capital{c.mem, the_city_list(c).object(p.capital())}) {
		slot = capital.addr;
		for (int32_t n = 0; n < city_area; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, Field<int32_t>(c.mem, dx.addr)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, Field<int32_t>(c.mem, dy.addr)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, x, y));
			const int32_t good = static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_resource));
			if (good == -1) continue;
			const uint32_t record = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(good)].addr;
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, record))) continue;
			if (!direct_at<cities::has_resource>(c, depth, capital, good)) return false;
		}
	}

	// The walks over the wonders keep their offset in the slot.
	const auto wonders = [&](auto stop) {
		for (int32_t b = 0; b < building_count(c); ++b) {
			slot = u32(b) * sizeof(BuildingEntry::Layout);
			if (stop(wonder_of(c, depth, p, city, b))) return true;
		}
		if (building_count(c) > 0) slot = u32(building_count(c)) * sizeof(BuildingEntry::Layout);
		return false;
	};
	if (wonders(counts)) return false;
	if (direct_at<cities::count_citizens_of_race>(c, depth, city, p.race()) >= (city.population().size() + 1) / 2) return false;
	if (wonders([](Wonder w) { return w == Wonder::theirs; })) return true;

	if (city.culture()[u32(owner)] > city.culture()[u32(p.id())]) {
		const int32_t owner_race = others<int32_t>(c, globals::players_race, owner);
		if (direct_at<cities::count_citizens_of_race>(c, depth, city, owner_race) >= (city.population().size() + 1) / 2) {
			const int32_t culture = p.culture().total();
			if (others<int32_t>(c, globals::players_culture, owner, 0x20) > plus(culture, culture)) return true;
			slot = u32(p.race());
			const int32_t a = direct_at<random::draw>(c, depth, the_game(c).random(), foreign_draw) & 0xFFFF;
			const int32_t b = direct_at<random::draw>(c, depth, the_game(c).random(), foreign_draw) & 0xFFFF;
			const int32_t ours = direct_at<cities::count_citizens_of_race>(c, depth, city, p.race());
			slot = u32(ours);
			const int32_t theirs = direct_at<cities::count_citizens_of_race>(c, depth, city, owner_race);
			if (static_cast<int32_t>(u32(theirs) - u32(ours)) >= a + b) return true;
		}
	}
	const int32_t best = direct_at<optimal_city_count>(c, depth, p);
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
//
// The original counts the walk of `theirs` in that argument's slot.
bool deal_ends(Cpu& c, Player p, TripleNode theirs, TripleNode mine, int32_t other) {
	constexpr uint32_t depth = 0x18;
	Field<int32_t> walked(c.mem, c.esp + 4);
	const int32_t count = theirs.item()[1];
	uint32_t node = theirs.next().get();
	walked = 0;
	for (; walked < count; walked = walked + 1, node = TripleNode{c.mem, node}.next().get()) {
		const TripleNode n{c.mem, node};
		const int32_t arg = n.item()[1];
		switch (n.item()[0]) {
		case item_treaty:
			if (arg != treaty_pact) break;
			for (int32_t q = 1; q < int32_t{Player::count}; ++q)
				if (in_game(c, q) && q != p.id() && q != other && others<uint8_t>(c, globals::players_at_war, other, u32(q)) &&
				    !p.at_war()[u32(q)])
					return true;
			if (direct_at<war_count>(c, depth, p, true) == 0) return true;
			break;
		case item_alliance: return true;
		case item_embargo:
			if (!p.at_war()[u32(arg)]) return true;
			break;
		case item_strategic:
		case item_luxury:
			if (direct_at<uses_received_resource>(c, depth, p, arg)) return true;
			break;
		default: break;
		}
	}
	node = mine.next().get();
	for (int32_t k = 0, given = mine.item()[1]; k < given; ++k, node = TripleNode{c.mem, node}.next().get()) {
		const TripleNode n{c.mem, node};
		if ((n.item()[0] == item_strategic || n.item()[0] == item_luxury) && !direct_at<imports_resource>(c, depth, p, n.item()[1]))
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
void balance_rates(Cpu& c, Player p) {
	constexpr uint32_t depth = 0x18;
	const biq::Government gov = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(p.government())];
	const int32_t cap = gov.rate_cap();
	const auto recompute = [&] { direct_at<recompute_economy>(c, depth, p); };
	const auto income = [&] { return direct_at<compute_income>(c, depth, p); };
	// The least science of its wars.
	const auto war_floor = [&] {
		const int32_t wars = direct_at<war_count>(c, depth, p, true);
		return wars > 1 ? 2 : wars == 1 ? 3 : 4;
	};
	// Gold above the reserve it keeps: 32 a city, and 1000 over its wonders.
	const auto rich = [&] {
		int32_t reserve = static_cast<int32_t>(u32(p.city_count()) << 5);
		const int32_t wonders = direct_at<count_wonders_with_small_flag>(c, depth, p, 8u, City{c.mem, 0});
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
		direct<recompute_economy>(c, p);
	};

	const bool science = p.research() != Field<int32_t>(c.mem, globals::scenario_tech_count);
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

	if (direct_at<expenses>(c, depth, p) == 0) {
		while (p.tax_rate() > 0 && boosted < cap) shift(boosted, p.tax_rate());
	} else if (rich() && plus(plus(income(), p.gold_rest()), p.gold_key()) > 0) {
		if (income() > 0 && p.tax_rate() > 0 && boosted < cap &&
		    (!science || direct_at<research_turns>(c, depth, p, p.research(), false) > the_scenario(c).rules().min_research_turns()))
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
			if (!in_game(c, q) || !p.at_war()[u32(q)]) continue;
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
void plan_espionage(Cpu& c, Player p) {
	constexpr uint32_t depth = 0x18;
	const auto above = [&](uint32_t shift) {
		int32_t reserve = static_cast<int32_t>(u32(p.city_count()) << shift);
		const int32_t wonders = direct_at<count_wonders_with_small_flag>(c, depth, p, 8u, City{c.mem, 0});
		if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
		return plus(p.gold_key(), p.gold_rest()) > reserve;
	};
	const auto may = [&](int32_t mission, Espionage e) {
		return (the_scenario(c).espionage()[u32(mission)].performed_by() & e.kind()) != 0;
	};
	const auto draw = [&](uint32_t n) { return direct_at<random::draw>(c, depth, the_game(c).random(), n) & 0xFFFF; };
	const auto human = [&](int32_t q) { return (the_game(c).human_players() & bit(others<int32_t>(c, globals::players_id, q))) != 0; };
	const auto can_act = [&](Espionage e) { return static_cast<uint8_t>(virtual_at(c, depth, e.addr, Espionage::can_act)) != 0; };
	const gaddr<EspionageChoice> none(0);
	const Espionage diplomat = p.espionage()[0], spy = p.espionage()[1];
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (!in_game(c, q) || !(p.contact()[u32(q)] & Player::has_contact)) continue;
		if (!p.at_war()[u32(q)] && can_act(diplomat) && above(4)) {
			if (!p.embassy()[u32(q)] && others<int32_t>(c, globals::players_capital, q) != -1 &&
			    may(espionage::mission::establish_embassy, diplomat) && (!human(q) || draw(0x40) == 0))
				direct_at<espionage::start>(c, depth, diplomat, int32_t{espionage::mission::establish_embassy}, q, none);
			if (human(q) && p.embassy()[u32(q)] && !p.at_war()[u32(q)] && above(6))
				direct_at<choose_espionage>(c, depth, p, diplomat, q);
		}
		if (!human(q) || !can_act(spy) || !above(5)) continue;
		if (!p.spy()[u32(q)]) {
			if (!p.unknown_d90()[u32(q)] && others<int32_t>(c, globals::players_capital, q) != -1 &&
			    may(espionage::mission::plant_spy, spy) && draw(p.at_war()[u32(q)] ? 4 : 16) == 0)
				direct_at<espionage::start>(c, depth, spy, int32_t{espionage::mission::plant_spy}, q, none);
			if (!p.spy()[u32(q)]) continue;
		}
		if (above(6)) direct_at<choose_espionage>(c, depth, p, spy, q);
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
uint32_t unit_to_disband(Cpu& c, Player p) {
	constexpr uint32_t depth = 0x28;
	const IdList units = the_unit_list(c);
	const Map map = the_map(c);
	int32_t best = 0;
	uint32_t chosen = 0;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u{c.mem, units.object(id)};
		if (!u || u.owner() != p.id()) continue;
		if (direct_at<units::containing_army>(c, depth, u) || direct_at<units::carried_count>(c, depth, u) != 0) continue;
		if (u.race() != p.race()) continue;
		const auto tile = [&] { return direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())); };
		if (direct_at<units::escortee>(c, depth, u) != -1 && !direct_at<tile::has_city>(c, depth, tile())) continue;
		if (direct_at<units::has_ability>(c, depth, u, 0x1d) || direct_at<units::has_ability>(c, depth, u, 0xd)) continue;
		const int32_t land = tile().landmass_of(c);
		const auto landmass_bits = [&] { return p.unknown_1600()[u32(land)]; };
		const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];

		int32_t v = 10000;
		if (type.ai_strategies() & 1) v = (landmass_bits() & 1) ? 312 : 625;
		if (type.ai_strategies() & 2) {
			if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
				if (city.id() == others<int32_t>(c, globals::players_capital, city.owner())) v /= 2;
				const int32_t defender = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::best_defender, {0, 0}));
				if (u.type() == defender) {
					const int32_t have = direct_at<map::count_units_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}, 1u, defender, -1, -1);
					if (have <= static_cast<int32_t>(virtual_at(c, depth, city.addr, City::defenders_wanted))) v /= 8;
				}
				const int32_t guards = static_cast<int32_t>(call_at(c, depth, civ3_count_units_at_unit, {u.addr, 3, 1, ~0u, ~0u}));
				if (guards <= 1) v /= 256;
				else if (guards == 2) v /= 64;
				else if (static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, p.addr,
				                                        {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 1, 1, 0, 0, 0, 0x31, 0})))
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
			return direct_at<units::attack_strength>(c, depth, u) > 0 || direct_at<units::defence_strength>(c, depth, u) > 0;
		};
		if (fighter()) {
			switch (u.experience()) {
			case 0: v = plus(v, v); break;
			case 2: v /= 2; break;
			case 3: v /= 4; break;
			default: break;
			}
		}
		int32_t worth = quotient(c, v, plus(type.population_cost(), 1), "player_unit_to_disband");
		if (!u.name().get().empty()) worth /= 16;
		call_at(c, depth, civ3_find_nearest_city, {u32(u.x()), u32(u.y()), u32(p.id()), ~0u, ~0u, ~0u, 0});
		int32_t score = Field<int32_t>(c.mem, globals::nearest_city_distance);
		const auto at_sea = [&] { return static_cast<uint8_t>(virtual_at(c, depth, tile().addr, Tile::is_water)) != 0; };
		if (fighter() && (at_sea() || (landmass_bits() & 2))) score /= 4;
		score = plus(plus(score, worth), 1);
		if (u.type() != the_scenario(c).rules().battle_created_unit())
			score = plus(score, quotient(c, 500, direct_at<unit_cost>(c, depth, p, u.type(), false), "player_unit_to_disband"));
		if (!at_sea() && !has(13) && p.cities_on_landmass()[u32(land)] == 0) score = plus(score, score);
		if (score > best) best = score, chosen = u.addr;
	}
	return chosen;
}

// Its slot 0x4c: the weakest city on a landmass of the players it is at
// war with or plots war against (contact bit 0x20), by the strength of the
// land units in it that it sees (not in armies) and the defence bonuses of
// its river and buildings; its id, or -1 for none.
int32_t weakest_target_city(Cpu& c, Player p, int32_t landmass) {
	constexpr uint32_t depth = 0x2c;
	const uint32_t entry = c.esp;
	const units::Stack walk{c, entry - 0x1c};
	const IdList cities = the_city_list(c);
	int32_t weakest = INT32_MAX;
	uint32_t found = 0;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city) continue;
		const int32_t owner = city.owner();
		if (!p.at_war()[u32(owner)] && !(p.contact()[u32(owner)] & Player::war_plotted)) continue;
		if (direct_at<map::tile_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}).landmass_of(c) != landmass) continue;
		const int32_t v = defence_of(c, depth, walk, p, city);
		if (v < weakest) weakest = v, found = city.addr;
	}
	return found ? City{c.mem, found}.id() : -1;
}

// Its slot 0x60 (#63): its units' standing orders, those with moves left
// that a network game is not busy with. The first pass carries out the
// workers' jobs (states first_job to last_job, Unit::take_turn); the other
// runs passes 0 to 14 of the others' orders (Unit::standing_orders), but
// for a person's units not automated that are without orders, fortified or
// of state 0x0f.
void run_unit_orders(Cpu& c, Player p, bool first) {
	const IdList units = the_unit_list(c);
	const auto moves_left = [&](uint32_t depth, Unit u) {
		const int32_t used = u.moves_used();
		return minus(direct_at<units::max_move_points>(c, depth, u), used);
	};
	const auto busy = [&](uint32_t depth, Unit u) {
		if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) return false;
		if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) return true;
		return static_cast<uint8_t>(method_at(c, depth, civ3_mp_unit_busy, globals::mp_object, {u32(u.id())})) != 0;
	};
	const auto job = [](int32_t state) { return state >= Unit::first_job && state <= Unit::last_job; };
	if (first) {
		constexpr uint32_t depth = 0x10;
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u{c.mem, units.object(id)};
			if (!u || u.owner() != p.id()) continue;
			if (static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(moves_left(depth, u)), 0, 9999})) <= 0) continue;
			if (busy(depth, u)) continue;
			if (job(u.state())) virtual_at(c, depth, u.addr, Unit::take_turn);
		}
		return;
	}
	constexpr uint32_t depth = 0x14;
	for (int32_t pass = 0; pass < order_passes; ++pass) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u{c.mem, units.object(id)};
			if (!u || u.owner() != p.id()) continue;
			if (moves_left(depth, u) <= 0) continue;
			if (job(u.state()) || busy(depth, u)) continue;
			if ((the_game(c).human_players() & bit(others<int32_t>(c, globals::players_id, u.owner()))) && !u.automated()) {
				const int32_t state = u.state();
				if (state == Unit::no_orders || state == Unit::fortified || state == state_0f) continue;
			}
			virtual_at(c, depth, u.addr, Unit::standing_orders, {u32(pass)});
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
// tile of unknown_22 (0x22000: doubled), units of filter 0x13 (0x24000:
// doubled). The defence is defence_of in elite hit points, rounded and at
// least one, or itself where none; the value is over it plus three. Its id,
// or -1 for none.
int32_t best_target_city(Cpu& c, Player p, int32_t landmass) {
	constexpr uint32_t depth = 0x4c;
	const uint32_t entry = c.esp;
	const units::Stack walk{c, entry - 0x34};
	const gaddr<int32_t> dx(entry - 0xc), dy(entry - 8);
	const Map map = the_map(c);
	const IdList cities = the_city_list(c), units = the_unit_list(c);
	int32_t best = 0;
	uint32_t found = 0;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city) continue;
		const int32_t owner = city.owner();
		if (!p.at_war()[u32(owner)] && !(p.contact()[u32(owner)] & Player::war_plotted)) continue;
		const int32_t cx = city.x(), cy = city.y();
		if (direct_at<map::tile_at>(c, depth, cx, cy).landmass_of(c) != landmass) continue;

		int32_t value = 0;
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u{c.mem, units.object(k)};
			if (!u || u.owner() != p.id()) continue;
			if (direct_at<map::tile_at>(c, depth, u.x(), u.y()).landmass_of(c) != landmass) continue;
			if (u.x() == cx && u.y() == cy) continue;
			const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
			if (type.unit_class() != biq::UnitType::land || direct_at<units::containing_army>(c, depth, u)) continue;
			const int32_t left = minus(direct_at<units::max_hit_points>(c, depth, u), u.damage());
			const int32_t hp = static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(left), 0, 9999}));
			const int32_t attack = static_cast<int32_t>(u32(direct_at<units::attack_strength>(c, depth, u)) * u32(hp));
			const int32_t distance = direct_at<map::distance>(c, depth, map, u.x(), u.y(), cx, cy);
			const int32_t steps =
			    static_cast<int32_t>(method_at(c, depth, civ3_map_distance_sum, map.addr, {u32(u.x()), u32(u.y()), u32(cx), u32(cy)}));
			const int32_t reach = quotient(c, static_cast<int32_t>(u32(attack) * 100), distance, "player_best_target_city");
			value = plus(value, static_cast<int32_t>(u32(steps == 1 ? 2 : 1) * u32(reach)));
		}
		for (int32_t n = 0; n < city_area; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(cx, Field<int32_t>(c.mem, dx.addr)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(cy, Field<int32_t>(c.mem, dy.addr)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, x, y));
			const int32_t good = static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_resource));
			if (good == -1) continue;
			const uint32_t record = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(good)].addr;
			if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, record)))
				value = static_cast<int32_t>(u32(value) * 9) / 8;
		}
		for (int32_t b = 0; b < building_count(c); ++b) {
			const biq::Building r = building(c, b);
			if ((r.characteristics() & building_wonder) != building_wonder) continue;
			if (!direct_at<cities::has_improvement>(c, depth, city, b, false)) continue;
			if (r.required_government() != -1 && r.required_government() != p.government()) continue;
			if (r.obsolete_by() == -1 || !direct_at<has_tech>(c, depth, p, r.obsolete_by()))
				value = static_cast<int32_t>(u32(value) * 5) / 4;
		}
		const auto here = [&](uint32_t filter) {
			return direct_at<map::count_units_at>(c, depth, cx, cy, filter, p.id(), -1, -1);
		};
		const uint32_t flags = the_game(c).flags();
		if (flags & game_flag_0800) {
			if (here(0x12) > 0) value = static_cast<int32_t>(u32(value) * 3) / 2;
		} else if (flags & game_flag_1000) {
			const int32_t n = here(0x12);
			if (n > 0) value = static_cast<int32_t>(u32(std::min(n, 4) + 4) * u32(value)) / 4;
		}
		if ((the_game(c).flags() & game_flags_22000) &&
		    static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, cx, cy)).addr, Tile::has_unknown_22)))
			value = plus(value, value);
		if ((the_game(c).flags() & game_flags_24000) && here(0x13) > 0) value = plus(value, value);

		int32_t defence = defence_of(c, depth, walk, p, city);
		if (defence > 0) {
			const int32_t elite = the_scenario(c).experience()[3].base_hit_points();
			const int32_t rounded = quotient(c, plus(elite / 2, defence), elite, "player_best_target_city");
			defence = rounded >= 1 ? rounded : 1;
		}
		const int32_t score = quotient(c, value, plus(defence, 3), "player_best_target_city");
		if (score > best) best = score, found = city.addr;
	}
	return found ? City{c.mem, found}.id() : -1;
}

// Its slot 0x44: its landmasses' bits (unknown_1600). Each with its cities
// is threatened where an enemy at war with it holds a tile of its
// territory there (map_military_owner_at). With `targets`, its targets are
// chosen anew: where it has cities or units of offence there, the city it
// would attack (best_target_city, bit 2), else its foes' weakest city
// (weakest_target_city, bit 4), in unknown_1608; and its foes' weakest city
// again in unknown_160c.
void recompute_landmasses(Cpu& c, Player p, bool targets) {
	constexpr uint32_t depth = 0x1c;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const auto bits = [&](int32_t land) { return p.unknown_1600()[u32(land)]; };
	for (int32_t land = 0; land < continent_count(map); ++land) {
		bits(land) = bits(land) & ~landmass_threatened;
		if (p.cities_on_landmass()[u32(land)] > 0) {
			for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t y = quotient(c, i & 0xFFFF, half, "player_recompute_landmasses");
				const int32_t x = (y & 1) + 2 * ((i & 0xFFFF) % half);
				const int32_t at = index_of(map, x, y);
				if (direct_at<map::tile>(c, depth, map, at).landmass_of(c) != land || (bits(land) & landmass_threatened)) continue;
				const int32_t own = p.id();
				const Tile t = direct_at<map::tile>(c, depth, map, at);
				if ((virtual_at(c, depth, t.addr, Tile::get_territory) & 0xFF) != u32(own)) continue;
				const int32_t holder = static_cast<int32_t>(
				    call_at(c, depth, civ3_map_military_owner_at, {u32(x) & 0xFFFF, u32(y) & 0xFFFF, u32(p.id()), 1}));
				if (holder != -1 && holder != p.id() && p.at_war()[u32(holder)]) bits(land) = bits(land) | landmass_threatened;
			}
		}
		if (!targets) continue;
		bits(land) = bits(land) & ~(landmass_target | landmass_weakest);
		p.unknown_1608()[u32(land)] = -1;
		p.unknown_160c()[u32(land)] = -1;
		bool attackers = p.cities_on_landmass()[u32(land)] != 0;
		for (int32_t id = 0; !attackers && id <= units.last(); ++id) {
			const Unit u{c.mem, units.object(id)};
			if (!u || u.owner() != p.id()) continue;
			if (!(Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].ai_strategies() & 1)) continue;
			if (direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).landmass_of(c) == land) attackers = true;
		}
		if (attackers) {
			const int32_t target = direct_at<best_target_city>(c, depth, p, land);
			if (target != -1) {
				p.unknown_1608()[u32(land)] = target;
				bits(land) = bits(land) | landmass_target;
			}
		} else {
			const int32_t target = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::weakest_target_city, {u32(land)}));
			if (target != -1) {
				p.unknown_1608()[u32(land)] = target;
				bits(land) = bits(land) | landmass_weakest;
			}
		}
		const int32_t weakest = static_cast<int32_t>(virtual_at(c, depth, p.addr, Player::weakest_target_city, {u32(land)}));
		if (weakest != -1) p.unknown_160c()[u32(land)] = weakest;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_accepts_converted_city, civ3::players::accepts_converted_city);
CIV3_ADAPTER(player_razes_captured_city, civ3::players::razes_captured_city);
CIV3_ADAPTER(player_deal_ends, civ3::players::deal_ends);
CIV3_ADAPTER(player_balance_rates, civ3::players::balance_rates);
CIV3_ADAPTER(player_plan_espionage, civ3::players::plan_espionage);
CIV3_ADAPTER(player_unit_to_disband, civ3::players::unit_to_disband);
CIV3_ADAPTER(player_weakest_target_city, civ3::players::weakest_target_city);
CIV3_ADAPTER(player_run_unit_orders, civ3::players::run_unit_orders);
CIV3_ADAPTER(player_best_target_city, civ3::players::best_target_city);
CIV3_ADAPTER(player_recompute_landmasses, civ3::players::recompute_landmasses);
