// The world's turn: the plague and each
// city's turn of it, and the resources that run out every fifth turn, which
// perform_interturn runs after the players' production phases.
//
// The calls keep the original depths below any locals whose addresses are passed.

#include "civ3/engine/unit_art.h"
#include "civ3/engine/state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/dataio.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/city.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/interface.h"
#include "platform/process.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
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
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_global_warming, "GLOBALWARMING");
CIV3_STRING(str_global_warming_forest_jungle, "GLOBALWARMING_FOREST_JUNGLE");
CIV3_STRING(str_good_appeared, "GOODAPPEARED");
CIV3_STRING(str_good_disappeared, "GOODDISAPPEARED");
CIV3_STRING(str_plague_kill, "PLAGUE_KILL");
CIV3_STRING(str_resource_upkeep, "performing resource upkeep...\n");
CIV3_STRING(str_summary_plague, "SUMMARY_PLAGUE");
CIV3_STRING(str_verbose_plague, "VERBOSE_PLAGUE");
CIV3_STRING(str_vlc_active, "VLC_ACTIVE");
CIV3_STRING(str_vlc_erupts, "VLC_ERUPTS");
CIV3_STRING(str_vlc_kills_city, "VLC_KILLS_CITY");
CIV3_STRING(str_vlc_kills_unit, "VLC_KILLS_UNIT");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using LavaFlow = civ3::TilePlace;

constexpr uint32_t none = 0xFFFFFFFFu;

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
// A barbarian camp: the tries (a sixteenth of the tiles, none below 16),
// the tiles around it that must hold no unit, its overlay, the tribes of
// a culture group, the game's bytes of the tribes in use (Game+0x70), the
// tribe of none, and the units it starts with.
constexpr uint32_t camp_tiles_around = 0x19, camp_overlay = 0x80, tribes_per_group = 15;
constexpr int32_t no_tribe = 0x4b, camp_units = 2;

int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
	return rules_state.game.random.draw(limit) & 0xFFFF;
}
// A year, as the plague counts them: 0 is 1.
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }

template <class F> void each_city(civ3::GameState& rules_state, F f) {
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i)
		if (City* city = civ3::find_city(&rules_state.city_list, i)) f(city);
}

// The tile at a place, as the original inlines tile_at's index.
// The same, as the original inlines map::tile too: the dummy tile off the
// array.
Tile* tile_inline(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const uint32_t index = static_cast<uint32_t>(map->tile_index(x, y));
	if (!map->tiles || index >= map->tile_count) return &rules_state.dummy_tile;
	return map->tiles[static_cast<int32_t>(index)];
}
// A map index's place, as the original inlines the map's index_to_xy.
void place_of(Map* map, int32_t t, int32_t& x, int32_t& y, const char* fn) {
	const int32_t half = map->width >> 1;
	y = civ3::checked_div(t, half, fn);
	x = (y & 1) + civ3::checked_rem(t, half, fn) * 2;
}

void text_param(uint32_t i, const char* text) {
	civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void map_message(int32_t x, int32_t y, const char* key) {
	civ3::game::the_interface().map_message(x, y, key, 1);
}

} // namespace

