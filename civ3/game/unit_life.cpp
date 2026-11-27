// A unit's life beyond its moves (civ3/include/civ3/game/unit.h): its
// upgrade, disbanding, joining a city, a great leader's hurry, golden age and
// army, a unit put into an army, the start of its turn with its healing, its
// waking, and its despawn, which takes it out of the game.
//
// The original reads the players' fields through the players_ globals where
// it indexes them by a player, and through the player's address where it has
// one; the hand-written code does the same, as the tester keeps the two
// apart.

#include "civ3/guest/bytes.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/game/replay.h"
#include "civ3/game/native/unit_life.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"

namespace {
namespace source_literals {

CIV3_LITERAL(sacrifice_culture_rate, int32_t, 20);

CIV3_STRING(str_disband_shields, "DISBANDSHIELDS");
CIV3_STRING(str_jungle_disease, "UNITJUNGLEDISEASE");
CIV3_STRING(str_sacrifice_report, "SACRIFICE_REPORT");
CIV3_STRING(str_ship_sunk, "SHIPSUNK");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
// The classes (UnitType::unit_class).
constexpr int32_t land = 0, sea = 1, air = 2;
// The terrains (Tile::terrain_type_slot) of sea, ocean and jungle.
constexpr int32_t sea_terrain = 0xc, ocean = 0xd, jungle = 8;
// The orders (Unit::State): fortified, air superiority.
constexpr int32_t fortified = 1, air_superiority = 0xf;
// The status bits: has attacked, an air recon out; those the turn's start
// clears (moved, attacked and two others) [guess: what 1, 2 and 0x40 are].
constexpr uint32_t has_attacked = 4, recon_out = 8, turn_bits = 0x47, healed_moving = 1;
// The techs' flags that keep ships afloat at sea and in the ocean, the
// wonders' flag of the same, the small wonders' of healing [guess: their
// names], and the civilization's trait that halves a ship's loss.
constexpr uint32_t safe_at_sea = 0x2000, safe_in_ocean = 0x4000, safe_ships = 1, heals = 0x100, sailors = 7;
// The city's buildings' flags that heal each class at once (barracks,
// harbour, airport).
constexpr uint32_t heals_land = 2, heals_sea = 0x20000, heals_air = 0x40000;
// The game's flags of a king's games (regicide), of the flag games, and of
// the score of kills [guess: which modes]; the replay's kinds of a king's
// death and a flag's return.
constexpr uint32_t king_games = 0x1800, regicide_landmass = 0x800, flag_games = 0x24000, kill_score_games = 0x26000;
constexpr uint32_t replay_king = 7, replay_flag = 10;
// The animations of a death (Animation::Kind) and the game's preference of
// watching it (by the class's preferences), and the upgrade's queued kind.
constexpr uint32_t kind_death = 6, watch_deaths = 0x10, upgrade_kind = 7;
// A city's status bit of shields from outside, and its field (0x250) that a
// starving city has below 0 [guess].
constexpr uint32_t outside_shields = 0x10;
// The tech flag of a sacrifice [guess: what the tech is].
constexpr uint32_t sacrifice_tech = 0x100000;
// The unit's byte (0x38d) of an animation that an upgrade replays [guess],
// and the experience levels an upgrade keeps.
constexpr int32_t most_experience = 2;
// A ship's chances of loss: 1 in 2, or 1 in 4 for a civilization of the
// trait; a unit's of jungle disease, 1 in 1000.
constexpr uint32_t ship_loss = 2, ship_loss_trait = 4, jungle_loss = 1000;
// The hit points up to 9999 (clamp_int's), and a relation's count (the 18th
// of 19) of the other's units lost to it.
constexpr int32_t most_hp = 9999;
constexpr uint32_t units_lost = 17;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(int32_t p) { return civ3::player(u32(p)); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
int32_t screen_id() { return civ3::player(screen_player()).id(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
bool human(int32_t player) {
	return (civ3::the_game().human_players() & bit(civ3::player(player).id())) != 0;
}
Unit unit_by_id(int32_t id) { return civ3::find_unit(civ3::the_unit_list(), id); }
UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
civ3::gaddr<char> name_of(const Unit& u) {
	return u.name().bytes()[0] ? u.name().ptr() : type_of(u.type()).name().ptr();
}

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
bool is_water(const Tile& t) { return static_cast<uint8_t>(t.is_water()) != 0; }
bool has(const Unit& u, int32_t ability) {
	return civ3::units::has_ability(u, ability);
}
bool type_has(int32_t type, int32_t ability) {
	return civ3::biq::unit_type::has_ability(type_of(type), ability);
}
int32_t draw(uint32_t limit) {
	return civ3::random::draw(civ3::the_game().random(), limit) & 0xffff;
}
void text_param(civ3::gaddr<char> text) {
	civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
// The death's animation, played with the battle's flag set.
void play_death(const Unit& u) {
	civ3::the_animator().animating() = 1;
	civ3::ui::animator_play_unit(civ3::the_animator(), u, static_cast<int32_t>(kind_death), 0);
	civ3::the_animator().animating() = 0;
}
// The network game's queue of the unit's death.
void queue_death(const Unit& u) {
	const uint32_t now = platform::timer::milliseconds();
	civ3::mp::queue_animation(u.id(), kind_death, 0, now);
}
// The hit points left, from 0 to 9999.
int32_t hp_left(const Unit& u) {
	const int32_t left = minus(civ3::units::max_hit_points(u), u.damage());
	return left < 0 ? 0 : left > most_hp ? most_hp : left;
}
// The map redrawn where the screen player has explored the unit's tile.
void redraw_if_explored(const Unit& u) {
	if (tile_there(u.x(), u.y()).explored() & bit(screen_id()))
		civ3::the_animator().map_redraw() = 1;
}
// A city's shields, more by `shields` up to its order's cost, which the
// original asks twice where the sum is not below.
void add_shields(const City& city, int32_t sum) {
	const auto cost = [&] { return civ3::cities::order_cost(city); };
	city.shields() = sum < cost() ? sum : cost();
}
void set_gold(const Player& p, int32_t total) {
	civ3::players::split_treasury(p.gold_key(), p.gold_rest(), total);
}

} // namespace

namespace civ3::cities {

bool not_capped_or_starving(City city) {
	if (civ3::cities::requires_improvement_to_grow(city) != -1) return false;
	return city.yields()[City::food_surplus] >= 0;
}

} // namespace civ3::cities

namespace civ3::units {

// The cost off the treasury but for a free one; the new unit of the type a
// city upgrades it to, at its place, takes its orders, name, experience (up
// to 2), race and passengers, and spends its moves; the old one goes.
Unit upgrade(Unit u, bool free) {
	if (!free) {
		const Player p = player_of(u.owner());
		const int32_t cost = upgrade_cost(u);
		set_gold(player_of(u.owner()), minus(plus(p.gold_rest(), p.gold_key()), cost));
	}
	const int32_t x = u.x(), y = u.y();
	const City city = map::city_at(x, y);
	const uint32_t type = city ? static_cast<uint32_t>(civ3::cities::upgrade_type(city, u.type())) : none;
	const Unit made = civ3::players::spawn_unit(player_of(u.owner()), static_cast<int32_t>(type), x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (made) {
		if (u.state() == fortified) {
			civ3::units::set_state(made, 0);
			if (made.animation().holds_art()) {
				made.animation().direction() = 3;
				made.animation().queued_kind() = upgrade_kind;
			}
			civ3::units::set_state(made, fortified);
		}
		gaddr<char> from = u.name().ptr(), to = made.name().ptr();
		civ3::Bytes(to).strcpy(civ3::Bytes(from));
		const int32_t level = u.experience();
		made.experience() = level < 0 ? 0 : level > most_experience ? most_experience : level;
		made.race() = u.race();
		made.moves_used() = max_move_points(made);
	}
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{units.object(i).as<Unit>()};
		if (!v || v.container() != u.id()) continue;
		civ3::units::disembark(v, static_cast<int32_t>(none), static_cast<int32_t>(none));
		if (!made || !can_load(made, v)) continue;
		v.container() = made.id();
		civ3::units::set_state(v, fortified);
		if (type_has(made.type(), UnitType::army)) civ3::units::load_into_army(made, v);
	}
	despawn(u, 0, false, false, false, false, true, false);
	return made;
}

// In a city that takes shields from outside, a quarter of its cost
// (DISBANDSHIELDS); its death shown where its owner watches, or queued for a
// person's in a network game, where it stays with no hit points.
// The frame saves two registers more from the city's shields to the death's
// animation: its calls there are 0x14 deep, the others 0xc.
void disband(Unit u) {
	if (multiplayer() && hp_left(u) == 0) return;
	const City city = map::city_at(u.x(), u.y());
	if (city && static_cast<uint8_t>(civ3::cities::can_take_outside_shields(city, 0))) {
		const auto cost = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::players::unit_cost(player_of(u.owner()), u.type(), false)));
		const int32_t shields = cost / 4;
		if (shields > 0) {
			city.status() |= outside_shields;
			add_shields(city, plus(shields, city.shields()));
			if (u.owner() == screen_player()) {
				text_param(name_of(u));
				civ3::engine::text_param_int(0, shields);
				civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::source_literals::str_disband_shields.ptr(), 0);
				civ3::the_animator().map_redraw() = 1;
			}
		}
	}
	const bool watched = civ3::game::preferences_for(civ3::the_game(), type_of(u.type()).unit_class()) &
	                     watch_deaths;
	if (watched || multiplayer()) {
		if (multiplayer() && human(u.owner()))
			queue_death(u);
		else if (!multiplayer())
			play_death(u);
	}
	if (multiplayer() && human(u.owner())) {
		if (multiplayer()) u.damage() = at_least_0(max_hit_points(u));
		return;
	}
	despawn(u, 0, true, false, false, false, false, false);
}

// The culture a sacrifice of the unit gives the city it stands in: its
// type's cost to its owner times sacrifice_culture_rate, over ten; none in
// a city of a xenophobic government where less than 0.51 of the citizens
// are of its owner's race (city_nationals_share, compared on the x87);
// twice for each improvement the city has, not obsolete, of BLDG flag
// 0x20000000.
int32_t sacrifice_culture(Unit u) {
	constexpr uint32_t doubles_sacrifice = 0x20000000;
	const int32_t cost = players::unit_cost(player_of(u.owner()), u.type(), false);
	int32_t culture = static_cast<int32_t>(u32(cost) * u32(::source_literals::sacrifice_culture_rate.get())) / 10;
	const City city = map::city_at(u.x(), u.y());
	if (!city) return culture;
	const biq::Government gov = civ3::the_scenario().governments()[u32(
		civ3::player(city.owner()).government())];
	if (gov.xenophobic()) {
		const double share = cities::nationals_share(city);
		if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return 0;
	}
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		if (!cities::has_improvement(city, b, true)) continue;
		if (cities::improvement_obsolete(city, b)) continue;
		if (civ3::the_scenario().buildings()[u32(b)].flags() & doubles_sacrifice)
			culture = static_cast<int32_t>(u32(culture) * 2);
	}
	return culture;
}

// The frame's name of the unit is 0x104 below the entry esp, its calls
// 0x128 deep before the first that the city's tile passes, 0x130 after.
bool sacrifice(Unit u) {
	civ3::storage_t<char[260]> name_storage{};
	const civ3::Text<260> name = civ3::local_view<char[260]>(name_storage);
	if (u.owner() == 0 || has(u, UnitType::flag_unit) || hp_left(u) == 0) return false;
	if (!players::knows_tech_with_flags(player_of(u.owner()), sacrifice_tech)) return false;
	if (civ3::player(u.owner()).race() == u.race()) return false;
	if (!map::city_at(u.x(), u.y())) return false;
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const City city = map::city_at(x, y);
	const auto worth = static_cast<int32_t>(sacrifice_culture(u));
	// Up to the culture of a city's victory (victory.cpp's
	// city_culture_to_win).
	const int32_t most = the_game().unknown_340()[1];
	int32_t culture = plus(worth, city.culture()[u32(city.owner())]);
	if (culture >= most) culture = most;
	const bool watched = civ3::game::preferences_for(civ3::the_game(), type_of(u.type()).unit_class()) &
	                     watch_deaths;
	if (watched || multiplayer()) {
		if (multiplayer() && human(owner))
			queue_death(u);
		else if (!multiplayer())
			play_death(u);
	}
	civ3::bytes_of(name).strcpy(Bytes(name_of(u)));
	if (multiplayer() && human(owner)) {
		if (multiplayer()) u.damage() = at_least_0(max_hit_points(u));
	} else {
		despawn(u, 0, true, false, false, false, false, false);
	}
	city.culture()[u32(city.owner())] = at_least_0(culture);
	civ3::cities::recompute_cultural_level(city, false, false, false);
	culture::add(player_of(owner).culture(), worth);
	if (screen_player() == owner) {
		civ3::engine::text_param_string(0, name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(1, worth);
		civ3::engine::text_param_string(2, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, ::source_literals::str_sacrifice_report.ptr(), 1);
	}
	return true;
}

// A citizen of its race for each of its population cost, where the city
// grows without an improvement; the map redrawn where it is on the screen
// and the tile explored; then it goes.
// The loop's calls are 0xc deep, the others 8.
void join_city(Unit u, City city) {
	for (int32_t k = 0; k < type_of(u.type()).population_cost(); ++k)
		if (civ3::cities::requires_improvement_to_grow(city) == -1)
			civ3::cities::add_population(city, 1, u.race());
	if (civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0))
		redraw_if_explored(u);
	despawn(u, 0, false, false, false, false, false, false);
}

// The city's shields its order's cost, the lesser of two asks of it, else
// a third.
// The order's costs are asked 0xc deep, the rest 8.
void hurry_production(Unit u) {
	if (const City city = map::city_at(u.x(), u.y())) {
		city.status() |= outside_shields;
		const auto cost = [&] { return civ3::cities::order_cost(city); };
		const int32_t first = cost();
		city.shields() = first < cost() ? first : cost();
		if (int32_t{city.owner()} == screen_player()) civ3::the_animator().map_redraw() = 1;
	}
	despawn(u, 0, true, false, false, false, false, false);
}

// The scientific leader's age is the owner's scientific age, in a city only; the
// summary is shown where the unit's id is the screen player's number, as
// the original compares them.
void start_science_age(Unit u) {
	if (map::city_at(u.x(), u.y())) {
		players::set_science_age(player_of(u.owner()), true);
		if (u.id() == screen_player())
			ui::main_gui_show_notice(the_main_gui(), ::civ3::source_literals::str_summary_golden_age.ptr(), nullptr);
	}
	despawn(u, 0, true, false, false, false, false, false);
}

// The RULE's army unit at its place, of its race; then it goes.
Unit form_army(Unit u) {
	const Unit made = civ3::players::spawn_unit(player_of(u.owner()), the_scenario().rules().build_army_unit(), u.x(), u.y(), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (made) made.race() = u.race();
	despawn(u, 0, false, false, false, false, false, false);
	return made;
}

// The army takes the unit's moves used where more and its damage, which the
// unit loses, and its attack; its best defender is the unit where the
// fighter prefers it, by defence times hit points and the fortification
// bonus. The original asks the unit's strength before the best defender's,
// all of them queries.
void load_into_army(Unit army, Unit u) {
	if (army.moves_used() <= u.moves_used()) army.moves_used() = u.moves_used();
	army.damage() = at_least_0(plus(u.damage(), army.damage()));
	const bool attacked = (u.status() & has_attacked) != 0;
	u.moves_used() = 0;
	u.damage() = 0;
	if (attacked) army.status() |= has_attacked;
	army.army_size() += 1;
	const Unit top = find_unit(the_unit_list(), army.army_top_defender());
	if (!top) {
		army.army_top_defender() = u.id();
		return;
	}
	const auto fortification = [&](const Unit& v) {
		return civ3::units::fortification_bonus(v);
	};
	const int32_t top_hp = hp_left(top);
	const int32_t top_strength =
		times(times(plus(fortification(top), 100), defence_strength(top)), top_hp) / 100;
	const int32_t hp = hp_left(u);
	int32_t bonus = 0;
	if (const Unit holder = containing_army(u)) {
		bonus = fortification(holder);
	} else if (type_of(u.type()).unit_class() == land &&
	           !is_water(map::tile_at(u.x(), u.y())) && u.state() == fortified &&
	           civ3::units::moves_left(u) > 0) {
		bonus = civ3::the_scenario().rules().fortification_defence_bonus();
	}
	const int32_t strength = times(times(defence_strength(u), plus(bonus, 100)), hp) / 100;
	if (fighter::prefer_defender(the_fighter(), u, strength, top, top_strength, true))
		army.army_top_defender() = u.id();
}

// No ship heals at sea, no unit on a tile another holds; a unit heals in
// its own or no one's territory, anywhere with the ability (its own or its
// army's), with the right of passage, or with a small wonder of healing.
bool can_heal_at(Unit u, int32_t x, int32_t y) {
	if (type_of(u.type()).unit_class() == sea && is_water(tile_there(x, y))) return false;
	const int32_t holder = map::holder_at(x, y, -1, true);
	if (holder != -1 && holder != u.owner()) return false;
	const int32_t territory = static_cast<uint8_t>(tile_there(x, y).get_territory());
	if (territory == 0 || territory == u.owner()) return true;
	if (type_has(u.type(), UnitType::army)) return true;
	if (const Unit holding{the_unit_list().object(u.container()).as<Unit>()}; holding && has(holding, UnitType::army))
		return true;
	if (player_of(u.owner()).treaties()[u32(territory)] & 2) return true;
	return players::count_wonders_with_small_flag(player_of(u.owner()), heals, City{0}) > 0;
}

// The hit points: all but one at once in a city with its class's healing
// building; else of those (all with the ability, else the elite level's,
// less one) a half in a city, a third in its own or a friend's territory
// with the ability, a quarter elsewhere; a step more with a small wonder of
// healing.
void heal(Unit u) {
	if (multiplayer() &&
	    static_cast<uint8_t>(net::unit_busy(the_mp_object(), u.id())))
		return;
	const bool bonus = has(u, UnitType::army) &&
	                   players::count_wonders_with_small_flag(player_of(u.owner()), heals, City{0}) > 0;
	int32_t hp = has(u, UnitType::army)
	                 ? max_hit_points(u)
	                 : civ3::the_scenario().experience()[3].base_hit_points();
	hp = minus(hp, 1);
	const auto healed = [&](int32_t amount) { u.damage() = at_least_0(minus(u.damage(), amount)); };
	if (const City city = map::city_at(u.x(), u.y())) {
		const int32_t cls = type_of(u.type()).unit_class();
		const uint32_t building = cls == land ? heals_land : cls == sea ? heals_sea : cls == air ? heals_air : 0;
		if (building &&
		    civ3::cities::count_improvements_with_flag(city, building) > 0) {
			healed(hp);
			return;
		}
		healed(bonus ? times(hp, 2) / 3 : hp / 2);
		return;
	}
	if (!has(u, UnitType::army)) {
		healed(hp / 4);
		return;
	}
	const int32_t territory =
		static_cast<uint8_t>(tile_there(u.x(), u.y()).get_territory());
	if (territory != 0 && territory != u.owner() && !(player_of(u.owner()).treaties()[u32(territory)] & 2))
		healed(bonus ? hp / 3 : hp / 4);
	else
		healed(bonus ? hp / 2 : hp / 3);
}

// Its orders cleared (slot 0x68), and a ship fortified or on air
// superiority sees anew.
void wake(Unit u) {
	const bool sight = type_of(u.type()).unit_class() == sea && (u.state() == fortified || u.state() == air_superiority);
	u.clear_orders();
	if (sight) civ3::units::update_sight(u, false, false, true);
}

// Lost at sea (SHIPSUNK) or to jungle disease (UNITJUNGLEDISEASE): told to
// its owner at the screen and shown (or queued in a network game), and
// despawned outside a network game. Otherwise it heals and wakes, a ship
// sees, its air recon ends, and its turn's moves and status reset.
void start_turn(Unit u) {
	u.unknown_1ed() = 0;
	const auto lost = [&](gaddr<const char> key, bool show_tile) {
		if (u.owner() == screen_player()) {
			if (multiplayer()) {
				queue_death(u);
			} else {
				if (show_tile)
					civ3::ui::main_screen_show_tile(civ3::the_main_screen(), u.x(), u.y());
				text_param(name_of(u));
				civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), key, 1);
				play_death(u);
			}
		}
		if (!multiplayer()) despawn(u, 0, true, false, false, false, false, false);
	};
	const auto terrain = [&] {
		return static_cast<int32_t>(tile_there(u.x(), u.y()).terrain_type());
	};
	if (u.container() == -1) {
		const auto at_risk = [&] {
			const Player p = player_of(u.owner());
			if (has(u, UnitType::sinks_at_sea) && !players::knows_tech_with_flags(p, safe_at_sea) &&
			    players::count_wonders_with_flag(p, safe_ships, City{0}) == 0 &&
			    terrain() == sea_terrain)
				return true;
			return has(u, UnitType::sinks_in_ocean) && !players::knows_tech_with_flags(p, safe_in_ocean) &&
			       terrain() == ocean;
		};
		if (at_risk()) {
			const auto civ = civ3::the_scenario().civilizations()[u32(
				civ3::player(u.owner()).race())];
			const bool trait = static_cast<uint8_t>(civ.has_trait(sailors)) != 0;
			if (draw(trait ? ship_loss_trait : ship_loss) == 0) {
				lost(::source_literals::str_ship_sunk.ptr(), true);
				return;
			}
		}
		if (type_of(u.type()).population_cost() == 0 && u.state() == fortified && terrain() == jungle &&
		    draw(jungle_loss) == 0) {
			lost(::source_literals::str_jungle_disease.ptr(), false);
			return;
		}
	}
	if (u.damage() > 0 && (u.moves_used() == 0 || (u.status() & healed_moving)) &&
	    can_heal_at(u, u.x(), u.y())) {
		heal(u);
		if (human(u.owner()) && !multiplayer() && u.damage() == 0 && u.state() == fortified &&
		    u.container() == -1) {
			if (type_of(u.type()).unit_class() != land ||
			    (!is_water(map::tile_at(u.x(), u.y())) &&
			     !tile::has_city(tile_there(u.x(), u.y())) &&
			     !tile::has_colony(tile_there(u.x(), u.y()))))
				wake(u);
		}
	}
	if (type_of(u.type()).unit_class() == sea && (u.state() == fortified || u.state() == air_superiority))
		civ3::units::update_sight(u, false, false, true);
	if (u.status() & recon_out) clear_air_recon(u);
	u.moves_used() = 0;
	u.status() &= ~turn_bits;
}

// The frame: 0x24 deep.
void despawn(Unit u, int32_t killer, bool count_loss, bool lose_aircraft_passengers, bool keep_landmass, bool keep_landmass_too, bool quiet, bool flag_home) {
	const Game game = the_game();
	if (multiplayer() &&
	    static_cast<uint8_t>(net::holds_unit(the_mp_object(), u)))
		net::forget_unit(the_mp_object(), u.id());
	const auto landmass = static_cast<int16_t>(
		map::tile_at(u.x(), u.y()).get_landmass());
	const int32_t id = u.id(), owner = u.owner(), type = u.type();
	const bool is_king = has(u, UnitType::king);
	has(u, UnitType::flag_unit);
	const auto replay = [&](uint32_t kind, int32_t who, gaddr<char> what) {
		civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(kind), who, u.x(), u.y(), what, 0);
	};
	if (!quiet && is_king && (game.flags() & king_games)) replay(replay_king, u.owner(), name_of(u));
	if (u.moving()) {
		civ3::ui::animator_drop_unit(civ3::the_animator(), u);
		u.moving() = 0;
	}
	if (u.group_move()) civ3::units::leave_group(u);
	const auto race_player = [&](int32_t race) {
		const auto civ = civ3::the_scenario().civilizations()[u32(race)];
		return int32_t{static_cast<int8_t>(civ3::biq::civilization::player(civ))};
	};
	if (count_loss) {
		const auto rp = civ3::biq::civilization::player(civ3::the_scenario().civilizations()[u32(u.race())]);
		if (rp != u.owner()) player_of(rp).relations()[u32(u.owner())][units_lost] += 1;
	}

