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
using rc::Cpu;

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

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
int32_t screen_id(const Cpu& c) { return civ3::player(c, screen_player(c)).id(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
bool human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, player).id())) != 0;
}
Unit unit_by_id(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }
UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
uint32_t name_of(const Cpu& c, const Unit& u) {
	return u.name().bytes()[0] ? u.name().addr : type_of(c, u.type()).name().addr;
}

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) { return static_cast<uint8_t>(t.is_water_at(c, depth)) != 0; }
bool has(Cpu& c, uint32_t depth, const Unit& u, int32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, ability);
}
bool type_has(Cpu& c, uint32_t depth, int32_t type, int32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), ability);
}
int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xffff;
}
void text_param(Cpu& c, uint32_t depth, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
// The death's animation, played with the battle's flag set.
void play_death(Cpu& c, uint32_t depth, const Unit& u) {
	civ3::the_animator(c).animating() = 1;
	civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
		u, static_cast<int32_t>(kind_death), 0);
	civ3::the_animator(c).animating() = 0;
}
// The network game's queue of the unit's death.
void queue_death(Cpu& c, uint32_t depth, const Unit& u) {
	const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	civ3::mp::queue_animation(c, u.id(), kind_death, 0, now);
}
// The hit points left, from 0 to 9999.
int32_t hp_left(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t left = minus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), u.damage());
	return left < 0 ? 0 : left > most_hp ? most_hp : left;
}
// The map redrawn where the screen player has explored the unit's tile.
void redraw_if_explored(Cpu& c, uint32_t depth, const Unit& u) {
	if (tile_there(c, depth, u.x(), u.y()).explored() & bit(screen_id(c)))
		civ3::the_animator(c).map_redraw() = 1;
}
// A city's shields, more by `shields` up to its order's cost, which the
// original asks twice where the sum is not below.
void add_shields(Cpu& c, uint32_t depth, const City& city, int32_t sum) {
	const auto cost = [&] { return civ3::direct_at<civ3::cities::order_cost>(c, depth,
		civ3::City(c, city.addr)); };
	city.shields() = sum < cost() ? sum : cost();
}
void set_gold(Cpu& c, uint32_t depth, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, depth, p.gold_key(), p.gold_rest(), total);
}

} // namespace

namespace civ3::cities {

bool not_capped_or_starving(rc::Cpu& c, City city) {
	if (civ3::direct_at<civ3::cities::requires_improvement_to_grow>(c, 4,
		civ3::City(c, city.addr)) != -1) return false;
	return city.yields()[City::food_surplus] >= 0;
}

} // namespace civ3::cities

namespace civ3::units {

// The cost off the treasury but for a free one; the new unit of the type a
// city upgrades it to, at its place, takes its orders, name, experience (up
// to 2), race and passengers, and spends its moves; the old one goes.
Unit upgrade(rc::Cpu& c, Unit u, bool free) {
	constexpr uint32_t depth = 0x10;
	if (!free) {
		const Player p = player_of(c, u.owner());
		const int32_t cost = direct_at<upgrade_cost>(c, depth, u);
		set_gold(c, depth, player_of(c, u.owner()), minus(plus(p.gold_rest(), p.gold_key()), cost));
	}
	const int32_t x = u.x(), y = u.y();
	const City city = direct_at<map::city_at>(c, depth, x, y);
	const uint32_t type = city ? static_cast<uint32_t>(civ3::direct_at<civ3::cities::upgrade_type>(c, depth, civ3::City(c, city.addr),
		u.type())) : none;
	const Unit made{c, civ3::direct_at<civ3::players::spawn_unit>(c, depth,
		player_of(c, u.owner()), static_cast<int32_t>(type), x, y, static_cast<int32_t>(none),
		static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none)).addr};
	if (made) {
		if (u.state() == fortified) {
			civ3::direct_at<civ3::units::set_state>(c, depth, made, 0);
			if (made.animation().holds_art()) {
				made.animation().direction() = 3;
				made.animation().queued_kind() = upgrade_kind;
			}
			civ3::direct_at<civ3::units::set_state>(c, depth, made, fortified);
		}
		uint32_t from = u.name().addr, to = made.name().addr;
		civ3::Bytes(c, to).strcpy(civ3::Bytes(c, from));
		const int32_t level = u.experience();
		made.experience() = level < 0 ? 0 : level > most_experience ? most_experience : level;
		made.race() = u.race();
		made.moves_used() = direct_at<max_move_points>(c, depth, made);
	}
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c, units.object(i)};
		if (!v || v.container() != u.id()) continue;
		civ3::direct_at<civ3::units::disembark>(c, depth, v, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		if (!made || !direct_at<can_load>(c, depth, made, v)) continue;
		v.container() = made.id();
		civ3::direct_at<civ3::units::set_state>(c, depth, v, fortified);
		if (type_has(c, depth, made.type(), UnitType::army)) civ3::direct_at<civ3::units::load_into_army>(c, depth,
			made, v);
	}
	direct_at<despawn>(c, depth, u, 0, false, false, false, false, true, false);
	return made;
}