// The plague's turn in a city (`depth` 0xc, and 0x10 where a register more
// is saved; the original's frame is 0x14 there): its catching it at the
// chance's draw; then where it has it,
// each unit on its tile at a draw of 0x800 below the strength and five of
// each of its losses (at most 20) dies, a land unit only and not of the
// immune ability [guess], and a
// citizen at a draw of 0x6e8 below the same; the city screen that the
// plague asked for, and its animation. The stack walk's next slot is a
// local 4 below the entry esp.
void civ3::City::plague_turn(civ3::GameState& rules_state) {
	City* city = this;
	int32_t stack_storage{};
	const units::Stack stack{&stack_storage};
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	const int32_t n = city->population.size < most_size ? city->population.size : most_size;
	const int32_t owner = city->owner;
	const int32_t capital = civ3::player(rules_state, owner)->capital;
	bool connected = false;
	if (capital != -1) {
		City* cap{static_cast<City*>(id_list::object(&rules_state.city_list, capital))};
		connected = rules_state.trade_net.connected(city, cap, owner);
	}
	const int32_t k = connected ? n * 10 : n * 5;
	const int32_t v = city->tile_yields[2];
	int32_t chance = v + k + v * 4;
	if (city->size_level(rules_state) <= 0 &&
	    city->bombard_defence(rules_state) > 0)
		chance = chance + n * 4;
	const int32_t r = draw(rules_state, catch_draw);
	const int32_t power = setup->plague_strength;
	chance = (power * chance) / 100 + chance / 2;
	if (civ3::player(rules_state, owner)->has_tech(rules_state, plague_tech)) chance /= 8;
	CityCtpg* plague = &city->ctpg;
	if (!plague->infected) {
		if (r < chance) city->catch_plague(rules_state);
	}
	if (plague->infected) {
		const int32_t x = city->x, y = city->y;
		const auto deadly = [&] {
			const int32_t losses = plague->losses < most_losses ? plague->losses : most_losses;
			return power + losses * 5;
		};
		if (rules_state.scenario.map.in_bounds(x, y)) {
			IdList* units = &rules_state.unit_list;
			for (int32_t slot = stack.first(rules_state, civ3::map::tile_at(rules_state, x, y)); slot != -1; slot = stack.after(rules_state)) {
				if (draw(rules_state, unit_draw) >= deadly()) continue;
				Unit* u{static_cast<Unit*>(units->object(slot))};
				if (!u || civ3::scenario::unit_type(rules_state, u->type)->unit_class != biq::UnitType::land || u->has_ability(rules_state, biq::UnitType::king))
					continue;
				if (u->owner == civ3::game::the_interface().screen_player()) {
					text_param(0, u->name[0] ? u->name.ptr() : civ3::scenario::unit_type(rules_state, u->type)->name.ptr());
					text_param(1, setup->plague_name.ptr());
					map_message(x, y, ::source_literals::str_plague_kill.ptr());
				}
				u->despawn(rules_state, 0, false, false, false, false, false, false);
				plague->losses = plague->losses + 1;
			}
		}
		const int32_t r2 = draw(rules_state, citizen_draw);
		if (city->population.size > 1 && r2 < deadly()) {
			city->remove_population(rules_state, 1, -1, false);
			if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
				text_param(0, city->name.ptr());
				text_param(1, setup->plague_name.ptr());
				map_message(city->x, city->y, ::source_literals::str_summary_plague.ptr());
			}
		}
	}
	if (rules_state.zoom_to_city) {
		civ3::game::the_interface().open_city(city, 0);
		rules_state.zoom_to_city = 0;
	}
	if (plague->infected) {
		if (city->animation_id != 0) {
			the_unit_art().release_animation(&city->animation);
			city->animation_id = 0;
		}
		Tile* t = civ3::map::tile_at(rules_state, city->x, city->y);
		const int32_t screen_id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
		if (t->explored & civ3::bit(screen_id))
			city->animation_setup(plague_animation, animation_random_start, animation_unread);
	} else if (city->animation_id == plague_animation) {
		the_unit_art().release_animation(&city->animation);
		city->animation_id = 0;
	}
}