	// In a flag game, a flag goes home or stays as a unit of its own.
	if (game.flags() & flag_games) {
		const bool captured_elsewhere = civ3::the_scenario().game_setup().capture_any_flag() && killer != 0 &&
		                                killer != owner;
		if (u.captive_race() != -1) {
			const auto home = [&] {
				const int32_t to = u.captive_race() == -1 ? -1 : race_player(u.captive_race());
				civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_flag), to, u.x(), u.y(), nullptr, 0);
				const int16_t captive = u.captive_type();
				const int32_t at = u.captive_race() == -1 ? -1 : race_player(u.captive_race());
				civ3::players::spawn_at_capital(player_of(at), int32_t{captive});
			};
			if (is_water(tile_there(u.x(), u.y()))) {
				if (!captured_elsewhere) home();
			} else if (flag_home || civ3::player(owner).id() == 0) {
				home();
			} else {
				const Unit made = civ3::players::spawn_unit(player_of(owner), int32_t{u.captive_type()}, u.x(), u.y(), static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, static_cast<int32_t>(none));
				if (made) made.race() = u.captive_race();
			}
		} else if (has(u, UnitType::flag_unit) && flag_home && !captured_elsewhere) {
			const int32_t race = u.race();
			replay(replay_flag, race, 0);
			civ3::players::spawn_at_capital(player_of(race), u.type());
		}
	}
	civ3::ui::animator_forget_unit(civ3::the_animator(), u);
	u.damage() = at_least_0(max_hit_points(u));
	civ3::units::set_escortee(u, static_cast<int32_t>(none));
	// A kill's score in the games that count them: a tenth of its cost
	// times the game's rate.
	if ((game.flags() & kill_score_games) && killer != 0 && killer != owner) {
		const int32_t rate = game.unknown_340()[6];
		civ3::player(killer).victory_points()[0] +=
			times(type_of(u.type()).shield_cost() / 10, rate);
		player_of(killer).unknown_15b8()[1] +=
			times(type_of(u.type()).shield_cost() / 10, rate);
	}

	// Its escorters let go; its passengers go down with it (with the
	// ability, an aircraft's where asked, a ship's at sea) or disembark.
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{units.object(i).as<Unit>()};
		if (!v) continue;
		if (v.escortee() == id) civ3::units::set_escortee(v, static_cast<int32_t>(none));
		if (v.container() != id) continue;
		const int32_t cls = type_of(u.type()).unit_class();
		if (has(u, UnitType::army) || (cls == air && lose_aircraft_passengers) ||
		    (cls == sea && is_water(tile_there(u.x(), u.y()))))
			despawn(v, killer, false, false, false, false, false, false);
		else
			civ3::units::disembark(v, static_cast<int32_t>(none), static_cast<int32_t>(none));
	}
	civ3::units::move(u, static_cast<int32_t>(none), static_cast<int32_t>(none));

	game.unit_count() -= 1;
	civ3::player(owner).unit_count() -= 1;
	const auto bombards = [&] { return type_of(u.type()).bombard_strength() > 0; };
	const bool is_military = [&] {
		if (attack_strength(u) > 0 || defence_strength(u) > 0) return true;
		if (bombards() && !has(u, UnitType::cruise_missile)) return true;
		const int32_t of_army = army_type(u);
		if (type_has(u.type(), UnitType::nuclear)) return true;
		if (of_army != -1 && type_has(of_army, UnitType::nuclear)) return true;
		return bombards() && has(u, UnitType::cruise_missile);
	}();
	if (is_military) civ3::player(owner).military_unit_count() -= 1;
	const Player p = player_of(owner);
	players::unit_type_lost(p, type, 1);
	Field<int16_t> count = p.unit_type_counts()[u32(type)];
	if (count) {
		count -= 1;
		if (type_has(type, UnitType::army)) {
			Field<int16_t> armies = p.army_count();
			armies = static_cast<int16_t>(at_least_0(int32_t{armies} - 1));
		}
	}
	civ3::ui::animator_forget_unit(civ3::the_animator(), u);
	civ3::engine::unit_animation_release(civ3::the_unit_art(), u.animation());
	u.unknown_1dc() = 0;
	if (units.slots().get() && id >= 0 && id <= units.last() && units.slots()[u32(id)].item()) {
		civ3::id_list::deferred_delete(units.slots()[u32(id)].item());
		units.slots()[u32(id)].item() = 0;
		units.slots()[u32(id)].next_free() = units.free_head();
		units.free_head() = id;
		units.free_count() += 1;
	}
	if (civ3::the_main_screen().current_unit() == u)
		civ3::ui::main_screen_select_unit(civ3::the_main_screen(), civ3::Unit::none(), 0);
	if (!keep_landmass && !keep_landmass_too && !quiet) {
		const bool regicide = is_king && (game.flags() & regicide_landmass);
		players::check_elimination(p, int32_t{landmass}, killer, regicide);
	}
}

