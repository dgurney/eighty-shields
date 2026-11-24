// The world's turn: the plague and each
// city's turn of it, and the resources that run out every fifth turn, which
// perform_interturn runs after the players' production phases.
//
// The original reads the GAME section's plague at an address of its own
// (game_setup_plague), past the part of the section the tester keeps; the
// hand-written code does the same. Its calls are at the depths of the
// original's, below the locals whose addresses it passes.

#include "platform/process.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(city_bombard_defence);
CIV3_HAND_WRITTEN(city_catch_plague);
CIV3_HAND_WRITTEN(city_form_show);
CIV3_HAND_WRITTEN(city_animation_setup);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(colony_remove);
CIV3_HAND_WRITTEN(map_resource_count);
CIV3_HAND_WRITTEN(map_set_resource_count);
CIV3_HAND_WRITTEN(map_resource_site_ok);
CIV3_HAND_WRITTEN(trade_net_recompute_resources);
CIV3_HAND_WRITTEN(dataio_assign);
CIV3_HAND_WRITTEN(lava_resize);
CIV3_HAND_WRITTEN(lava_size);
CIV3_HAND_WRITTEN(lava_out_of_range);
CIV3_HAND_WRITTEN(lava_at);
CIV3_HAND_WRITTEN(terrain_name);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(player_spawn_unit);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;

// The GAME section's plague fields, by their offsets from its name
// (game_setup_plague).
constexpr uint32_t setup(uint32_t field) { return field - uint32_t{offsetof(civ3::biq::GameSetupLayout, plague_name)}; }
constexpr uint32_t permit_plagues = setup(offsetof(civ3::biq::GameSetupLayout, permit_plagues)),
                   earliest_start = setup(offsetof(civ3::biq::GameSetupLayout, plague_earliest_start)),
                   variation = setup(offsetof(civ3::biq::GameSetupLayout, plague_variation)),
                   duration = setup(offsetof(civ3::biq::GameSetupLayout, plague_duration)),
                   strength = setup(offsetof(civ3::biq::GameSetupLayout, plague_strength)),
                   grace_period = setup(offsetof(civ3::biq::GameSetupLayout, plague_grace_period)),
                   max_occurrences = setup(offsetof(civ3::biq::GameSetupLayout, plague_max_occurrences)),
                   drawn_variation = setup(offsetof(civ3::biq::GameSetupLayout, unknown_1b90));
// The plague's draws: of its start around the earliest, of a city's
// catching it, of each unit's death and of a citizen's; the most of a
// city's losses that add to the last two, and the largest city size that
// counts.
constexpr uint32_t start_draw = 100, catch_draw = 0x400, unit_draw = 0x800, citizen_draw = 0x6e8;
constexpr int32_t most_losses = 20, most_size = 12;
// The tech that cuts a city's chance of the plague to an eighth [guess:
// Medicine], and the messages' keys.
constexpr int32_t plague_tech = 8;
// A city's animation of the plague.
constexpr int32_t plague_animation = 0xb;
constexpr uint32_t animation_random_start = 1, animation_unread = 5;
// The resources' upkeep's turns, and the GOOD types that can run out
// (luxuries and strategic ones) and that move elsewhere (strategic ones).
constexpr int32_t upkeep_turns = 5;
constexpr int32_t good_luxury = civ3::biq::Resource::luxury, good_strategic = civ3::biq::Resource::strategic;
constexpr uint32_t map_slot_resource_site = 0x44;
// A volcano's terrain, its stages (Tile's unknown_34: 1 to 3 smoking, 4
// erupting), the effects of smoke and lava, the most years that count
// toward an eruption, the eruption's lava tiles and the chances of a lava
// flow to a neighbour, more beside another; the neighbours. The effects
// start at a random frame, and their last argument (5), unread.
constexpr int32_t volcano = 10, erupting = 4, smoke_effect = 9, lava_effect = 0xa, most_years = 50;
constexpr uint8_t effect_random_start = 1;
constexpr int32_t effect_unread = 5;
constexpr uint32_t lava_tiles = 3, stage_draw = 4, lava_draw = 100;
constexpr int32_t lava_chance = 15, lava_beside_lava = 25, neighbours = 9;
// Global warming: the terrains it changes (below the count's 0xb), those
// below 4 told as a change of terrain [guess: the terrain kinds], and the
// tile flags it clears [guess: irrigation and mines].
constexpr int32_t terrain_count = 0xb, told_as_change = 4;
constexpr uint32_t warming_flags = 0xc;
constexpr uint32_t terrain_size = 0xf0;
// A barbarian camp: the tries (a sixteenth of the tiles, none below 16),
// the tiles around it that must hold no unit, its overlay, the tribes of
// a culture group, the game's bytes of the tribes in use (Game+0x70), the
// tribe of none, and the units it starts with.
constexpr uint32_t camp_tiles_around = 0x19, camp_overlay = 0x80, tribes_per_group = 15, tribes_used = 0x70;
constexpr int32_t no_tribe = 0x4b, camp_units = 2;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

template <class T> Field<T> plague_field(const Cpu& c, uint32_t off) { return {c.mem, civ3::globals::game_setup_plague + off}; }
uint32_t player_at(int32_t q) { return civ3::globals::players + u32(q) * player_size; }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xFFFF;
}
// A year, as the plague counts them: 0 is 1.
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }
civ3::biq::Resource good(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Resource>(c.mem, civ3::globals::scenario_goods)[u32(g)];
}
civ3::biq::UnitType type_of(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}