// In a city that takes shields from outside, a quarter of its cost
// (DISBANDSHIELDS); its death shown where its owner watches, or queued for a
// person's in a network game, where it stays with no hit points.
// The frame saves two registers more from the city's shields to the death's
// animation: its calls there are 0x14 deep, the others 0xc.
void disband(rc::Cpu& c, Unit u) {
	constexpr uint32_t outer = 0xc, depth = 0x14;
	if (multiplayer(c, outer) && hp_left(c, outer, u) == 0) return;
	const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
	if (city && static_cast<uint8_t>(civ3::direct_at<civ3::cities::can_take_outside_shields>(c, depth,
		civ3::City(c, city.addr), 0))) {
		const auto cost = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::direct_at<civ3::players::unit_cost>(c, depth, player_of(c, u.owner()),
				u.type(), false)));
		const int32_t shields = cost / 4;
		if (shields > 0) {
			city.status() |= outside_shields;
			add_shields(c, depth, city, plus(shields, city.shields()));
			if (u.owner() == screen_player(c)) {
				text_param(c, depth, name_of(c, u));
				civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, shields);
				civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth,
					civ3::the_main_screen(c), u.x(), u.y(),
					::source_literals::str_disband_shields.ptr().addr, 0);
				civ3::the_animator(c).map_redraw() = 1;
			}
		}
	}
	const bool watched = civ3::direct_at<civ3::game::preferences_for>(c, depth, civ3::the_game(c),
		type_of(c, u.type()).unit_class()) &
	                     watch_deaths;
	if (watched || multiplayer(c, depth)) {
		if (multiplayer(c, depth) && human(c, u.owner()))
			queue_death(c, depth, u);
		else if (!multiplayer(c, depth))
			play_death(c, depth, u);
	}
	if (multiplayer(c, depth) && human(c, u.owner())) {
		if (multiplayer(c, outer)) u.damage() = at_least_0(direct_at<max_hit_points>(c, outer, u));
		return;
	}
	direct_at<despawn>(c, outer, u, 0, true, false, false, false, false, false);
}

// The culture a sacrifice of the unit gives the city it stands in: its
// type's cost to its owner times sacrifice_culture_rate, over ten; none in
// a city of a xenophobic government where less than 0.51 of the citizens
// are of its owner's race (city_nationals_share, compared on the x87);
// twice for each improvement the city has, not obsolete, of BLDG flag
// 0x20000000.
int32_t sacrifice_culture(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0xc, loop = 0x10;
	constexpr uint32_t doubles_sacrifice = 0x20000000;
	const int32_t cost = direct_at<players::unit_cost>(c, depth, player_of(c, u.owner()), u.type(), false);
	int32_t culture = static_cast<int32_t>(u32(cost) * u32(::source_literals::sacrifice_culture_rate.get())) / 10;
	const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
	if (!city) return culture;
	const biq::Government gov = civ3::the_scenario(c).governments()[u32(
		civ3::player(c, city.owner()).government())];
	if (gov.xenophobic()) {
		const double share = direct_at<cities::nationals_share>(c, depth, city);
		if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return 0;
	}
	for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
		if (!direct_at<cities::has_improvement>(c, loop, city, b, true)) continue;
		if (direct_at<cities::improvement_obsolete>(c, loop, city, b)) continue;
		if (civ3::the_scenario(c).buildings()[u32(b)].flags() & doubles_sacrifice)
			culture = static_cast<int32_t>(u32(culture) * 2);
	}
	return culture;
}