// It hands the group on: its first escorter escorts its escortee, or,
// where it led the group, takes over its go-to; then each of its escorters
// is let go, its record reset to ten free slots by the vector's resize, and
// it leaves its escortee and stands without orders. The escorters' cursor,
// and the 0 the resize grows by, are a local 4 below the entry esp.
void leave_group(Unit u) {
	civ3::storage_t<int32_t> local_storage{};
	civ3::Local<int32_t> local = civ3::local_view<int32_t>(local_storage);
	const UnitEscorters e = u.escorters();
	const civ3::biq::IntVector ids = e.ids();
	const auto size = [&] { return civ3::int_vector::size(ids); };
	const auto first_escorter = [&] {
		return unit_by_id(escorters_next(e, local.ptr(), true));
	};
	for (uint32_t i = 0; i < size(); ++i) {
		if (e.first()[i].get() == -1) continue;
		if (const Unit v = first_escorter()) set_escortee(v, u.escortee());
		break;
	}
	if (u.escortee() == -1) {
		if (const Unit v = first_escorter()) {
			const int32_t gx = u.goto_x(), gy = u.goto_y();
			set_state(v, Unit::go_to);
			v.goto_x() = gx;
			v.goto_y() = gy;
		}
	}
	for (uint32_t i = 0; e.first().get() && i < (static_cast<uint32_t>(static_cast<int32_t>(e.last().get().as<uint8_t>() - e.first().get().as<uint8_t>()) >> 2)); ++i) {
		const int32_t id = e.first()[i].get();
		if (id == -1) continue;
		if (const Unit v = unit_by_id(id)) set_escortee(v, -1);
	}
	local = 0;
	civ3::int_vector::resize_entry(ids, 10, local.ptr());
	for (uint32_t i = 0; i < 10; ++i) e.first()[i].set(static_cast<int32_t>(0xFFFFFFFFu));
	e.count() = e.first().get() ? static_cast<int32_t>(static_cast<int32_t>(e.last().get().as<uint8_t>() - e.first().get().as<uint8_t>()) >> 2) : 0;
	set_escortee(u, -1);
	u.group_move() = 0;
	set_state(u, Unit::no_orders);
}

} // namespace civ3::units

namespace civ3::culture {

int32_t add(Culture self, int32_t n) {
	const int32_t total = static_cast<int32_t>(static_cast<uint32_t>(self.total()) + static_cast<uint32_t>(n));
	self.total() = total < 0 ? 0 : total;
	return self.total();
}

} // namespace civ3::culture

// unit_set_moving(moving): the unit put in the animator's list of units
// whose moves it animates, or taken out, as its flag changes.
void civ3::game::unit_set_moving(const civ3::Unit u, const uint8_t moving) {
	if (!u.moving() && moving) {
		civ3::ui::animator_add_moving(civ3::the_animator(), u);
	} else if (u.moving() && !moving) {
		civ3::ui::animator_drop_unit(civ3::the_animator(), u);
	}
	u.moving() = moving;
	return;
}