template <class F> void each_city(Cpu& c, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i)
		if (const City city = civ3::find_city(civ3::the_city_list(c), i)) f(city);
}

// The tile at a place, as the original inlines tile_at's index.
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
}
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(tile_index(map, x, y)));
}
// The same, as the original inlines map::tile too: the dummy tile off the
// array.
Tile tile_inline(const Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = tile_index(map, x, y);
	if (!map.tiles().get() || index >= map.tile_count()) return civ3::dummy_tile(c);
	return {c.mem, Field<uint32_t>(c.mem, map.tiles().get() + 4 * index)};
}
// A map index's place, as the original inlines the map's index_to_xy.
void place_of(Cpu& c, const Map& map, int32_t t, int32_t& x, int32_t& y, const char* fn) {
	const int32_t half = map.width() >> 1;
	y = quotient(c, t, half, fn);
	x = (y & 1) + remainder(c, t, half, fn) * 2;
}

void text_param(Cpu& c, uint32_t depth, uint32_t i, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {i, text, none, none});
}
void map_message(Cpu& c, uint32_t depth, int32_t x, int32_t y, uint32_t key) {
	civ3::method_at(c, depth, civ3_main_screen_map_message, civ3::globals::main_screen, {u32(x), u32(y), key, 1});
}

} // namespace

namespace civ3::cities {

// The plague's turn in a city (`depth` 0xc, and 0x10 where a register more
// is saved; the original's frame is 0x14 there): its catching it at the
// chance's draw; then where it has it,
// each unit on its tile at a draw of 0x800 below the strength and five of
// each of its losses (at most 20) dies, a land unit only and not of the
// immune ability [guess], and a
// citizen at a draw of 0x6e8 below the same; the city screen that the
// plague asked for, and its animation. The stack walk's next slot is a
// local 4 below the entry esp.
void plague_turn(rc::Cpu& c, City city) {
	constexpr uint32_t outer = 0xc, inner = 0x10;
	const units::Stack stack{c, c.esp - 4};
	const int32_t n = city.population().size() < most_size ? city.population().size().get() : most_size;
	const int32_t owner = city.owner();
	const int32_t capital = Field<int32_t>(c.mem, globals::players_capital + u32(owner) * player_size);
	bool connected = false;
	if (capital != -1) {
		const City cap{c.mem, direct_at<id_list::object>(c, outer, the_city_list(c), capital)};
		connected = direct_at<trade_net::connected>(c, outer, TradeNet(c, globals::trade_net), city, cap, owner);
	}
	const int32_t k = connected ? times(n, 10) : times(n, 5);
	const int32_t v = city.tile_yields()[2];
	int32_t chance = plus(plus(v, k), times(v, 4));
	if (direct_at<cities::size_level>(c, inner, city) <= 0 &&
	    static_cast<int32_t>(method_at(c, inner, civ3_city_bombard_defence, city.addr)) > 0)
		chance = plus(chance, times(n, 4));
	const int32_t r = draw(c, inner, catch_draw);
	const int32_t power = plague_field<int32_t>(c, strength);
	chance = plus(times(power, chance) / 100, chance / 2);
	if (direct_at<players::has_tech>(c, inner, Player{c.mem, player_at(owner)}, plague_tech)) chance /= 8;
	const CityCtpg plague = city.ctpg();
	if (!plague.infected()) {
		if (r < chance) direct_at<catch_plague>(c, inner, city);
	}
	if (plague.infected()) {
		const int32_t x = city.x(), y = city.y();
		const auto deadly = [&] {
			const int32_t losses = plague.losses() < most_losses ? plague.losses().get() : most_losses;
			return plus(power, times(losses, 5));
		};
		if (direct_at<map::in_bounds>(c, inner, the_map(c), x, y)) {
			const IdList units = the_unit_list(c);
			for (int32_t slot = stack.first(tile_at(c, inner, x, y), inner); slot != -1; slot = stack.after()) {
				if (draw(c, inner, unit_draw) >= deadly()) continue;
				const Unit u{c.mem, units.object(slot)};
				if (!u || type_of(c, u.type()).unit_class() != biq::UnitType::land || direct_at<units::has_ability>(c, inner, u, biq::UnitType::king))
					continue;
				if (u.owner() == screen_player(c)) {
					text_param(c, inner, 0, rc::rd8(c.mem, u.name().addr) ? u.name().addr : type_of(c, u.type()).name().addr);
					text_param(c, inner, 1, globals::game_setup_plague);
					map_message(c, inner, x, y, globals::str_plague_kill);
				}
				direct_at<units::despawn>(c, inner, u, 0, false, false, false, false, false, false);
				plague.losses() = plague.losses() + 1;
			}
		}
		const int32_t r2 = draw(c, inner, citizen_draw);
		if (city.population().size() > 1 && r2 < deadly()) {
			direct_at<remove_population>(c, inner, city, 1, -1, false);
			if (int32_t{city.owner()} == screen_player(c)) {
				text_param(c, inner, 0, city.name().addr);
				text_param(c, inner, 1, globals::game_setup_plague);
				map_message(c, inner, city.x(), city.y(), globals::str_summary_plague);
			}
		}
	}
	if (Field<uint8_t>(c.mem, globals::zoom_to_city)) {
		method_at(c, outer, civ3_city_form_show, globals::city_form, {city.addr, 0});
		Field<uint8_t>(c.mem, globals::zoom_to_city) = 0;
	}
	if (plague.infected()) {
		if (city.animation_id() != 0) {
			method_at(c, outer, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
			city.animation_id() = 0;
		}
		const Tile t = tile_at(c, outer, city.x(), city.y());
		const int32_t screen_id = Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * player_size);
		if (t.explored() & bit(screen_id))
			method_at(c, outer, civ3_city_animation_setup, city.addr, {u32(plague_animation), animation_random_start, animation_unread});
	} else if (city.animation_id() == plague_animation) {
		method_at(c, outer, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
		city.animation_id() = 0;
	}
}

// The plague caught: a city free of it takes the year of a new date of the
// turn (1 for the year 0) and becomes infected, its losses one more, and a
// citizen lost where it has more than one; the screen player's city told:
// by a summary where the player has seen the plague's popup, else (not in
// a network game) by the popup VERBOSE_PLAGUE, after which the player has.
// The date and the popup are the original's locals, 0x2730 and 0x26c0
// below the entry esp.
void catch_plague(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x2744;
	const CityCtpg plague = city.ctpg();
	if (!plague.infected()) {
		const int32_t turn = the_game(c).turn();
		const Date d{c.mem, c.esp - 0x2730};
		method_at(c, depth, civ3_dataio_construct, d.addr);
		d.io().vtable() = globals::date_vtable;
		method_at(c, depth, civ3_date_construct, d.addr);
		direct_at<date::set_turn>(c, depth, d, turn);
		plague.year() = d.year() == 0 ? 1 : d.year().get();
		method_at(c, depth, civ3_dataio_destruct, d.addr);
	}
	plague.infected() = 1;
	plague.losses() = plague.losses() + 1;
	if (city.population().size() > 1) direct_at<remove_population>(c, depth, city, 1, -1, false);
	const int32_t owner = city.owner();
	if (owner != screen_player(c)) return;
	Field<uint32_t> flags(c.mem, player_at(owner) + uint32_t{offsetof(Player::Layout, flags)});
	if (flags & Player::plague_popup_shown) {
		text_param(c, depth, 0, city.name().addr);
		text_param(c, depth, 1, globals::game_setup_plague);
		map_message(c, depth, city.x(), city.y(), globals::str_summary_plague);
		return;
	}
	if (multiplayer(c, depth)) {
		flags |= Player::plague_popup_shown;
		return;
	}
	text_param(c, depth, 0, city.name().addr);
	const Player p{c.mem, player_at(owner)};
	const int32_t gender = static_cast<int32_t>(direct_at<players::leader_gender>(c, depth + 8, p));
	// Below the text's parameters' two -1s, which the original pushes first.
	text_param(c, depth, 1, direct_at<biq::government::leader_title>(c, depth + 8, globals::leader_titles, p.government(), gender).addr);
	text_param(c, depth, 2, globals::game_setup_plague);
	rc::wr8(c.mem, globals::temp_str, 0);
	civ3::guest_copy(c, globals::temp_str, globals::str_verbose_plague, 15);
	const uint32_t popup = c.esp - 0x26c0;
	ui::construct_game_popup(c, depth, GamePopup(c, popup));
	c.ecx = popup;
	call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + Popup::text_slot),
	                 {globals::script_path, globals::temp_str, none, 0, 0, 0});
	if (method_at(c, depth, civ3_popup_show, popup, {0, 0}) != 0) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
	flags |= Player::plague_popup_shown;
	using ui::Inline;
	constexpr ui::GamePopupInlines inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
	ui::destruct_game_popup<inlines>(c, depth, GamePopup(c, popup));
}