// The frame's name of the unit is 0x104 below the entry esp, its calls
// 0x128 deep before the first that the city's tile passes, 0x130 after.
bool sacrifice(rc::Cpu& c, Unit u) {
	constexpr uint32_t outer = 0x128, depth = 0x130;
	const civ3::Text<260> name = civ3::Frame(c).local<char[260]>(0x104);
	if (u.owner() == 0 || has(c, outer, u, UnitType::flag_unit) || hp_left(c, outer, u) == 0) return false;
	if (!direct_at<players::knows_tech_with_flags>(c, outer, player_of(c, u.owner()), sacrifice_tech)) return false;
	if (civ3::player(c, u.owner()).race() == u.race()) return false;
	if (!direct_at<map::city_at>(c, outer, u.x(), u.y())) return false;
	const int32_t x = u.x(), y = u.y(), owner = u.owner();
	const City city = direct_at<map::city_at>(c, depth, x, y);
	const auto worth = static_cast<int32_t>(direct_at<sacrifice_culture>(c, depth, u));
	// Up to the culture of a city's victory (victory.cpp's
	// city_culture_to_win).
	const int32_t most = the_game(c).unknown_340()[1];
	int32_t culture = plus(worth, city.culture()[u32(city.owner())]);
	if (culture >= most) culture = most;
	const bool watched = civ3::direct_at<civ3::game::preferences_for>(c, depth, civ3::the_game(c),
		type_of(c, u.type()).unit_class()) &
	                     watch_deaths;
	if (watched || multiplayer(c, depth)) {
		if (multiplayer(c, depth) && human(c, owner))
			queue_death(c, depth, u);
		else if (!multiplayer(c, depth))
			play_death(c, depth, u);
	}
	Bytes(c, name.addr).strcpy(Bytes(c, name_of(c, u)));
	if (multiplayer(c, depth) && human(c, owner)) {
		if (multiplayer(c, depth)) u.damage() = at_least_0(direct_at<max_hit_points>(c, depth, u));
	} else {
		direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
	}
	city.culture()[u32(city.owner())] = at_least_0(culture);
	civ3::direct_at<civ3::cities::recompute_cultural_level>(c, depth, civ3::City(c, city.addr), false, false, false);
	direct_at<culture::add>(c, depth, player_of(c, owner).culture(), worth);
	if (screen_player(c) == owner) {
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name.addr, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::engine::text_param_int>(c, depth, 1, worth);
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 2, city.name().addr, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c), x,
			y, ::source_literals::str_sacrifice_report.ptr().addr, 1);
	}
	return true;
}

// A citizen of its race for each of its population cost, where the city
// grows without an improvement; the map redrawn where it is on the screen
// and the tile explored; then it goes.
// The loop's calls are 0xc deep, the others 8.
void join_city(rc::Cpu& c, Unit u, City city) {
	constexpr uint32_t depth = 8, loop = 0xc;
	for (int32_t k = 0; k < type_of(c, u.type()).population_cost(); ++k)
		if (civ3::direct_at<civ3::cities::requires_improvement_to_grow>(c, loop,
			civ3::City(c, city.addr)) == -1)
			civ3::direct_at<civ3::cities::add_population>(c, loop, city, 1, u.race());
	if (civ3::direct_at<civ3::ui::main_screen_unit_on_screen>(c, depth,
		civ3::the_main_screen(c), u, 0, 0))
		redraw_if_explored(c, depth, u);
	direct_at<despawn>(c, depth, u, 0, false, false, false, false, false, false);
}

// The city's shields its order's cost, the lesser of two asks of it, else
// a third.
// The order's costs are asked 0xc deep, the rest 8.
void hurry_production(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8, inner = 0xc;
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		city.status() |= outside_shields;
		const auto cost = [&] { return civ3::direct_at<civ3::cities::order_cost>(c, inner,
			civ3::City(c, city.addr)); };
		const int32_t first = cost();
		city.shields() = first < cost() ? first : cost();
		if (int32_t{city.owner()} == screen_player(c)) civ3::the_animator(c).map_redraw() = 1;
	}
	direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
}

// The scientific leader's age is the owner's scientific age, in a city only; the
// summary is shown where the unit's id is the screen player's number, as
// the original compares them.
void start_science_age(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	if (direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		direct_at<players::set_science_age>(c, depth, player_of(c, u.owner()), true);
		if (u.id() == screen_player(c))
			direct_at<ui::main_gui_show_notice>(c, depth, the_main_gui(c),
			                                   ::civ3::source_literals::str_summary_golden_age.ptr(), nullptr);
	}
	direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
}