// The plague caught: a city free of it takes the year of a new date of the
// turn (1 for the year 0) and becomes infected, its losses one more, and a
// citizen lost where it has more than one; the screen player's city told:
// by a summary where the player has seen the plague's popup, else (not in
// a network game) by the popup VERBOSE_PLAGUE, after which the player has.
// The date and the popup are the original's locals, 0x2730 and 0x26c0
// below the entry esp.
void civ3::City::catch_plague(civ3::GameState& rules_state) {
	City* city = this;
	CityCtpg* plague = &city->ctpg;
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	if (!plague->infected) {
		const int32_t turn = rules_state.game.turn;
		Date d_storage(rules_state);
		Date* d = &d_storage;
		d->set_turn(rules_state, turn);
		plague->year = d->year == 0 ? 1 : d->year;
	}
	plague->infected = 1;
	plague->losses = plague->losses + 1;
	if (city->population.size > 1) city->remove_population(rules_state, 1, -1, false);
	const int32_t owner = city->owner;
	if (owner != civ3::game::the_interface().screen_player()) return;
	uint32_t& flags = civ3::player(rules_state, owner)->flags;
	if (flags & Player::plague_popup_shown) {
		text_param(0, city->name.ptr());
		text_param(1, setup->plague_name.ptr());
		map_message(city->x, city->y, ::source_literals::str_summary_plague.ptr());
		return;
	}
	if (civ3::net::is_multiplayer()) {
		flags |= Player::plague_popup_shown;
		return;
	}
	text_param(0, city->name.ptr());
	Player* p = civ3::player(rules_state, owner);
	const int32_t gender = static_cast<int32_t>(p->leader_gender(rules_state));
	// Below the text's parameters' two -1s, which the original pushes first.
	text_param(1, biq::government::leader_title(rules_state, &rules_state.leader_titles, p->government, gender));
	text_param(2, setup->plague_name.ptr());
	civ3::temp_str()[0] = 0;
	temp_str().assign(::source_literals::str_verbose_plague.get());
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	popup.text(temp_str().ptr(), -1, nullptr, 0);
	if (popup.show() != 0) rules_state.zoom_to_city = 1;
	flags |= Player::plague_popup_shown;
	popup.end(civ3::game::PopupEnd::destruct);
}

// The plague's end in a city: its infection and losses cleared, and its
// animation of the plague released.
void civ3::City::plague_end() {
	City* city = this;
	CityCtpg* plague = &city->ctpg;
	plague->infected = 0;
	plague->losses = 0;
	if (city->animation_id == plague_animation) {
		the_unit_art().release_animation(&city->animation);
		city->animation_id = 0;
	}
}

namespace civ3::world {

// The plague, outside a network game where the scenario permits it and
// fewer than its most have come and gone. Its start is drawn once around
// the earliest, by the variation × the grace period [sic] in hundredths;
// it comes in the year of it, or later where the last turn's year was
// before it (a turn of several years), for its duration, each city having
// its turn of it; then its end in each, and the next start drawn as much
// around the grace period after this year. The years are its dates' (0 is
// 1). Its date of now is a local below the entry esp.
void plague(civ3::GameState& rules_state) {
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	if (civ3::net::is_multiplayer() || !setup->permit_plagues) return;
	Plague* p = &rules_state.game.plague;
	if (p->occurrences >= setup->plague_max_occurrences) return;
	Date now_storage(rules_state);
	Date* now = &now_storage;
	const int32_t turn = rules_state.game.turn;
	now->set_turn(rules_state, turn);
	const auto spread = [&] {
		const int32_t s =
			(setup->plague_variation * setup->plague_grace_period) / 100;
		const int32_t d = draw(rules_state, start_draw);
		return (s * d) / 100 - s / 2;
	};
	if (setup->unknown_1b90 == -1) {
		setup->unknown_1b90 = draw(rules_state, static_cast<uint32_t>(setup->plague_variation));
		const int32_t start = setup->plague_earliest_start + spread();
		if (start > year_of(now->year)) setup->plague_earliest_start = start;
	}
	const int32_t last = year_of(p->checked.year);
	p->checked.set_turn(rules_state, rules_state.game.turn);
	const int32_t year = year_of(now->year), start = setup->plague_earliest_start;
	const auto turns = [&] { each_city(rules_state, [&](City* city) { city->plague_turn(rules_state); }); };
	if (year < start) {
		// Not yet.
	} else if (year == start || last < start) {
		p->start.set_turn(rules_state, rules_state.game.turn);
		turns();
	} else if (year_of(p->start.year) + setup->plague_duration > year) {
		turns();
	} else {
		each_city(rules_state, [&](City* city) { city->plague_end(); });
		p->occurrences = p->occurrences + 1;
		if (p->occurrences < setup->plague_max_occurrences) {
			const int32_t grace = setup->plague_grace_period;
			setup->plague_earliest_start = spread() + year_of(now->year) + grace;
		}
	}
}

// Every fifth turn, a luxury or strategic resource on a tile that its owner
// (a colony's, else the territory's) works [guess: the 0x6e words] and
// whose tech it knows runs out at a draw of 1 in the GOOD's chance.
void resource_upkeep(civ3::GameState& rules_state) {
	if (civ3::checked_rem(rules_state.game.turn, upkeep_turns, "world_resource_upkeep") != 0) return;
	platform::process::debug_output(civ3::host_text(::source_literals::str_resource_upkeep.ptr()));
	Map* map = &rules_state.scenario.map;
	for (int32_t t = 0; t < int32_t{map->tile_count}; ++t) {
		int32_t x, y;
		place_of(map, t, x, y, "world_resource_upkeep");
		const int32_t g = static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->get_resource());
		if (g == -1) continue;
		biq::Resource* r = civ3::scenario::resource(rules_state, g);
		if (r->type != good_luxury && r->type != good_strategic) continue;
		int32_t owner;
		if (civ3::map::tile_at(rules_state, x, y)->has_colony()) {
			owner = static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->building_owner(rules_state));
			if (owner == -1) continue;
		} else {
			owner = static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(rules_state, x, y)->get_territory()) & 0xFF);
			if (owner == 0) continue;
		}
		if (!civ3::player(rules_state, owner)->has_tech(rules_state, r->required_tech)) continue;
		if (static_cast<uint16_t>(civ3::map::tile_at(rules_state, x, y)->connected_city[owner]) == 0xFFFF) continue;
		const int32_t chance = civ3::scenario::resource(rules_state, g)->disappearance_probability;
		if (chance == 0 || draw(rules_state, static_cast<uint32_t>(chance)) != 0) continue;
		map->resource_runs_out(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF), owner == civ3::game::the_interface().screen_player());
	}
}