// The plague's end in a city: its infection and losses cleared, and its
// animation of the plague released.
void plague_end(rc::Cpu& c, City city) {
	const CityCtpg plague = city.ctpg();
	plague.infected() = 0;
	plague.losses() = 0;
	if (city.animation_id() == plague_animation) {
		method_at(c, 4, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
		city.animation_id() = 0;
	}
}

} // namespace civ3::cities

namespace civ3::world {

// The plague, outside a network game where the scenario permits it and
// fewer than its most have come and gone. Its start is drawn once around
// the earliest, by the variation × the grace period [sic] in hundredths;
// it comes in the year of it, or later where the last turn's year was
// before it (a turn of several years), for its duration, each city having
// its turn of it; then its end in each, and the next start drawn as much
// around the grace period after this year. The years are its dates' (0 is
// 1). Its date of now is a local below the entry esp.
void plague(rc::Cpu& c) {
	constexpr uint32_t depth = 0x88;
	if (multiplayer(c, depth) || !plague_field<uint8_t>(c, permit_plagues)) return;
	const Plague p = the_game(c).plague();
	if (p.occurrences() >= plague_field<int32_t>(c, max_occurrences)) return;
	const Date now{c.mem, c.esp - 0x7c};
	const int32_t turn = the_game(c).turn();
	method_at(c, depth, civ3_dataio_construct, now.addr);
	now.io().vtable() = globals::date_vtable;
	method_at(c, depth, civ3_date_construct, now.addr);
	direct_at<date::set_turn>(c, depth, now, turn);
	const auto spread = [&] {
		const int32_t s =
			times(plague_field<int32_t>(c, variation), plague_field<int32_t>(c, grace_period)) / 100;
		const int32_t d = draw(c, depth, start_draw);
		return minus(times(s, d) / 100, s / 2);
	};
	if (plague_field<int32_t>(c, drawn_variation) == -1) {
		plague_field<int32_t>(c, drawn_variation) = draw(c, depth, u32(plague_field<int32_t>(c, variation)));
		const int32_t start = plus(plague_field<int32_t>(c, earliest_start), spread());
		if (start > year_of(now.year())) plague_field<int32_t>(c, earliest_start) = start;
	}
	const int32_t last = year_of(p.checked().year());
	direct_at<date::set_turn>(c, depth, p.checked(), the_game(c).turn());
	const int32_t year = year_of(now.year()), start = plague_field<int32_t>(c, earliest_start);
	const auto turns = [&] { each_city(c, [&](const City& city) { direct_at<cities::plague_turn>(c, depth, city); }); };
	if (year < start) {
		// Not yet.
	} else if (year == start || last < start) {
		direct_at<date::set_turn>(c, depth, p.start(), the_game(c).turn());
		turns();
	} else if (plus(year_of(p.start().year()), plague_field<int32_t>(c, duration)) > year) {
		turns();
	} else {
		each_city(c, [&](const City& city) { direct_at<cities::plague_end>(c, depth, city); });
		p.occurrences() = p.occurrences() + 1;
		if (p.occurrences() < plague_field<int32_t>(c, max_occurrences)) {
			const int32_t grace = plague_field<int32_t>(c, grace_period);
			plague_field<int32_t>(c, earliest_start) = plus(plus(spread(), year_of(now.year())), grace);
		}
	}
	method_at(c, depth, civ3_dataio_destruct, now.addr);
}

// Every fifth turn, a luxury or strategic resource on a tile that its owner
// (a colony's, else the territory's) works [guess: the 0x6e words] and
// whose tech it knows runs out at a draw of 1 in the GOOD's chance.
void resource_upkeep(rc::Cpu& c) {
	if (remainder(c, the_game(c).turn(), upkeep_turns, "world_resource_upkeep") != 0) return;
	civ3::platform_at<platform::process::debug_output>(c, 0xc, globals::str_resource_upkeep);
	constexpr uint32_t depth = 0x18;
	const Map map = the_map(c);
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		int32_t x, y;
		place_of(c, map, t, x, y, "world_resource_upkeep");
		const int32_t g = static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::get_resource_slot));
		if (g == -1) continue;
		const biq::Resource r = good(c, g);
		if (r.type() != good_luxury && r.type() != good_strategic) continue;
		int32_t owner;
		if (direct_at<tile::has_colony>(c, depth, tile_at(c, depth, x, y))) {
			owner = static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::building_owner_slot));
			if (owner == -1) continue;
		} else {
			owner = static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::get_territory_slot) & 0xFF);
			if (owner == 0) continue;
		}
		if (!direct_at<players::has_tech>(c, depth, Player{c.mem, player_at(owner)}, r.required_tech())) continue;
		if (static_cast<uint16_t>(tile_at(c, depth, x, y).connected_city()[u32(owner)].get()) == 0xFFFF) continue;
		const int32_t chance = good(c, g).disappearance_probability();
		if (chance == 0 || draw(c, depth, u32(chance)) != 0) continue;
		direct_at<map::resource_runs_out>(c, depth, map, static_cast<int32_t>(u32(x) & 0xFFFF),
		                                  static_cast<int32_t>(u32(y) & 0xFFFF), owner == screen_player(c));
	}
}