// The RULE's army unit at its place, of its race; then it goes.
Unit form_army(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	const Unit made{c, civ3::direct_at<civ3::players::spawn_unit>(c, depth,
		player_of(c, u.owner()),
		the_scenario(c).rules().build_army_unit(), u.x(), u.y(),
		static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none)).addr};
	if (made) made.race() = u.race();
	direct_at<despawn>(c, depth, u, 0, false, false, false, false, false, false);
	return made;
}

// The army takes the unit's moves used where more and its damage, which the
// unit loses, and its attack; its best defender is the unit where the
// fighter prefers it, by defence times hit points and the fortification
// bonus. The original asks the unit's strength before the best defender's,
// all of them queries.
void load_into_army(rc::Cpu& c, Unit army, Unit u) {
	constexpr uint32_t depth = 0x14;
	if (army.moves_used() <= u.moves_used()) army.moves_used() = u.moves_used();
	army.damage() = at_least_0(plus(u.damage(), army.damage()));
	const bool attacked = (u.status() & has_attacked) != 0;
	u.moves_used() = 0;
	u.damage() = 0;
	if (attacked) army.status() |= has_attacked;
	army.army_size() += 1;
	const Unit top = find_unit(the_unit_list(c), army.army_top_defender());
	if (!top) {
		army.army_top_defender() = u.id();
		return;
	}
	const auto fortification = [&](const Unit& v) {
		return civ3::direct_at<civ3::units::fortification_bonus>(c, depth,
			v);
	};
	const int32_t top_hp = hp_left(c, depth, top);
	const int32_t top_strength =
		times(times(plus(fortification(top), 100), direct_at<defence_strength>(c, depth, top)), top_hp) / 100;
	const int32_t hp = hp_left(c, depth, u);
	int32_t bonus = 0;
	if (const Unit holder = direct_at<containing_army>(c, depth, u)) {
		bonus = fortification(holder);
	} else if (type_of(c, u.type()).unit_class() == land &&
	           !is_water(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y())) && u.state() == fortified &&
	           civ3::direct_at<civ3::units::moves_left>(c, depth, u) > 0) {
		bonus = civ3::the_scenario(c).rules().fortification_defence_bonus();
	}
	const int32_t strength = times(times(direct_at<defence_strength>(c, depth, u), plus(bonus, 100)), hp) / 100;
	if (direct_at<fighter::prefer_defender>(c, depth, the_fighter(c), u, strength, top, top_strength, true))
		army.army_top_defender() = u.id();
}

// No ship heals at sea, no unit on a tile another holds; a unit heals in
// its own or no one's territory, anywhere with the ability (its own or its
// army's), with the right of passage, or with a small wonder of healing.
bool can_heal_at(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	if (type_of(c, u.type()).unit_class() == sea && is_water(c, depth, tile_there(c, depth, x, y))) return false;
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
	if (holder != -1 && holder != u.owner()) return false;
	const int32_t territory = static_cast<uint8_t>(tile_there(c, depth, x, y).get_territory_at(c, depth));
	if (territory == 0 || territory == u.owner()) return true;
	if (type_has(c, depth, u.type(), UnitType::army)) return true;
	if (const Unit holding{c, the_unit_list(c).object(u.container())}; holding && has(c, depth, holding, UnitType::army))
		return true;
	if (player_of(c, u.owner()).treaties()[u32(territory)] & 2) return true;
	return direct_at<players::count_wonders_with_small_flag>(c, depth, player_of(c, u.owner()), heals, City{c, 0}) > 0;
}

// The hit points: all but one at once in a city with its class's healing
// building; else of those (all with the ability, else the elite level's,
// less one) a half in a city, a third in its own or a friend's territory
// with the ability, a quarter elsewhere; a step more with a small wonder of
// healing.
void heal(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x10;
	if (multiplayer(c, depth) &&
	    static_cast<uint8_t>(direct_at<net::unit_busy>(c, depth, the_mp_object(c), u.id())))
		return;
	const bool bonus = has(c, depth, u, UnitType::army) &&
	                   direct_at<players::count_wonders_with_small_flag>(c, depth, player_of(c, u.owner()), heals,
	                                                                     City{c, 0}) > 0;
	int32_t hp = has(c, depth, u, UnitType::army)
	                 ? direct_at<max_hit_points>(c, depth, u)
	                 : civ3::the_scenario(c).experience()[3].base_hit_points();
	hp = minus(hp, 1);
	const auto healed = [&](int32_t amount) { u.damage() = at_least_0(minus(u.damage(), amount)); };
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		const int32_t cls = type_of(c, u.type()).unit_class();
		const uint32_t building = cls == land ? heals_land : cls == sea ? heals_sea : cls == air ? heals_air : 0;
		if (building &&
		    civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, depth,
				civ3::City(c, city.addr), building) > 0) {
			healed(hp);
			return;
		}
		healed(bonus ? times(hp, 2) / 3 : hp / 2);
		return;
	}
	if (!has(c, depth, u, UnitType::army)) {
		healed(hp / 4);
		return;
	}
	const int32_t territory =
		static_cast<uint8_t>(tile_there(c, depth, u.x(), u.y()).get_territory_at(c, depth));
	if (territory != 0 && territory != u.owner() && !(player_of(c, u.owner()).treaties()[u32(territory)] & 2))
		healed(bonus ? hp / 3 : hp / 4);
	else
		healed(bonus ? hp / 2 : hp / 3);
}