// Lava over (x, y): its roads, railroads, mines, irrigation, fortress,
// barricade and airbase, outpost and radar tower gone, pollution on land,
// a city on it razed and the units on it lost, each told to the screen
// player where it is theirs or they see the city, the units once.
void volcano_lava(civ3::GameState& rules_state, int32_t x, int32_t y) {
	uint8_t told_storage = static_cast<uint8_t>(y);
	int32_t next{};
	Map* map = &rules_state.scenario.map;
	const auto tile = [&] { return civ3::map::tile_at(rules_state, x, y); };
	const auto clear = [&](uint32_t bits) { tile()->clear_flags(rules_state, static_cast<int32_t>(Tile::overlays), bits, x, y); };
	if (tile()->has_railroad(rules_state, 0)) clear(Tile::railroad);
	if (tile()->get_overlays(0) & (Tile::road | Tile::railroad | Tile::mine | Tile::irrigation))
		clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation);
	if (tile()->has_airfield(0)) {
		const int16_t id = static_cast<int16_t>(tile()->get_building());
		if (MapBuilding* b = static_cast<MapBuilding*>(rules_state.airbase_list.object(id)))
			b->remove_airbase(rules_state, true);
	}
	if (tile()->has_outpost(0)) map->remove_outpost(rules_state, x, y);
	if (tile()->has_radar(0)) map->remove_radar_tower(rules_state, x, y);
	clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation | Tile::fortress | Tile::barricade | Tile::airfield |
	      Tile::radar | Tile::outpost);
	if (static_cast<uint8_t>(tile()->is_water())) return;
	tile()->set_flags(rules_state, static_cast<int32_t>(Tile::overlays), Tile::pollution, x, y);
	if (City* city = map::city_at(rules_state, x, y)) {
		const int32_t id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
		if (tile()->explored & civ3::bit(id)) {
			text_param(0, city->name.ptr());
			map_message(x, y, ::source_literals::str_vlc_kills_city.ptr());
		}
		city->raze(rules_state, int32_t{city->owner}, false);
	}
	// Whether the screen player was told of a unit lost, a byte the original
	// keeps in the `y` argument's slot, which its caller's frame holds.
	uint8_t& told = told_storage;
	told = 0;
	if (!(x >= 0 && x < map->width && y >= 0 && y < map->height)) return;
	// The units on it, by tile_units_get, then the walk inlined.
	TileUnits* list = &rules_state.tile_units;
	IdList* units = &rules_state.unit_list;
	const int32_t first = static_cast<int32_t>(tile()->get_unit());
	for (int32_t id = list->get(first, &next); id != -1;) {
		if (Unit* u = find_unit(units, id)) {
			if (!told && u->owner == civ3::game::the_interface().screen_player()) {
				map_message(x, y, ::source_literals::str_vlc_kills_unit.ptr());
				told = 1;
			}
			u->despawn(rules_state, 0, false, false, false, false, false, true);
		}
		const int32_t slot = next;
		if (list->slots && slot >= 0 && slot <= list->last) {
			civ3::TileUnitSlot* s = &list->slots[slot];
			next = s->next;
			id = s->unit;
		} else {
			next = -1;
			id = list->no_unit;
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
void climate(civ3::GameState& rules_state) {

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	int32_t dy2_storage{};
	int32_t dx2_storage{};
	int32_t& dx2 = dx2_storage, &dy2 = dy2_storage;
	LavaFlow fill_storage{};
	LavaFlow* fill = &fill_storage;
	Game* game = &rules_state.game;
	Map* map = &rules_state.scenario.map;
	if (!civ3::net::is_multiplayer()) {
		Date now_storage(rules_state);
		Date* now = &now_storage;
		const int32_t turn = game->turn;
		now->set_turn(rules_state, turn);
		Date* last = &game->date;
		if (last->unit != now->unit) last->reset_to_start(rules_state);
		int32_t years = year_of(now->year) - year_of(last->year);
		if (years > 1) {
			if (years > most_years) years = most_years;
			const auto wrapped = [&](int32_t x, int32_t y, int32_t& ox, int32_t& oy) {
				const int32_t nx = map->wrap_x(ox + x);
				const int32_t ny = map->wrap_y(oy + y);
				return std::pair{nx, ny};
			};
			const auto seen = [&](int32_t x, int32_t y) {
				const int32_t id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
				return (civ3::map::tile_at(rules_state, x, y)->explored & civ3::bit(id)) != 0;
			};
			for (int32_t t = 0; t < int32_t{map->tile_count}; ++t) {
				int32_t x, y;
				place_of(map, t, x, y, "world_climate");
				x = static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF);
				y = static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF);
				Tile* tile = civ3::map::tile_at(rules_state, x, y);
				if (static_cast<int32_t>(tile->terrain_type()) != volcano) continue;
				const int32_t stage = static_cast<int32_t>(tile->get_unknown_34());
				if (stage <= 0 || stage > erupting) {
					const int32_t r = draw(rules_state, static_cast<uint32_t>(rules_state.scenario.game_setup.eruption_period));
					if (r >= years) {
						tile->set_unknown_34(0);
						tile->stop_effect();
						continue;
					}
					const int32_t s = draw(rules_state, stage_draw);
					tile->set_unknown_34(s + 1);
					if (s >= 3) continue;
					tile->start_effect(rules_state, smoke_effect, x, y, effect_random_start, effect_unread);
					if (seen(x, y)) map_message(x, y, ::source_literals::str_vlc_active.ptr());
				} else if (stage < erupting) {
					if (tile->effect == 0)
						tile->start_effect(rules_state, smoke_effect, x, y, effect_random_start, effect_unread);
					tile->set_unknown_34(stage + 1);
				} else {
					std::vector<LavaFlow>& lava = rules_state.lava;
					lava.resize(lava_tiles, *fill);
					// Each flow cleared through the vector's checked subscript,
					// its y then its x.
					for (uint32_t i = 0; i < lava_tiles; ++i) {
						if (lava.size() <= i) game::lava_out_of_range(&lava);
						lava[i].y = -1;
						if (lava.size() <= i) game::lava_out_of_range(&lava);
						lava[i].x = -1;
					}
					if (seen(x, y)) map_message(x, y, ::source_literals::str_vlc_erupts.ptr());
					tile->set_unknown_34(0);
					tile->start_effect(rules_state, lava_effect, x, y, effect_random_start, effect_unread);
					uint32_t flows = 0;
					for (int32_t k = 1; k < neighbours && flows < lava_tiles; ++k) {
						map::neighbor_offset(k, &dx, &dy);
						const auto [nx, ny] = wrapped(x, y, dx, dy);
						if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
						int32_t chance = lava_chance;
						for (int32_t j = 1; j < neighbours; ++j) {
							map::neighbor_offset(j, &dx2, &dy2);
							const auto [ax, ay] = wrapped(nx, ny, dx2, dy2);
							if (!map->in_bounds(ax, ay)) continue;
							bool beside = false;
							for (const LavaFlow& flow : lava) {
								if (ax == flow.x && ay == flow.y) {
									beside = true;
									break;
								}
							}
							if (beside) {
								chance = lava_beside_lava;
								break;
							}
						}
						if (draw(rules_state, lava_draw) >= chance) continue;
						lava[flows] = {nx, ny};
						volcano_lava(rules_state, nx, ny);
						++flows;
					}
					volcano_lava(rules_state, x, y);
				}
			}
		}
		if (years > 1 || years < 0) {
			last->DataIO::assign(now);
			last->text = now->text;
			last->unit = now->unit;
			last->month = now->month;
			last->week = now->week;
			last->year = now->year;
			last->unknown_6c = now->unknown_6c;
		}
	}
	int32_t pollution = 0;
	each_city(rules_state, [&](City* city) { pollution = pollution + city->total_pollution(rules_state); });
	pollution = pollution + game->nuclear_events * game->nuclear_events;
	const int32_t tiles = map->tile_count;
	game->warming_level = pollution > tiles >> 1 ? 3 : pollution > tiles >> 2 ? 2 : pollution > 0 ? 1 : 0;
	const int32_t times_left = pollution / 10 + 1;
	for (int32_t n = times_left; n > 0; --n) {
		// The draws' limits are the dword of the tile count and the word
		// after it, as the original reads them.
		const auto all_tiles = [&] { return static_cast<uint32_t>(map->tile_count); };
		if (draw(rules_state, all_tiles()) >= pollution) continue;
		int32_t x, y;
		place_of(map, draw(rules_state, all_tiles()), x, y, "world_climate");
		x = static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF);
		y = static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF);
		if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water())) continue;
		const int32_t to = static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->terrain_rule_74(rules_state));
		if (to == -1) continue;
		const int32_t from = static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->terrain_type());
		if (to >= terrain_count) continue;
		map->change_tile_terrain(rules_state, to, x, y);
		if (static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->terrain_type()) != to) continue;
		civ3::map::tile_at(rules_state, x, y)->clear_flags(rules_state, 0, warming_flags, static_cast<int32_t>(none), static_cast<int32_t>(none));
		uint32_t sees = civ3::map::tile_at(rules_state, x, y)->visible[0];
		sees = sees | civ3::map::tile_at(rules_state, x, y)->visible[1];
		sees = sees | civ3::map::tile_at(rules_state, x, y)->visible[2];
		sees = civ3::map::tile_at(rules_state, x, y)->visible_by_recon | sees;
		if (!(sees & civ3::bit(civ3::player(rules_state, civ3::game::the_interface().screen_player())->id))) continue;
		const auto name = [&](int32_t terrain) {
			// Below the text's parameters' two -1s, which the original pushes first.
			return rules_state.scenario.terrains[terrain].get_name();
		};
		text_param(0, name(from));
		if (to < told_as_change) {
			text_param(1, name(to));
			map_message(x, y, ::source_literals::str_global_warming.ptr());
		} else {
			map_message(x, y, ::source_literals::str_global_warming_forest_jungle.ptr());
		}
	}
}

} // namespace civ3::world