// Lava over (x, y): its roads, railroads, mines, irrigation, fortress,
// barricade and airbase, outpost and radar tower gone, pollution on land,
// a city on it razed and the units on it lost, each told to the screen
// player where it is theirs or they see the city, the units once.
void volcano_lava(rc::Cpu& c, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const uint32_t next = c.esp - 4;
	const Map map = the_map(c);
	const auto tile = [&] { return tile_at(c, depth, x, y); };
	const auto has = [&](Tile::Slot slot) { return static_cast<uint8_t>(virtual_at(c, depth, tile().addr, slot, {0})) != 0; };
	const auto clear = [&](uint32_t bits) { virtual_at(c, depth, tile().addr, Tile::clear_flags_slot, {Tile::overlays, bits, u32(x), u32(y)}); };
	if (has(Tile::has_railroad_slot)) clear(Tile::railroad);
	if (virtual_at(c, depth, tile().addr, Tile::get_overlays_slot, {0}) & (Tile::road | Tile::railroad | Tile::mine | Tile::irrigation))
		clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation);
	if (has(Tile::has_airfield_slot)) {
		const int16_t id = static_cast<int16_t>(virtual_at(c, depth, tile().addr, Tile::get_building_slot));
		if (const uint32_t b = IdList(c, globals::airbase_list).object(id))
			direct_at<buildings::remove_airbase>(c, depth, MapBuilding(c.mem, b), true);
	}
	if (has(Tile::has_outpost)) direct_at<map::remove_outpost>(c, depth, map, x, y);
	if (has(Tile::has_radar_slot)) direct_at<map::remove_radar_tower>(c, depth, map, x, y);
	clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation | Tile::fortress | Tile::barricade | Tile::airfield |
	      Tile::radar | Tile::outpost);
	if (static_cast<uint8_t>(virtual_at(c, depth, tile().addr, Tile::is_water_slot))) return;
	virtual_at(c, depth, tile().addr, Tile::set_flags_slot, {Tile::overlays, Tile::pollution, u32(x), u32(y)});
	if (const City city = direct_at<map::city_at>(c, depth, x, y)) {
		const int32_t id = Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * player_size);
		if (tile().explored() & bit(id)) {
			text_param(c, depth, 0, city.name().addr);
			map_message(c, depth, x, y, globals::str_vlc_kills_city);
		}
		direct_at<cities::raze>(c, depth, city, int32_t{city.owner()}, false);
	}
	// Whether the screen player was told of a unit lost, a byte the original
	// keeps in the `y` argument's slot, which its caller's frame holds.
	Field<uint8_t> told(c.mem, c.esp + 8);
	told = 0;
	if (!(x >= 0 && x < map.width() && y >= 0 && y < map.height())) return;
	// The units on it, by tile_units_get, then the walk inlined.
	const TileUnits list = the_tile_units(c);
	const IdList units = the_unit_list(c);
	const int32_t first = static_cast<int32_t>(virtual_at(c, depth, tile().addr, Tile::get_unit_slot));
	for (int32_t id = direct_at<tile_units::get>(c, depth, list, first, gaddr<int32_t>(next)); id != -1;) {
		if (const Unit u = find_unit(units, id)) {
			if (!told && u.owner() == screen_player(c)) {
				map_message(c, depth, x, y, globals::str_vlc_kills_unit);
				told = 1;
			}
			direct_at<units::despawn>(c, depth, u, 0, false, false, false, false, false, true);
		}
		const int32_t slot = Field<int32_t>(c.mem, next);
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			const civ3::TileUnitSlot s = list.slots()[u32(slot)];
			Field<int32_t>(c.mem, next) = s.next();
			id = s.unit();
		} else {
			Field<int32_t>(c.mem, next) = -1;
			id = list.no_unit();
		}
	}
}