// Its orders cleared (slot 0x68), and a ship fortified or on air
// superiority sees anew.
void wake(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	const bool sight = type_of(c, u.type()).unit_class() == sea && (u.state() == fortified || u.state() == air_superiority);
	u.clear_orders_at(c, depth);
	if (sight) civ3::direct_at<civ3::units::update_sight>(c, depth, u, false, false, true);
}

// Lost at sea (SHIPSUNK) or to jungle disease (UNITJUNGLEDISEASE): told to
// its owner at the screen and shown (or queued in a network game), and
// despawned outside a network game. Otherwise it heals and wakes, a ship
// sees, its air recon ends, and its turn's moves and status reset.
void start_turn(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x14;
	u.unknown_1ed() = 0;
	const auto lost = [&](uint32_t key, bool show_tile) {
		if (u.owner() == screen_player(c)) {
			if (multiplayer(c, depth)) {
				queue_death(c, depth, u);
			} else {
				if (show_tile)
					civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth,
						civ3::the_main_screen(c), u.x(), u.y());
				text_param(c, depth, name_of(c, u));
				civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth,
					civ3::the_main_screen(c), u.x(), u.y(), key, 1);
				play_death(c, depth, u);
			}
		}
		if (!multiplayer(c, depth)) direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
	};
	const auto terrain = [&] {
		return static_cast<int32_t>(tile_there(c, depth, u.x(), u.y()).terrain_type_at(c, depth));
	};
	if (u.container() == -1) {
		const auto at_risk = [&] {
			const Player p = player_of(c, u.owner());
			if (has(c, depth, u, UnitType::sinks_at_sea) && !direct_at<players::knows_tech_with_flags>(c, depth, p, safe_at_sea) &&
			    direct_at<players::count_wonders_with_flag>(c, depth, p, safe_ships, City{c, 0}) == 0 &&
			    terrain() == sea_terrain)
				return true;
			return has(c, depth, u, UnitType::sinks_in_ocean) && !direct_at<players::knows_tech_with_flags>(c, depth, p, safe_in_ocean) &&
			       terrain() == ocean;
		};
		if (at_risk()) {
			const auto civ = civ3::the_scenario(c).civilizations()[u32(
				civ3::player(c, u.owner()).race())];
			const bool trait = static_cast<uint8_t>(civ.has_trait_at(c, depth, sailors)) != 0;
			if (draw(c, depth, trait ? ship_loss_trait : ship_loss) == 0) {
				lost(::source_literals::str_ship_sunk.ptr().addr, true);
				return;
			}
		}
		if (type_of(c, u.type()).population_cost() == 0 && u.state() == fortified && terrain() == jungle &&
		    draw(c, depth, jungle_loss) == 0) {
			lost(::source_literals::str_jungle_disease.ptr().addr, false);
			return;
		}
	}
	if (u.damage() > 0 && (u.moves_used() == 0 || (u.status() & healed_moving)) &&
	    direct_at<can_heal_at>(c, depth, u, u.x(), u.y())) {
		direct_at<heal>(c, depth, u);
		if (human(c, u.owner()) && !multiplayer(c, depth) && u.damage() == 0 && u.state() == fortified &&
		    u.container() == -1) {
			if (type_of(c, u.type()).unit_class() != land ||
			    (!is_water(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y())) &&
			     !direct_at<tile::has_city>(c, depth, tile_there(c, depth, u.x(), u.y())) &&
			     !direct_at<tile::has_colony>(c, depth, tile_there(c, depth, u.x(), u.y()))))
				direct_at<wake>(c, depth, u);
		}
	}
	if (type_of(c, u.type()).unit_class() == sea && (u.state() == fortified || u.state() == air_superiority))
		civ3::direct_at<civ3::units::update_sight>(c, depth, u, false, false, true);
	if (u.status() & recon_out) direct_at<clear_air_recon>(c, depth, u);
	u.moves_used() = 0;
	u.status() &= ~turn_bits;
}