// The resource at (x, y) runs out: off its tile and the map's count, a
// colony there removed, told where `tell`. A strategic one comes back
// elsewhere: in a shuffled order of the tiles, the first in the territory
// of a player in the game drawn at random that is in a city's area where
// the map's site check allows it, else the first of that territory, else
// the first tile of all that map_resource_site_ok allows; the person of
// that territory is told where it knows the GOOD's tech. The shuffle is a
// block from operator new, which the original never checks.
void civ3::Map::resource_runs_out(civ3::GameState& rules_state, int32_t x, int32_t y, bool tell) {
	Map* map = this;
	int32_t* const block = static_cast<int32_t*>(crt::operator_new(uint32_t{map->tile_count} * 4));
	auto&& order = block;
	const auto here = [&] { return map->tile_xy(x, y); };
	const int32_t g = static_cast<int32_t>(here()->get_resource());
	if (g == -1) {
		crt::operator_delete(block);
		return;
	}
	here()->set_resource(rules_state, static_cast<int32_t>(none));
	const auto count = [&](int32_t k) {
		const int32_t n = map->resource_count(g);
		map->set_resource_count(g, n + k);
	};
	count(-1);
	if (here()->has_colony()) {
		const int32_t id = static_cast<int16_t>(here()->get_building());
		if (MapBuilding* colony = static_cast<MapBuilding*>(rules_state.colony_list.object(id)))
			colony->remove_colony(rules_state, true);
	}
	if (tell) {
		civ3::engine::text_param_string(0, civ3::scenario::resource(rules_state, g)->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::game::the_interface().map_message(x, y, ::source_literals::str_good_disappeared.ptr(), 1);
	}
	if (civ3::scenario::resource(rules_state, g)->type == good_strategic) {
		const auto slots = [&] { return int32_t{map->tile_count}; };
		for (int32_t i = 0; i < slots(); ++i) order[i] = i;
		for (int32_t i = 0; i < slots(); ++i) {
			const int32_t j = draw(rules_state, static_cast<uint32_t>(slots() - i)) + i;
			if (j == i) continue;
			const int32_t v = order[i];
			order[i] = order[j];
			order[j] = v;
		}
		int32_t drawn;
		do drawn = draw(rules_state, 32);
		while (!(rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, drawn)->id)));
		bool found = false;
		const auto tell_found = [&](int32_t owner, int32_t tx, int32_t ty) {
			if (owner != civ3::game::the_interface().screen_player()) return;
			if (!civ3::player(rules_state, owner)->has_tech(rules_state, civ3::scenario::resource(rules_state, g)->required_tech)) return;
			civ3::engine::text_param_string(0, civ3::scenario::resource(rules_state, g)->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
			civ3::game::the_interface().map_message(tx, ty, ::source_literals::str_good_appeared.ptr(), 1);
		};
		const auto put = [&](int32_t tx, int32_t ty) {
			map->tile_xy(tx, ty)->set_resource(rules_state, g);
			count(1);
		};
		for (int32_t pass = 0; pass < 2; ++pass)
			for (int32_t k = 0; k < slots() && !found; ++k) {
				int32_t tx, ty;
				const int32_t t = static_cast<uint16_t>(order[k]);
				place_of(map, t, tx, ty, "map_resource_runs_out");
				Tile* at = map->tile_xy(tx, ty);
				if (static_cast<int32_t>(static_cast<uint32_t>(at->get_territory()) & 0xFF) != drawn) continue;
				if (pass == 0 && static_cast<uint16_t>(tile_inline(rules_state, tx, ty)->city_area) == 0xFFFF) continue;
				const int32_t sx = static_cast<int32_t>(static_cast<uint32_t>(tx) & 0xFFFF), sy = static_cast<int32_t>(static_cast<uint32_t>(ty) & 0xFFFF);
				if (!map->resource_site_ok(rules_state, sx, sy, g, 1))
					continue;
				put(tx, ty);
				found = true;
				tell_found(drawn, sx, sy);
			}
		for (int32_t k = 0; k < slots() && !found; ++k) {
			int32_t tx, ty;
			const int32_t t = static_cast<uint16_t>(order[k]);
			place_of(map, t, tx, ty, "map_resource_runs_out");
			const int32_t sx = static_cast<int32_t>(static_cast<uint32_t>(tx) & 0xFFFF), sy = static_cast<int32_t>(static_cast<uint32_t>(ty) & 0xFFFF);
			if (!rules_state.scenario.map.resource_site_ok(rules_state, sx, sy, g, 1))
				continue;
			put(tx, ty);
			found = true;
			Tile* at = map->tile_xy(tx, ty);
			tell_found(static_cast<int32_t>(static_cast<uint32_t>(at->get_territory()) & 0xFF), sx, sy);
		}
	}
	rules_state.trade_net.recompute_resources(rules_state, false);
	crt::operator_delete(block);
}