// The volcanoes and global warming. Outside a network game, the years
// since the game's date of the last volcanoes' turn (at most 50) give each
// volcano its chance: a dormant one starts smoking at a draw of the GAME's
// eruption period below them (1 to 4 stages), a smoking one goes on, the
// fourth erupts, its lava flowing to up to three neighbours (likelier
// beside a flow already), and the game's date becomes now's. Then the
// world's pollution (its cities' and the game's 0x40 squared) sets the
// warming level against its tiles, and as many times as a tenth of it
// (and one), at a draw of the tiles below it, a random land tile turns to
// the terrain it warms to, told where the person sees it. Now's date, the
// lava's neighbours' offsets and a value for the lava's vector are locals
// below the entry esp, at the original's places.
void climate(rc::Cpu& c) {
	constexpr uint32_t depth = 0xc0;
	const uint32_t dx = c.esp - 0xa0, dy = c.esp - 0x9c;
	const uint32_t dx2 = c.esp - 0x98, dy2 = c.esp - 0x8c;
	const uint32_t fill = c.esp - 0x14;
	const Game game = the_game(c);
	const Map map = the_map(c);
	if (!multiplayer(c, depth)) {
		const Date now{c.mem, c.esp - 0x84};
		const int32_t turn = game.turn();
		method_at(c, depth, civ3_dataio_construct, now.addr);
		now.io().vtable() = globals::date_vtable;
		method_at(c, depth, civ3_date_construct, now.addr);
		direct_at<date::set_turn>(c, depth, now, turn);
		const Date last = game.date();
		if (last.unit() != now.unit()) method_at(c, depth, civ3_date_construct, last.addr);
		int32_t years = minus(year_of(now.year()), year_of(last.year()));
		if (years > 1) {
			if (years > most_years) years = most_years;
			const auto wrapped = [&](int32_t x, int32_t y, uint32_t ox, uint32_t oy) {
				const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(Field<int32_t>(c.mem, ox), x));
				const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(Field<int32_t>(c.mem, oy), y));
				return std::pair{nx, ny};
			};
			const auto seen = [&](int32_t x, int32_t y) {
				const int32_t id = Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * player_size);
				return (tile_at(c, depth, x, y).explored() & bit(id)) != 0;
			};
			for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
				int32_t x, y;
				place_of(c, map, t, x, y, "world_climate");
				x = static_cast<int32_t>(u32(x) & 0xFFFF);
				y = static_cast<int32_t>(u32(y) & 0xFFFF);
				const Tile tile = tile_at(c, depth, x, y);
				if (static_cast<int32_t>(virtual_at(c, depth, tile.addr, Tile::terrain_type_slot)) != volcano) continue;
				const int32_t stage = static_cast<int32_t>(virtual_at(c, depth, tile.addr, Tile::get_unknown_34_slot));
				if (stage <= 0 || stage > erupting) {
					const int32_t r = draw(c, depth, u32(Field<int32_t>(c.mem, globals::game_setup_eruption_period)));
					if (r >= years) {
						virtual_at(c, depth, tile.addr, Tile::set_unknown_34_slot, {0});
						direct_at<tile::stop_effect>(c, depth, tile);
						continue;
					}
					const int32_t s = draw(c, depth, stage_draw);
					virtual_at(c, depth, tile.addr, Tile::set_unknown_34_slot, {u32(s + 1)});
					if (s >= 3) continue;
					direct_at<tile::start_effect>(c, depth, tile, smoke_effect, x, y, effect_random_start, effect_unread);
					if (seen(x, y)) map_message(c, depth, x, y, globals::str_vlc_active);
				} else if (stage < erupting) {
					if (tile.effect() == 0)
						direct_at<tile::start_effect>(c, depth, tile, smoke_effect, x, y, effect_random_start, effect_unread);
					virtual_at(c, depth, tile.addr, Tile::set_unknown_34_slot, {u32(stage + 1)});
				} else {
					const uint32_t lava = globals::lava;
					method_at(c, depth, civ3_lava_resize, lava, {lava_tiles, fill});
					for (uint32_t i = 0; i < lava_tiles; ++i) {
						if (method_at(c, depth, civ3_lava_size, lava) <= i) method_at(c, depth, civ3_lava_out_of_range, lava);
						Field<int32_t>(c.mem, Field<uint32_t>(c.mem, lava + 4) + 8 * i + 4) = -1;
						Field<int32_t>(c.mem, method_at(c, depth, civ3_lava_at, lava, {i})) = -1;
					}
					if (seen(x, y)) map_message(c, depth, x, y, globals::str_vlc_erupts);
					virtual_at(c, depth, tile.addr, Tile::set_unknown_34_slot, {0});
					direct_at<tile::start_effect>(c, depth, tile, lava_effect, x, y, effect_random_start, effect_unread);
					uint32_t flows = 0;
					for (int32_t k = 1; k < neighbours && flows < 8 * lava_tiles; ++k) {
						direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
						const auto [nx, ny] = wrapped(x, y, dx, dy);
						if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
						int32_t chance = lava_chance;
						for (int32_t j = 1; j < neighbours; ++j) {
							direct_at<map::neighbor_offset>(c, depth, j, gaddr<int32_t>(dx2), gaddr<int32_t>(dy2));
							const auto [ax, ay] = wrapped(nx, ny, dx2, dy2);
							if (!direct_at<map::in_bounds>(c, depth, map, ax, ay)) continue;
							const uint32_t begin = Field<uint32_t>(c.mem, lava + 4), end = Field<uint32_t>(c.mem, lava + 8);
							bool beside = false;
							for (uint32_t e = begin, n = 0; begin && n < (end - begin) >> 3; ++n, e += 8)
								if (ax == Field<int32_t>(c.mem, e) && ay == Field<int32_t>(c.mem, e + 4)) {
									beside = true;
									break;
								}
							if (beside) {
								chance = lava_beside_lava;
								break;
							}
						}
						if (draw(c, depth, lava_draw) >= chance) continue;
						Field<int32_t>(c.mem, Field<uint32_t>(c.mem, lava + 4) + flows) = nx;
						Field<int32_t>(c.mem, Field<uint32_t>(c.mem, lava + 4) + flows + 4) = ny;
						direct_at<volcano_lava>(c, depth, nx, ny);
						flows += 8;
					}
					direct_at<volcano_lava>(c, depth, x, y);
				}
			}
		}
		if (years > 1 || years < 0) {
			method_at(c, depth, civ3_dataio_assign, last.addr, {now.addr});
			for (uint32_t b = 0x1c; b < sizeof(Date::Layout); b += 4)
				Field<uint32_t>(c.mem, last.addr + b) = Field<uint32_t>(c.mem, now.addr + b);
			// The text is empty: the 63 bytes after its terminator are the
			// stack's. So is the last error that the assign copies, which the
			// constructor leaves and nothing reads (dataio.h).
			dead_stack_copied(c, last.addr + 0x1d, offsetof(Date::Layout, unit) - 0x1d);
			dead_stack_copied(c, last.io().last_error().addr, 4);
			// The block's pointers are the temporary's, into this frame. The
			// date's write and read set its block before they use it (date_write,
			// date_read), and its record's copy only tests it for null
			// (date_copy_record).
			frame_pointer_left(c, last.io().block_begin().addr);
			frame_pointer_left(c, last.io().block_end().addr);
		}
		method_at(c, depth, civ3_dataio_destruct, now.addr);
	}
	int32_t pollution = 0;
	each_city(c, [&](const City& city) { pollution = plus(pollution, direct_at<cities::total_pollution>(c, depth, city)); });
	pollution = plus(pollution, times(game.nuclear_events(), game.nuclear_events()));
	const int32_t tiles = map.tile_count();
	game.warming_level() = pollution > tiles >> 1 ? 3 : pollution > tiles >> 2 ? 2 : pollution > 0 ? 1 : 0;
	const int32_t times_left = plus(pollution / 10, 1);
	for (int32_t n = times_left; n > 0; --n) {
		// The draws' limits are the dword of the tile count and the word
		// after it, as the original reads them.
		const auto all_tiles = [&] { return u32(Field<int32_t>(c.mem, map.addr + uint32_t{offsetof(Map::Layout, tile_count)})); };
		if (draw(c, depth, all_tiles()) >= pollution) continue;
		int32_t x, y;
		place_of(c, map, draw(c, depth, all_tiles()), x, y, "world_climate");
		x = static_cast<int32_t>(u32(x) & 0xFFFF);
		y = static_cast<int32_t>(u32(y) & 0xFFFF);
		if (static_cast<uint8_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::is_water_slot))) continue;
		const int32_t to = static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::terrain_rule_74_slot));
		if (to == -1) continue;
		const int32_t from = static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::terrain_type_slot));
		if (to >= terrain_count) continue;
		direct_at<map::change_tile_terrain>(c, depth, map, to, x, y);
		if (static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::terrain_type_slot)) != to) continue;
		virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::clear_flags_slot, {0, warming_flags, none, none});
		uint32_t sees = tile_at(c, depth, x, y).visible()[0];
		sees = sees | tile_at(c, depth, x, y).visible()[1];
		sees = sees | tile_at(c, depth, x, y).visible()[2];
		sees = tile_at(c, depth, x, y).visible_by_recon() | sees;
		if (!(sees & bit(Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * player_size)))) continue;
		const auto name = [&](int32_t terrain) {
			// Below the text's parameters' two -1s, which the original pushes first.
			return method_at(c, depth + 8, civ3_terrain_name, Field<uint32_t>(c.mem, globals::scenario_terrains) + u32(terrain) * terrain_size);
		};
		text_param(c, depth, 0, name(from));
		if (to < told_as_change) {
			text_param(c, depth, 1, name(to));
			map_message(c, depth, x, y, globals::str_global_warming);
		} else {
			map_message(c, depth, x, y, globals::str_global_warming_forest_jungle);
		}
	}
}

} // namespace civ3::world