// The frame: 0x24 deep.
void despawn(rc::Cpu& c, Unit u, int32_t killer, bool count_loss, bool lose_aircraft_passengers, bool keep_landmass,
             bool keep_landmass_too, bool quiet, bool flag_home) {
	constexpr uint32_t depth = 0x24;
	const Game game = the_game(c);
	if (multiplayer(c, depth) &&
	    static_cast<uint8_t>(direct_at<net::holds_unit>(c, depth, the_mp_object(c), u)))
		direct_at<net::forget_unit>(c, depth, the_mp_object(c), u.id());
	const auto landmass = static_cast<int16_t>(
		direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass_at(c, depth));
	const int32_t id = u.id(), owner = u.owner(), type = u.type();
	const bool is_king = has(c, depth, u, UnitType::king);
	has(c, depth, u, UnitType::flag_unit);
	const auto replay = [&](uint32_t kind, int32_t who, uint32_t what) {
		civ3::direct_at<civ3::replay::add>(c, depth, civ3::the_replay(c), static_cast<uint8_t>(kind),
			who, u.x(), u.y(), what, 0);
	};
	if (!quiet && is_king && (game.flags() & king_games)) replay(replay_king, u.owner(), name_of(c, u));
	if (u.moving()) {
		civ3::direct_at<civ3::ui::animator_drop_unit>(c, depth, civ3::the_animator(c), u.addr);
		u.moving() = 0;
	}
	if (u.group_move()) civ3::direct_at<civ3::units::leave_group>(c, depth, u);
	const auto race_player = [&](int32_t race) {
		const auto civ = civ3::the_scenario(c).civilizations()[u32(race)];
		return int32_t{static_cast<int8_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
			civ3::biq::Civilization(c, civ.addr)))};
	};
	if (count_loss) {
		const auto rp = civ3::direct_at<civ3::biq::civilization::player>(c, depth,
			civ3::biq::Civilization(c, civ3::the_scenario(c).civilizations()[u32(u.race())].addr));
		if (rp != u.owner()) player_of(c, rp).relations()[u32(u.owner())][units_lost] += 1;
	}

	// In a flag game, a flag goes home or stays as a unit of its own.
	if (game.flags() & flag_games) {
		const bool captured_elsewhere = civ3::the_scenario(c).game_setup().capture_any_flag() && killer != 0 &&
		                                killer != owner;
		if (u.captive_race() != -1) {
			const auto home = [&] {
				const int32_t to = u.captive_race() == -1 ? -1 : race_player(u.captive_race());
				civ3::direct_at<civ3::replay::add>(c, depth, civ3::the_replay(c),
					static_cast<uint8_t>(replay_flag), to, u.x(), u.y(), 0, 0);
				const int16_t captive = u.captive_type();
				const int32_t at = u.captive_race() == -1 ? -1 : race_player(u.captive_race());
				civ3::direct_at<civ3::players::spawn_at_capital>(c, depth, civ3::Player(c, player_of(c, at).addr),
					int32_t{captive});
			};
			if (is_water(c, depth, tile_there(c, depth, u.x(), u.y()))) {
				if (!captured_elsewhere) home();
			} else if (flag_home || civ3::player(c, owner).id() == 0) {
				home();
			} else {
				const Unit made{c, civ3::direct_at<civ3::players::spawn_unit>(c, depth,
					civ3::Player(c, player_of(c, owner).addr), int32_t{u.captive_type()}, u.x(), u.y(),
					static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, static_cast<int32_t>(none)).addr};
				if (made) made.race() = u.captive_race();
			}
		} else if (has(c, depth, u, UnitType::flag_unit) && flag_home && !captured_elsewhere) {
			const int32_t race = u.race();
			replay(replay_flag, race, 0);
			civ3::direct_at<civ3::players::spawn_at_capital>(c, depth, civ3::Player(c, player_of(c, race).addr),
				u.type());
		}
	}
	civ3::direct_at<civ3::ui::animator_forget_unit>(c, depth, civ3::the_animator(c),
		u);
	u.damage() = at_least_0(direct_at<max_hit_points>(c, depth, u));
	civ3::direct_at<civ3::units::set_escortee>(c, depth, u, static_cast<int32_t>(none));
	// A kill's score in the games that count them: a tenth of its cost
	// times the game's rate.
	if ((game.flags() & kill_score_games) && killer != 0 && killer != owner) {
		const int32_t rate = game.unknown_340()[6];
		civ3::player(c, killer).victory_points()[0] +=
			times(type_of(c, u.type()).shield_cost() / 10, rate);
		player_of(c, killer).unknown_15b8()[1] +=
			times(type_of(c, u.type()).shield_cost() / 10, rate);
	}

	// Its escorters let go; its passengers go down with it (with the
	// ability, an aircraft's where asked, a ship's at sea) or disembark.
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c, units.object(i)};
		if (!v) continue;
		if (v.escortee() == id) civ3::direct_at<civ3::units::set_escortee>(c, depth, v,
			static_cast<int32_t>(none));
		if (v.container() != id) continue;
		const int32_t cls = type_of(c, u.type()).unit_class();
		if (has(c, depth, u, UnitType::army) || (cls == air && lose_aircraft_passengers) ||
		    (cls == sea && is_water(c, depth, tile_there(c, depth, u.x(), u.y()))))
			direct_at<despawn>(c, depth, v, killer, false, false, false, false, false, false);
		else
			civ3::direct_at<civ3::units::disembark>(c, depth, v, static_cast<int32_t>(none),
				static_cast<int32_t>(none));
	}
	civ3::direct_at<civ3::units::move>(c, depth, u, static_cast<int32_t>(none),
		static_cast<int32_t>(none));

	game.unit_count() -= 1;
	civ3::player(c, owner).unit_count() -= 1;
	const auto bombards = [&] { return type_of(c, u.type()).bombard_strength() > 0; };
	const bool is_military = [&] {
		if (direct_at<attack_strength>(c, depth, u) > 0 || direct_at<defence_strength>(c, depth, u) > 0) return true;
		if (bombards() && !has(c, depth, u, UnitType::cruise_missile)) return true;
		const int32_t of_army = direct_at<army_type>(c, depth, u);
		if (type_has(c, depth, u.type(), UnitType::nuclear)) return true;
		if (of_army != -1 && type_has(c, depth, of_army, UnitType::nuclear)) return true;
		return bombards() && has(c, depth, u, UnitType::cruise_missile);
	}();
	if (is_military) civ3::player(c, owner).military_unit_count() -= 1;
	const Player p = player_of(c, owner);
	direct_at<players::unit_type_lost>(c, depth, p, type, 1);
	Field<int16_t> count = p.unit_type_counts()[u32(type)];
	if (count) {
		count -= 1;
		if (type_has(c, depth, type, UnitType::army)) {
			Field<int16_t> armies = p.army_count();
			armies = static_cast<int16_t>(at_least_0(int32_t{armies} - 1));
		}
	}
	civ3::direct_at<civ3::ui::animator_forget_unit>(c, depth, civ3::the_animator(c),
		u);
	civ3::direct_at<civ3::engine::unit_animation_release>(c, depth, civ3::the_unit_art(c),
		civ3::Animation(c, u.animation().addr));
	u.unknown_1dc() = 0;
	if (units.slots().get() && id >= 0 && id <= units.last() && units.slots()[u32(id)].item()) {
		civ3::direct_at<civ3::id_list::deferred_delete>(c, depth, units.slots()[u32(id)].item());
		units.slots()[u32(id)].item() = 0;
		units.slots()[u32(id)].next_free() = units.free_head();
		units.free_head() = id;
		units.free_count() += 1;
	}
	if (civ3::the_main_screen(c).current_unit() == u.addr)
		civ3::direct_at<civ3::ui::main_screen_select_unit>(c, depth, civ3::the_main_screen(c), 0,
			0);
	if (!keep_landmass && !keep_landmass_too && !quiet) {
		const bool regicide = is_king && (game.flags() & regicide_landmass);
		direct_at<players::check_elimination>(c, depth, p, int32_t{landmass}, killer, regicide);
	}
}