// The barbarians' new camp: up to a sixteenth of the tiles drawn at
// random, the first that is neither on the first nor the last row, that
// map_camp_site_ok allows, with no unit on it or the 24 around, and that
// has a nearest city on its landmass; the tribe the first not in use of
// that city's owner's culture group from one drawn, and two of the RULE's
// basic barbarians there. The neighbours' offsets are locals 0xc and 8
// below the entry esp.
void civ3::Player::place_barbarian_camp(civ3::GameState& rules_state) {
	Player* p = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	if (p->id != 0) return;
	Map* map = &rules_state.scenario.map;
	if ((map->tile_count & 0xFFF0) == 0) return;
	for (int32_t tries = 0; tries < int32_t{map->tile_count} >> 4; ++tries) {
		int32_t x, y;
		place_of(map, draw(rules_state, static_cast<uint32_t>(map->tile_count)), x, y, "player_place_barbarian_camp");
		x = static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF);
		y = static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF);
		if (y == 0 || y >= map->height - 1) continue;
		if (!map->camp_site_ok(x, y)) continue;
		bool clear = true;
		for (uint32_t k = 0; k < camp_tiles_around; ++k) {
			map::neighbor_offset(static_cast<int32_t>(k), &dx, &dy);
			int32_t nx = dx + x, ny = dy + y;
			const uint32_t wrap = map->wrap_flags;
			if (wrap & Map::wraps_x) nx = nx < 0 ? nx + map->width : nx >= map->width ? nx - map->width : nx;
			if (wrap & Map::wraps_y) ny = ny < 0 ? ny + map->height : ny >= map->height ? ny - map->height : ny;
			if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
			if (map::combat_occupier_at(rules_state, nx, ny, -1, true) > 0) clear = false;
		}
		if (!clear) continue;
		const int32_t landmass = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_landmass());
		City* city = civ3::map::nearest_city(rules_state, x, y, static_cast<int32_t>(none), landmass, static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
		if (!city) continue;
		civ3::map::tile_at(rules_state, x, y)->set_flags(rules_state, 0, camp_overlay, static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t owner = city->owner;
		const int32_t from = draw(rules_state, tribes_per_group);
		const int32_t race = civ3::player(rules_state, owner)->race;
		const int32_t base = rules_state.scenario.civilizations[race].culture_group * int32_t{tribes_per_group};
		int32_t tribe = no_tribe;
		for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
			const int32_t t = (k + from) % int32_t{tribes_per_group} + base;
			if (!rules_state.game.barbarian_tribes_in_use[t]) {
				tribe = t == -1 ? no_tribe : t;
				break;
			}
		}
		civ3::map::tile_at(rules_state, x, y)->set_barbarian_tribe(static_cast<int16_t>(tribe));
		rules_state.game.barbarian_tribes_in_use[tribe] = 1;
		for (int32_t n = 0; n < camp_units; ++n) {
			Unit* u = p->spawn_unit(rules_state, rules_state.scenario.rules.basic_barbarian, x, y, tribe, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (u) u->experience = 0;
		}
		return;
	}
}