namespace civ3::map {

// The resource at (x, y) runs out: off its tile and the map's count, a
// colony there removed, told where `tell`. A strategic one comes back
// elsewhere: in a shuffled order of the tiles, the first in the territory
// of a player in the game drawn at random that is in a city's area where
// the map's site check allows it, else the first of that territory, else
// the first tile of all that map_resource_site_ok allows; the person of
// that territory is told where it knows the GOOD's tech. The shuffle is a
// block from operator new, which the original never checks.
void resource_runs_out(rc::Cpu& c, Map map, int32_t x, int32_t y, bool tell) {
	constexpr uint32_t depth = 0x24;
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, uint32_t{map.tile_count()} * 4);
	const uint32_t order = block.addr;
	const auto here = [&] { return Tile{c.mem, virtual_at(c, depth, map.addr, Map::tile_xy_slot, {u32(x), u32(y)})}; };
	const int32_t g = static_cast<int32_t>(virtual_at(c, depth, here().addr, Tile::get_resource_slot));
	if (g == -1) {
		direct_at<crt::operator_delete>(c, depth, block);
		return;
	}
	virtual_at(c, depth, here().addr, Tile::set_resource_slot, {none});
	const auto count = [&](int32_t k) {
		const int32_t n = static_cast<int32_t>(method_at(c, depth, civ3_map_resource_count, map.addr, {u32(g)}));
		method_at(c, depth, civ3_map_set_resource_count, map.addr, {u32(g), u32(plus(n, k))});
	};
	count(-1);
	if (direct_at<tile::has_colony>(c, depth, here())) {
		const int32_t id = static_cast<int16_t>(virtual_at(c, depth, here().addr, Tile::get_building_slot));
		if (const uint32_t colony = IdList(c, globals::colony_list).object(id))
			method_at(c, depth, civ3_colony_remove, colony, {1});
	}
	if (tell) {
		call_at(c, depth, civ3_text_param_string, {0, good(c, g).name().addr, none, none});
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {u32(x), u32(y), globals::str_good_disappeared, 1});
	}
	if (good(c, g).type() == good_strategic) {
		const auto slots = [&] { return int32_t{map.tile_count()}; };
		for (int32_t i = 0; i < slots(); ++i) Field<int32_t>(c.mem, order + 4 * u32(i)) = i;
		for (int32_t i = 0; i < slots(); ++i) {
			const int32_t j = plus(draw(c, depth, u32(slots() - i)), i);
			if (j == i) continue;
			Field<int32_t> a{c.mem, order + 4 * u32(i)}, b{c.mem, order + 4 * u32(j)};
			const int32_t v = a;
			a = int32_t{b};
			b = v;
		}
		int32_t drawn;
		do drawn = draw(c, depth, 32);
		while (!(the_game(c).player_bits() & bit(Field<int32_t>(c.mem, globals::players_id + u32(drawn) * player_size))));
		bool found = false;
		const auto tell_found = [&](int32_t owner, int32_t tx, int32_t ty) {
			if (owner != screen_player(c)) return;
			if (!direct_at<players::has_tech>(c, depth, Player{c.mem, player_at(owner)}, good(c, g).required_tech())) return;
			call_at(c, depth, civ3_text_param_string, {0, good(c, g).name().addr, none, none});
			method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
			          {u32(tx), u32(ty), globals::str_good_appeared, 1});
		};
		const auto put = [&](int32_t tx, int32_t ty) {
			virtual_at(c, depth, Tile{c.mem, virtual_at(c, depth, map.addr, Map::tile_xy_slot, {u32(tx), u32(ty)})}.addr,
			           Tile::set_resource_slot, {u32(g)});
			count(1);
		};
		for (int32_t pass = 0; pass < 2; ++pass)
			for (int32_t k = 0; k < slots() && !found; ++k) {
				int32_t tx, ty;
				const int32_t t = static_cast<uint16_t>(Field<int32_t>(c.mem, order + 4 * u32(k)).get());
				place_of(c, map, t, tx, ty, "map_resource_runs_out");
				const Tile at{c.mem, virtual_at(c, depth, map.addr, Map::tile_xy_slot, {u32(tx), u32(ty)})};
				if (static_cast<int32_t>(virtual_at(c, depth, at.addr, Tile::get_territory_slot) & 0xFF) != drawn) continue;
				if (pass == 0 && static_cast<uint16_t>(tile_inline(c, tx, ty).city_area().get()) == 0xFFFF) continue;
				const int32_t sx = static_cast<int32_t>(u32(tx) & 0xFFFF), sy = static_cast<int32_t>(u32(ty) & 0xFFFF);
				if (!static_cast<uint8_t>(virtual_at(c, depth, map.addr, map_slot_resource_site, {u32(sx), u32(sy), u32(g), 1})))
					continue;
				put(tx, ty);
				found = true;
				tell_found(drawn, sx, sy);
			}
		for (int32_t k = 0; k < slots() && !found; ++k) {
			int32_t tx, ty;
			const int32_t t = static_cast<uint16_t>(Field<int32_t>(c.mem, order + 4 * u32(k)).get());
			place_of(c, map, t, tx, ty, "map_resource_runs_out");
			const int32_t sx = static_cast<int32_t>(u32(tx) & 0xFFFF), sy = static_cast<int32_t>(u32(ty) & 0xFFFF);
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_map_resource_site_ok, globals::map, {u32(sx), u32(sy), u32(g), 1})))
				continue;
			put(tx, ty);
			found = true;
			const Tile at{c.mem, virtual_at(c, depth, map.addr, Map::tile_xy_slot, {u32(tx), u32(ty)})};
			tell_found(static_cast<int32_t>(virtual_at(c, depth, at.addr, Tile::get_territory_slot) & 0xFF), sx, sy);
		}
	}
	method_at(c, depth, civ3_trade_net_recompute_resources, globals::trade_net, {0});
	direct_at<crt::operator_delete>(c, depth, block);
}

} // namespace civ3::map