// It hands the group on: its first escorter escorts its escortee, or,
// where it led the group, takes over its go-to; then each of its escorters
// is let go, its record reset to ten free slots by the vector's resize, and
// it leaves its escortee and stands without orders. The escorters' cursor,
// and the 0 the resize grows by, are a local 4 below the entry esp.
void leave_group(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	civ3::Local<int32_t> local = civ3::Frame(c).local<int32_t>(depth);
	const UnitEscorters e = u.escorters();
	const civ3::biq::IntVector ids = e.ids();
	const auto size = [&] { return civ3::direct_at<civ3::int_vector::size>(c, depth, ids); };
	const auto first_escorter = [&] {
		return unit_by_id(c, direct_at<escorters_next>(c, depth, e, local.ptr(), true));
	};
	for (uint32_t i = 0; i < size(); ++i) {
		if (e.first()[i].get() == -1) continue;
		if (const Unit v = first_escorter()) direct_at<set_escortee>(c, depth, v, u.escortee());
		break;
	}
	if (u.escortee() == -1) {
		if (const Unit v = first_escorter()) {
			const int32_t gx = u.goto_x(), gy = u.goto_y();
			direct_at<set_state>(c, depth, v, Unit::go_to);
			v.goto_x() = gx;
			v.goto_y() = gy;
		}
	}
	for (uint32_t i = 0; e.first().get() && i < (static_cast<uint32_t>(static_cast<int32_t>(e.last().get() - e.first().get()) >> 2)); ++i) {
		const int32_t id = e.first()[i].get();
		if (id == -1) continue;
		if (const Unit v = unit_by_id(c, id)) direct_at<set_escortee>(c, depth, v, -1);
	}
	local = 0;
	civ3::direct_at<civ3::int_vector::resize_entry>(c, depth, ids, 10, local.addr);
	for (uint32_t i = 0; i < 10; ++i) e.first()[i].set(static_cast<int32_t>(0xFFFFFFFFu));
	e.count() = e.first().get() ? static_cast<int32_t>(static_cast<int32_t>(e.last().get() - e.first().get()) >> 2) : 0;
	direct_at<set_escortee>(c, depth, u, -1);
	u.group_move() = 0;
	direct_at<set_state>(c, depth, u, Unit::no_orders);
}

} // namespace civ3::units