namespace civ3::players {

// The barbarians' new camp: up to a sixteenth of the tiles drawn at
// random, the first that is neither on the first nor the last row, that
// map_camp_site_ok allows, with no unit on it or the 24 around, and that
// has a nearest city on its landmass; the tribe the first not in use of
// that city's owner's culture group from one drawn, and two of the RULE's
// basic barbarians there. The neighbours' offsets are locals 0xc and 8
// below the entry esp.
void place_barbarian_camp(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0x30;
	const gaddr<int32_t> dx(c.esp - 0xc), dy(c.esp - 8);
	if (p.id() != 0) return;
	const Map map = the_map(c);
	if ((map.tile_count() & 0xFFF0) == 0) return;
	for (int32_t tries = 0; tries < int32_t{map.tile_count()} >> 4; ++tries) {
		int32_t x, y;
		place_of(c, map, draw(c, depth, u32(Field<int32_t>(c.mem, map.addr + uint32_t{offsetof(Map::Layout, tile_count)}))),
		         x, y, "player_place_barbarian_camp");
		x = static_cast<int32_t>(u32(x) & 0xFFFF);
		y = static_cast<int32_t>(u32(y) & 0xFFFF);
		if (y == 0 || y >= map.height() - 1) continue;
		if (!direct_at<map::camp_site_ok>(c, depth, map, x, y)) continue;
		bool clear = true;
		for (uint32_t k = 0; k < camp_tiles_around; ++k) {
			direct_at<map::neighbor_offset>(c, depth, static_cast<int32_t>(k), dx, dy);
			int32_t nx = plus(Field<int32_t>(c.mem, dx.addr), x), ny = plus(Field<int32_t>(c.mem, dy.addr), y);
			const uint32_t wrap = map.wrap_flags();
			if (wrap & Map::wraps_x) nx = nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? minus(nx, map.width()) : nx;
			if (wrap & Map::wraps_y) ny = ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? minus(ny, map.height()) : ny;
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
			if (direct_at<map::combat_occupier_at>(c, depth, nx, ny, -1, true) > 0) clear = false;
		}
		if (!clear) continue;
		const int32_t landmass = static_cast<int16_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::get_landmass_slot));
		const City city{c.mem, call_at(c, depth, civ3_find_nearest_city, {u32(x), u32(y), none, u32(landmass), none, none, 0})};
		if (!city) continue;
		virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_flags_slot, {0, camp_overlay, none, none});
		const int32_t owner = city.owner();
		const int32_t from = draw(c, depth, tribes_per_group);
		const int32_t race = Field<int32_t>(c.mem, globals::players_race + u32(owner) * player_size);
		const int32_t base = times(Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(race)].culture_group(),
		                           int32_t{tribes_per_group});
		int32_t tribe = no_tribe;
		for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
			const int32_t t = plus((k + from) % int32_t{tribes_per_group}, base);
			if (!Field<uint8_t>(c.mem, globals::game + tribes_used + u32(t))) {
				tribe = t == -1 ? no_tribe : t;
				break;
			}
		}
		virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_barbarian_tribe_slot, {u32(tribe)});
		Field<uint8_t>(c.mem, globals::game + tribes_used + u32(tribe)) = 1;
		for (int32_t n = 0; n < camp_units; ++n) {
			const uint32_t u = method_at(c, depth, civ3_player_spawn_unit, p.addr,
			                             {u32(Field<int32_t>(c.mem, globals::scenario_basic_barbarian)), u32(x), u32(y),
			                              u32(tribe), none, 0, 0, none});
			if (u) Field<int32_t>(c.mem, u + uint32_t{offsetof(Unit::Layout, experience)}) = 0;
		}
		return;
	}
}

} // namespace civ3::players

CIV3_ADAPTER(world_plague, civ3::world::plague);
CIV3_ADAPTER(world_resource_upkeep, civ3::world::resource_upkeep);
CIV3_ADAPTER(world_climate, civ3::world::climate);
CIV3_ADAPTER(volcano_lava, civ3::world::volcano_lava);
CIV3_ADAPTER(city_catch_plague, civ3::cities::catch_plague);
CIV3_ADAPTER(player_place_barbarian_camp, civ3::players::place_barbarian_camp);
CIV3_ADAPTER(city_plague_turn, civ3::cities::plague_turn);
CIV3_ADAPTER(city_plague_end, civ3::cities::plague_end);
CIV3_ADAPTER(map_resource_runs_out, civ3::map::resource_runs_out);