CIV3_ADAPTER(city_not_capped_or_starving, civ3::cities::not_capped_or_starving);
CIV3_ADAPTER(unit_upgrade, civ3::units::upgrade);
CIV3_ADAPTER(unit_disband, civ3::units::disband);
CIV3_ADAPTER(unit_sacrifice_culture, civ3::units::sacrifice_culture);
CIV3_ADAPTER(unit_sacrifice, civ3::units::sacrifice);
CIV3_ADAPTER(unit_join_city, civ3::units::join_city);
CIV3_ADAPTER(unit_hurry_production, civ3::units::hurry_production);
CIV3_ADAPTER(unit_start_science_age, civ3::units::start_science_age);
CIV3_ADAPTER(unit_form_army, civ3::units::form_army);
CIV3_ADAPTER(unit_add_to_army, civ3::units::load_into_army);
CIV3_ADAPTER(unit_can_heal_at, civ3::units::can_heal_at);
CIV3_ADAPTER(unit_heal, civ3::units::heal);
CIV3_ADAPTER(unit_wake, civ3::units::wake);
CIV3_ADAPTER(unit_start_turn, civ3::units::start_turn);
CIV3_ADAPTER(unit_despawn, civ3::units::despawn);
CIV3_ADAPTER(unit_leave_group, civ3::units::leave_group);

namespace civ3::culture {

int32_t add(rc::Cpu&, Culture self, int32_t n) {
	const int32_t total = static_cast<int32_t>(static_cast<uint32_t>(self.total()) + static_cast<uint32_t>(n));
	self.total() = total < 0 ? 0 : total;
	return self.total();
}

} // namespace civ3::culture

CIV3_ADAPTER(culture_add, civ3::culture::add);

// unit_set_moving(moving): the unit put in the animator's list of units
// whose moves it animates, or taken out, as its flag changes.
void civ3::game::unit_set_moving(rc::Cpu& c, const civ3::Unit u, const uint8_t moving) {
	if (!u.moving() && moving) {
		civ3::direct_at<civ3::ui::animator_add_moving>(c, 8, civ3::the_animator(c),
			u);
	} else if (u.moving() && !moving) {
		civ3::direct_at<civ3::ui::animator_drop_unit>(c, 8, civ3::the_animator(c), u.addr);
	}
	u.moving() = moving;
	return;
}
CIV3_ADAPTER(unit_set_moving, civ3::game::unit_set_moving);
