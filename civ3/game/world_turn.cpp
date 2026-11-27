// The world's turn: the plague and each
// city's turn of it, and the resources that run out every fifth turn, which
// perform_interturn runs after the players' production phases.
//
// The calls keep the original depths below any locals whose addresses are passed.

#include "civ3/engine/unit_art.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/native/city.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/game/native/tile_effects.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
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
#include "civ3/ui/game_popup.h"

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
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
struct LavaFlowLayout {
	int32_t x;
	int32_t y;
};
static_assert(sizeof(LavaFlowLayout) == 8);

struct LavaFlow : civ3::View<LavaFlow, LavaFlowLayout> {
	using View::View;
	CIV3_FIELDS(x, y)
};

struct LavaFlowsLayout {
	uint8_t allocator;
	uint8_t padding[3];
	civ3::gaddr<LavaFlow> first;
	civ3::gaddr<LavaFlow> last;
	civ3::gaddr<LavaFlow> end;
};
// Original LavaFlowsLayout.first = offsetof(civ3::biq::IntVectorLayout, first).
// Original LavaFlowsLayout.last = offsetof(civ3::biq::IntVectorLayout, last).
// Original LavaFlowsLayout size = sizeof(civ3::biq::IntVectorLayout).
struct LavaFlows : civ3::View<LavaFlows, LavaFlowsLayout> {
	using View::View;
	CIV3_FIELDS(first, last)

	// The same MSVC vector layout is used by the original's pair specializations.
	civ3::biq::IntVector vector() const { return as<civ3::biq::IntVector>(); }
};

CIV3_GLOBAL(lava_flows, lava, LavaFlows);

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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
int32_t remainder(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a % b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
int32_t draw(uint32_t limit) {
	return civ3::random::draw(civ3::the_game().random(), limit) & 0xFFFF;
}
// A year, as the plague counts them: 0 is 1.
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }
civ3::biq::Resource good(int32_t g) {
	return civ3::the_scenario().resources()[u32(g)];
}
civ3::biq::UnitType type_of(int32_t t) {
	return civ3::the_scenario().unit_types()[u32(t)];
}

template <class F> void each_city(F f) {
	for (int32_t i = 0; i <= civ3::the_city_list().last(); ++i)
		if (const City city = civ3::find_city(civ3::the_city_list(), i)) f(city);
}

// The tile at a place, as the original inlines tile_at's index.
uint32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
}
Tile tile_at(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, static_cast<int32_t>(tile_index(map, x, y)));
}
// The same, as the original inlines map::tile too: the dummy tile off the
// array.
Tile tile_inline(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const uint32_t index = tile_index(map, x, y);
	if (!map.tiles().get() || index >= map.tile_count()) return civ3::dummy_tile();
	return *map.tiles()[index];
}
// A map index's place, as the original inlines the map's index_to_xy.
void place_of(const Map& map, int32_t t, int32_t& x, int32_t& y, const char* fn) {
	const int32_t half = map.width() >> 1;
	y = quotient(t, half, fn);
	x = (y & 1) + remainder(t, half, fn) * 2;
}

void text_param(uint32_t i, civ3::gaddr<const char> text) {
	civ3::engine::text_param_string(i, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void map_message(int32_t x, int32_t y, civ3::gaddr<const char> key) {
	civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, 1);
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
void plague_turn(City city) {
	civ3::storage_t<int32_t> stack_storage{};
	const units::Stack stack{civ3::local_view<int32_t>(stack_storage).ptr()};
	const biq::GameSetup setup = the_scenario().game_setup();
	const int32_t n = city.population().size() < most_size ? city.population().size().get() : most_size;
	const int32_t owner = city.owner();
	const int32_t capital = civ3::player(u32(owner)).capital();
	bool connected = false;
	if (capital != -1) {
		const City cap{id_list::object(the_city_list(), capital).as<City>()};
		connected = trade_net::connected(civ3::the_trade_net(), city, cap, owner);
	}
	const int32_t k = connected ? times(n, 10) : times(n, 5);
	const int32_t v = city.tile_yields()[2];
	int32_t chance = plus(plus(v, k), times(v, 4));
	if (cities::size_level(city) <= 0 &&
	    civ3::cities::bombard_defence(city) > 0)
		chance = plus(chance, times(n, 4));
	const int32_t r = draw(catch_draw);
	const int32_t power = setup.plague_strength();
	chance = plus(times(power, chance) / 100, chance / 2);
	if (players::has_tech(civ3::player(u32(owner)), plague_tech)) chance /= 8;
	const CityCtpg plague = city.ctpg();
	if (!plague.infected()) {
		if (r < chance) catch_plague(city);
	}
	if (plague.infected()) {
		const int32_t x = city.x(), y = city.y();
		const auto deadly = [&] {
			const int32_t losses = plague.losses() < most_losses ? plague.losses().get() : most_losses;
			return plus(power, times(losses, 5));
		};
		if (map::in_bounds(the_map(), x, y)) {
			const IdList units = the_unit_list();
			for (int32_t slot = stack.first(tile_at(x, y)); slot != -1; slot = stack.after()) {
				if (draw(unit_draw) >= deadly()) continue;
				const Unit u{units.object(slot).as<Unit>()};
				if (!u || type_of(u.type()).unit_class() != biq::UnitType::land || units::has_ability(u, biq::UnitType::king))
					continue;
				if (u.owner() == screen_player()) {
					text_param(0, u.name().bytes()[0] ? u.name().ptr() : type_of(u.type()).name().ptr());
					text_param(1, setup.plague_name().ptr());
					map_message(x, y, ::source_literals::str_plague_kill.ptr());
				}
				units::despawn(u, 0, false, false, false, false, false, false);
				plague.losses() = plague.losses() + 1;
			}
		}
		const int32_t r2 = draw(citizen_draw);
		if (city.population().size() > 1 && r2 < deadly()) {
			remove_population(city, 1, -1, false);
			if (int32_t{city.owner()} == screen_player()) {
				text_param(0, city.name().ptr());
				text_param(1, setup.plague_name().ptr());
				map_message(city.x(), city.y(), ::source_literals::str_summary_plague.ptr());
			}
		}
	}
	if (zoom_to_city()) {
		civ3::ui::city_form_show(civ3::the_city_form(), city, 0);
		zoom_to_city() = 0;
	}
	if (plague.infected()) {
		if (city.animation_id() != 0) {
			civ3::engine::unit_animation_release(the_unit_art(), city.animation());
			city.animation_id() = 0;
		}
		const Tile t = tile_at(city.x(), city.y());
		const int32_t screen_id = civ3::player(u32(screen_player())).id();
		if (t.explored() & bit(screen_id))
			animation_setup(city, plague_animation, animation_random_start, animation_unread);
	} else if (city.animation_id() == plague_animation) {
		civ3::engine::unit_animation_release(the_unit_art(), city.animation());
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
void catch_plague(City city) {
	const CityCtpg plague = city.ctpg();
	const biq::GameSetup setup = the_scenario().game_setup();
	if (!plague.infected()) {
		const int32_t turn = the_game().turn();
		civ3::storage_t<Date> d_storage{};
		const Date d = civ3::local_view<Date>(d_storage);
		civ3::engine::dataio_construct(d.io());
		d.io().vtable() = CIV3_VTABLE(date_vtable);
		civ3::date::construct(d);
		date::set_turn(d, turn);
		plague.year() = d.year() == 0 ? 1 : d.year().get();
		civ3::engine::dataio_destruct(d.io());
	}
	plague.infected() = 1;
	plague.losses() = plague.losses() + 1;
	if (city.population().size() > 1) remove_population(city, 1, -1, false);
	const int32_t owner = city.owner();
	if (owner != screen_player()) return;
	Field<uint32_t> flags = civ3::player(u32(owner)).flags();
	if (flags & Player::plague_popup_shown) {
		text_param(0, city.name().ptr());
		text_param(1, setup.plague_name().ptr());
		map_message(city.x(), city.y(), ::source_literals::str_summary_plague.ptr());
		return;
	}
	if (multiplayer()) {
		flags |= Player::plague_popup_shown;
		return;
	}
	text_param(0, city.name().ptr());
	const Player p = civ3::player(u32(owner));
	const int32_t gender = static_cast<int32_t>(players::leader_gender(p));
	// Below the text's parameters' two -1s, which the original pushes first.
	text_param(1, biq::government::leader_title(biq::government::leader_title_receiver().ptr(), p.government(), gender));
	text_param(2, setup.plague_name().ptr());
	civ3::temp_str().bytes()[0] = 0;
	civ3::bytes_of(temp_str()).strcpy(::source_literals::str_verbose_plague.get());
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(popup);
	popup.popup().set_script_text(script_path().ptr(), temp_str().ptr(), -1, 0, 0, 0);
	if (ui::popup_show(popup.popup(), 0, 0) != 0) zoom_to_city() = 1;
	flags |= Player::plague_popup_shown;
	using ui::Inline;
	constexpr ui::GamePopupInlines inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};
	ui::destruct_game_popup<inlines>(popup);
}

// The plague's end in a city: its infection and losses cleared, and its
// animation of the plague released.
void plague_end(City city) {
	const CityCtpg plague = city.ctpg();
	plague.infected() = 0;
	plague.losses() = 0;
	if (city.animation_id() == plague_animation) {
		civ3::engine::unit_animation_release(the_unit_art(), city.animation());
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
void plague() {
	const biq::GameSetup setup = the_scenario().game_setup();
	if (multiplayer() || !setup.permit_plagues()) return;
	const Plague p = the_game().plague();
	if (p.occurrences() >= setup.plague_max_occurrences()) return;
	civ3::storage_t<Date> now_storage{};
	const Date now = civ3::local_view<Date>(now_storage);
	const int32_t turn = the_game().turn();
	civ3::engine::dataio_construct(now.io());
	now.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(now);
	date::set_turn(now, turn);
	const auto spread = [&] {
		const int32_t s =
			times(setup.plague_variation(), setup.plague_grace_period()) / 100;
		const int32_t d = draw(start_draw);
		return minus(times(s, d) / 100, s / 2);
	};
	if (setup.unknown_1b90() == -1) {
		setup.unknown_1b90() = draw(u32(setup.plague_variation()));
		const int32_t start = plus(setup.plague_earliest_start(), spread());
		if (start > year_of(now.year())) setup.plague_earliest_start() = start;
	}
	const int32_t last = year_of(p.checked().year());
	date::set_turn(p.checked(), the_game().turn());
	const int32_t year = year_of(now.year()), start = setup.plague_earliest_start();
	const auto turns = [&] { each_city([&](const City& city) { cities::plague_turn(city); }); };
	if (year < start) {
		// Not yet.
	} else if (year == start || last < start) {
		date::set_turn(p.start(), the_game().turn());
		turns();
	} else if (plus(year_of(p.start().year()), setup.plague_duration()) > year) {
		turns();
	} else {
		each_city([&](const City& city) { cities::plague_end(city); });
		p.occurrences() = p.occurrences() + 1;
		if (p.occurrences() < setup.plague_max_occurrences()) {
			const int32_t grace = setup.plague_grace_period();
			setup.plague_earliest_start() = plus(plus(spread(), year_of(now.year())), grace);
		}
	}
	civ3::engine::dataio_destruct(now.io());
}

// Every fifth turn, a luxury or strategic resource on a tile that its owner
// (a colony's, else the territory's) works [guess: the 0x6e words] and
// whose tech it knows runs out at a draw of 1 in the GOOD's chance.
void resource_upkeep() {
	if (remainder(the_game().turn(), upkeep_turns, "world_resource_upkeep") != 0) return;
	platform::process::debug_output(civ3::host_text(::source_literals::str_resource_upkeep.ptr()));
	const Map map = the_map();
	for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
		int32_t x, y;
		place_of(map, t, x, y, "world_resource_upkeep");
		const int32_t g = static_cast<int32_t>(tile_at(x, y).get_resource());
		if (g == -1) continue;
		const biq::Resource r = good(g);
		if (r.type() != good_luxury && r.type() != good_strategic) continue;
		int32_t owner;
		if (tile::has_colony(tile_at(x, y))) {
			owner = static_cast<int32_t>(tile_at(x, y).building_owner());
			if (owner == -1) continue;
		} else {
			owner = static_cast<int32_t>(static_cast<uint32_t>(tile_at(x, y).get_territory()) & 0xFF);
			if (owner == 0) continue;
		}
		if (!players::has_tech(civ3::player(u32(owner)), r.required_tech())) continue;
		if (static_cast<uint16_t>(tile_at(x, y).connected_city()[u32(owner)].get()) == 0xFFFF) continue;
		const int32_t chance = good(g).disappearance_probability();
		if (chance == 0 || draw(u32(chance)) != 0) continue;
		map::resource_runs_out(map, static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), owner == screen_player());
	}
}

// Lava over (x, y): its roads, railroads, mines, irrigation, fortress,
// barricade and airbase, outpost and radar tower gone, pollution on land,
// a city on it razed and the units on it lost, each told to the screen
// player where it is theirs or they see the city, the units once.
void volcano_lava(int32_t x, int32_t y) {
	civ3::storage_t<uint8_t> told_storage = static_cast<uint8_t>(y);
	civ3::storage_t<int32_t> next_storage{};
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const Map map = the_map();
	const auto tile = [&] { return tile_at(x, y); };
	const auto clear = [&](uint32_t bits) { tile().clear_flags(static_cast<int32_t>(Tile::overlays), bits, x, y); };
	if (tile().has_railroad(0)) clear(Tile::railroad);
	if (tile().get_overlays(0) & (Tile::road | Tile::railroad | Tile::mine | Tile::irrigation))
		clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation);
	if (tile().has_airfield(0)) {
		const int16_t id = static_cast<int16_t>(tile().get_building());
		if (const MapBuilding b = airbases().at_address<MapBuilding>(airbases().object(id)))
			buildings::remove_airbase(b, true);
	}
	if (tile().has_outpost(0)) map::remove_outpost(map, x, y);
	if (tile().has_radar(0)) map::remove_radar_tower(map, x, y);
	clear(Tile::road | Tile::railroad | Tile::mine | Tile::irrigation | Tile::fortress | Tile::barricade | Tile::airfield |
	      Tile::radar | Tile::outpost);
	if (static_cast<uint8_t>(tile().is_water())) return;
	tile().set_flags(static_cast<int32_t>(Tile::overlays), Tile::pollution, x, y);
	if (const City city = map::city_at(x, y)) {
		const int32_t id = civ3::player(u32(screen_player())).id();
		if (tile().explored() & bit(id)) {
			text_param(0, city.name().ptr());
			map_message(x, y, ::source_literals::str_vlc_kills_city.ptr());
		}
		cities::raze(city, int32_t{city.owner()}, false);
	}
	// Whether the screen player was told of a unit lost, a byte the original
	// keeps in the `y` argument's slot, which its caller's frame holds.
	civ3::Local<uint8_t> told = civ3::local_view<uint8_t>(told_storage);
	told = 0;
	if (!(x >= 0 && x < map.width() && y >= 0 && y < map.height())) return;
	// The units on it, by tile_units_get, then the walk inlined.
	const TileUnits list = the_tile_units();
	const IdList units = the_unit_list();
	const int32_t first = static_cast<int32_t>(tile().get_unit());
	for (int32_t id = tile_units::get(list, first, next.ptr()); id != -1;) {
		if (const Unit u = find_unit(units, id)) {
			if (!told && u.owner() == screen_player()) {
				map_message(x, y, ::source_literals::str_vlc_kills_unit.ptr());
				told = 1;
			}
			units::despawn(u, 0, false, false, false, false, false, true);
		}
		const int32_t slot = next.get();
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			const civ3::TileUnitSlot s = list.slots()[u32(slot)];
			next.set(s.next());
			id = s.unit();
		} else {
			next.set(-1);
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
void climate() {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> dy2_storage{};
	civ3::storage_t<int32_t> dx2_storage{};
	const Local<int32_t> dx2 = civ3::local_view<int32_t>(dx2_storage), dy2 = civ3::local_view<int32_t>(dy2_storage);
	civ3::storage_t<LavaFlow> fill_storage{};
	const LavaFlow fill = civ3::local_view<LavaFlow>(fill_storage);
	const Game game = the_game();
	const Map map = the_map();
	if (!multiplayer()) {
		civ3::storage_t<Date> now_storage{};
		const Date now = civ3::local_view<Date>(now_storage);
		const int32_t turn = game.turn();
		civ3::engine::dataio_construct(now.io());
		now.io().vtable() = CIV3_VTABLE(date_vtable);
		civ3::date::construct(now);
		date::set_turn(now, turn);
		const Date last = game.date();
		if (last.unit() != now.unit()) civ3::date::construct(last);
		int32_t years = minus(year_of(now.year()), year_of(last.year()));
		if (years > 1) {
			if (years > most_years) years = most_years;
			const auto wrapped = [&](int32_t x, int32_t y, Local<int32_t> ox, Local<int32_t> oy) {
				const int32_t nx = map::wrap_x(map, plus(ox, x));
				const int32_t ny = map::wrap_y(map, plus(oy, y));
				return std::pair{nx, ny};
			};
			const auto seen = [&](int32_t x, int32_t y) {
				const int32_t id = civ3::player(u32(screen_player())).id();
				return (tile_at(x, y).explored() & bit(id)) != 0;
			};
			for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
				int32_t x, y;
				place_of(map, t, x, y, "world_climate");
				x = static_cast<int32_t>(u32(x) & 0xFFFF);
				y = static_cast<int32_t>(u32(y) & 0xFFFF);
				const Tile tile = tile_at(x, y);
				if (static_cast<int32_t>(tile.terrain_type()) != volcano) continue;
				const int32_t stage = static_cast<int32_t>(tile.get_unknown_34());
				if (stage <= 0 || stage > erupting) {
					const int32_t r = draw(u32(civ3::the_scenario().game_setup().eruption_period()));
					if (r >= years) {
						tile.set_unknown_34(0);
						tile::stop_effect(tile);
						continue;
					}
					const int32_t s = draw(stage_draw);
					tile.set_unknown_34(s + 1);
					if (s >= 3) continue;
					tile::start_effect(tile, smoke_effect, x, y, effect_random_start, effect_unread);
					if (seen(x, y)) map_message(x, y, ::source_literals::str_vlc_active.ptr());
				} else if (stage < erupting) {
					if (tile.effect() == 0)
						tile::start_effect(tile, smoke_effect, x, y, effect_random_start, effect_unread);
					tile.set_unknown_34(stage + 1);
				} else {
					const LavaFlows lava = lava_flows();
					int_vector::lava_resize(lava.vector(), lava_tiles, fill.ptr());
					for (uint32_t i = 0; i < lava_tiles; ++i) {
						if (int_vector::lava_size(lava.vector()) <= i)
							game::lava_out_of_range(lava.ptr());
						lava.first()[i].y() = -1;
						const LavaFlow flow(game::lava_at(lava.vector(), i).as<LavaFlow>());
						flow.x() = -1;
					}
					if (seen(x, y)) map_message(x, y, ::source_literals::str_vlc_erupts.ptr());
					tile.set_unknown_34(0);
					tile::start_effect(tile, lava_effect, x, y, effect_random_start, effect_unread);
					uint32_t flows = 0;
					for (int32_t k = 1; k < neighbours && flows < lava_tiles; ++k) {
						map::neighbor_offset(k, dx.ptr(), dy.ptr());
						const auto [nx, ny] = wrapped(x, y, dx, dy);
						if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
						int32_t chance = lava_chance;
						for (int32_t j = 1; j < neighbours; ++j) {
							map::neighbor_offset(j, dx2.ptr(), dy2.ptr());
							const auto [ax, ay] = wrapped(nx, ny, dx2, dy2);
							if (!map::in_bounds(map, ax, ay)) continue;
							const gaddr<LavaFlow> begin = lava.first().get(), end = lava.last().get();
							bool beside = false;
							for (uint32_t n = 0; begin && n < static_cast<uint32_t>(end.elements_since(begin)); ++n) {
								const LavaFlow flow = lava.first()[n];
								if (ax == flow.x() && ay == flow.y()) {
									beside = true;
									break;
								}
							}
							if (beside) {
								chance = lava_beside_lava;
								break;
							}
						}
						if (draw(lava_draw) >= chance) continue;
						const LavaFlow flow = lava.first()[flows];
						flow.x() = nx;
						flow.y() = ny;
						volcano_lava(nx, ny);
						++flows;
					}
					volcano_lava(x, y);
				}
			}
		}
		if (years > 1 || years < 0) {
			engine::dataio_assign(last.io(), now.io());
			civ3::bytes_of(last.text()).copy(civ3::bytes_of(now.text()), last.text().count);
			last.unit() = now.unit();
			last.month() = now.month();
			last.week() = now.week();
			last.year() = now.year();
			last.unknown_6c() = now.unknown_6c();
		}
		civ3::engine::dataio_destruct(now.io());
	}
	int32_t pollution = 0;
	each_city([&](const City& city) { pollution = plus(pollution, cities::total_pollution(city)); });
	pollution = plus(pollution, times(game.nuclear_events(), game.nuclear_events()));
	const int32_t tiles = map.tile_count();
	game.warming_level() = pollution > tiles >> 1 ? 3 : pollution > tiles >> 2 ? 2 : pollution > 0 ? 1 : 0;
	const int32_t times_left = plus(pollution / 10, 1);
	for (int32_t n = times_left; n > 0; --n) {
		// The draws' limits are the dword of the tile count and the word
		// after it, as the original reads them.
		const auto all_tiles = [&] { return u32(map.tile_count()); };
		if (draw(all_tiles()) >= pollution) continue;
		int32_t x, y;
		place_of(map, draw(all_tiles()), x, y, "world_climate");
		x = static_cast<int32_t>(u32(x) & 0xFFFF);
		y = static_cast<int32_t>(u32(y) & 0xFFFF);
		if (static_cast<uint8_t>(tile_at(x, y).is_water())) continue;
		const int32_t to = static_cast<int32_t>(tile_at(x, y).terrain_rule_74());
		if (to == -1) continue;
		const int32_t from = static_cast<int32_t>(tile_at(x, y).terrain_type());
		if (to >= terrain_count) continue;
		map::change_tile_terrain(map, to, x, y);
		if (static_cast<int32_t>(tile_at(x, y).terrain_type()) != to) continue;
		tile_at(x, y).clear_flags(0, warming_flags, static_cast<int32_t>(none), static_cast<int32_t>(none));
		uint32_t sees = tile_at(x, y).visible()[0];
		sees = sees | tile_at(x, y).visible()[1];
		sees = sees | tile_at(x, y).visible()[2];
		sees = tile_at(x, y).visible_by_recon() | sees;
		if (!(sees & bit(civ3::player(u32(screen_player())).id()))) continue;
		const auto name = [&](int32_t terrain) {
			// Below the text's parameters' two -1s, which the original pushes first.
			return civ3::biq::terrain::name(the_scenario().terrains()[u32(terrain)]);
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

namespace civ3::map {

// The resource at (x, y) runs out: off its tile and the map's count, a
// colony there removed, told where `tell`. A strategic one comes back
// elsewhere: in a shuffled order of the tiles, the first in the territory
// of a player in the game drawn at random that is in a city's area where
// the map's site check allows it, else the first of that territory, else
// the first tile of all that map_resource_site_ok allows; the person of
// that territory is told where it knows the GOOD's tech. The shuffle is a
// block from operator new, which the original never checks.
void resource_runs_out(Map map, int32_t x, int32_t y, bool tell) {
	const gaddr<void> block = crt::operator_new(uint32_t{map.tile_count()} * 4);
	const Bytes order(block);
	const auto here = [&] { return map.tile_xy(x, y); };
	const int32_t g = static_cast<int32_t>(here().get_resource());
	if (g == -1) {
		crt::operator_delete(block);
		return;
	}
	here().set_resource(static_cast<int32_t>(none));
	const auto count = [&](int32_t k) {
		const int32_t n = civ3::map::resource_count(map, g);
		civ3::map::set_resource_count(map, g, plus(n, k));
	};
	count(-1);
	if (tile::has_colony(here())) {
		const int32_t id = static_cast<int16_t>(here().get_building());
		if (const MapBuilding colony = colonies().at_address<MapBuilding>(colonies().object(id)))
			civ3::buildings::remove_colony(colony, true);
	}
	if (tell) {
		civ3::engine::text_param_string(0, good(g).name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, ::source_literals::str_good_disappeared.ptr(), 1);
	}
	if (good(g).type() == good_strategic) {
		const auto slots = [&] { return int32_t{map.tile_count()}; };
		for (int32_t i = 0; i < slots(); ++i) order.at<int32_t>(u32(i) * sizeof(int32_t)).set(i);
		for (int32_t i = 0; i < slots(); ++i) {
			const int32_t j = plus(draw(u32(slots() - i)), i);
			if (j == i) continue;
			const Local<int32_t> a = order.at<int32_t>(u32(i) * sizeof(int32_t));
			const Local<int32_t> b = order.at<int32_t>(u32(j) * sizeof(int32_t));
			const int32_t v = a;
			a.set(b);
			b.set(v);
		}
		int32_t drawn;
		do drawn = draw(32);
		while (!(the_game().player_bits() & bit(civ3::player(u32(drawn)).id())));
		bool found = false;
		const auto tell_found = [&](int32_t owner, int32_t tx, int32_t ty) {
			if (owner != screen_player()) return;
			if (!players::has_tech(civ3::player(u32(owner)), good(g).required_tech())) return;
			civ3::engine::text_param_string(0, good(g).name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), tx, ty, ::source_literals::str_good_appeared.ptr(), 1);
		};
		const auto put = [&](int32_t tx, int32_t ty) {
			map.tile_xy(tx, ty).set_resource(g);
			count(1);
		};
		for (int32_t pass = 0; pass < 2; ++pass)
			for (int32_t k = 0; k < slots() && !found; ++k) {
				int32_t tx, ty;
				const int32_t t = static_cast<uint16_t>(order.at<int32_t>(u32(k) * sizeof(int32_t)).get());
				place_of(map, t, tx, ty, "map_resource_runs_out");
				const Tile at = map.tile_xy(tx, ty);
				if (static_cast<int32_t>(static_cast<uint32_t>(at.get_territory()) & 0xFF) != drawn) continue;
				if (pass == 0 && static_cast<uint16_t>(tile_inline(tx, ty).city_area().get()) == 0xFFFF) continue;
				const int32_t sx = static_cast<int32_t>(u32(tx) & 0xFFFF), sy = static_cast<int32_t>(u32(ty) & 0xFFFF);
				if (!map.resource_site_ok(sx, sy, g, 1))
					continue;
				put(tx, ty);
				found = true;
				tell_found(drawn, sx, sy);
			}
		for (int32_t k = 0; k < slots() && !found; ++k) {
			int32_t tx, ty;
			const int32_t t = static_cast<uint16_t>(order.at<int32_t>(u32(k) * sizeof(int32_t)).get());
			place_of(map, t, tx, ty, "map_resource_runs_out");
			const int32_t sx = static_cast<int32_t>(u32(tx) & 0xFFFF), sy = static_cast<int32_t>(u32(ty) & 0xFFFF);
			if (!civ3::map::resource_site_ok(the_map(), sx, sy, g, 1))
				continue;
			put(tx, ty);
			found = true;
			const Tile at = map.tile_xy(tx, ty);
			tell_found(static_cast<int32_t>(static_cast<uint32_t>(at.get_territory()) & 0xFF), sx, sy);
		}
	}
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	crt::operator_delete(block);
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
void place_barbarian_camp(Player p) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	if (p.id() != 0) return;
	const Map map = the_map();
	if ((map.tile_count() & 0xFFF0) == 0) return;
	for (int32_t tries = 0; tries < int32_t{map.tile_count()} >> 4; ++tries) {
		int32_t x, y;
		place_of(map, draw(u32(map.tile_count())), x, y, "player_place_barbarian_camp");
		x = static_cast<int32_t>(u32(x) & 0xFFFF);
		y = static_cast<int32_t>(u32(y) & 0xFFFF);
		if (y == 0 || y >= map.height() - 1) continue;
		if (!map::camp_site_ok(map, x, y)) continue;
		bool clear = true;
		for (uint32_t k = 0; k < camp_tiles_around; ++k) {
			map::neighbor_offset(static_cast<int32_t>(k), dx.ptr(), dy.ptr());
			int32_t nx = plus(dx, x), ny = plus(dy, y);
			const uint32_t wrap = map.wrap_flags();
			if (wrap & Map::wraps_x) nx = nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? minus(nx, map.width()) : nx;
			if (wrap & Map::wraps_y) ny = ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? minus(ny, map.height()) : ny;
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
			if (map::combat_occupier_at(nx, ny, -1, true) > 0) clear = false;
		}
		if (!clear) continue;
		const int32_t landmass = static_cast<int16_t>(tile_at(x, y).get_landmass());
		const City city = civ3::map::nearest_city(x, y, static_cast<int32_t>(none), landmass, static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City(0));
		if (!city) continue;
		tile_at(x, y).set_flags(0, camp_overlay, static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t owner = city.owner();
		const int32_t from = draw(tribes_per_group);
		const int32_t race = civ3::player(u32(owner)).race();
		const int32_t base = times(civ3::the_scenario().civilizations()[u32(race)].culture_group(),
		                           int32_t{tribes_per_group});
		int32_t tribe = no_tribe;
		for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
			const int32_t t = plus((k + from) % int32_t{tribes_per_group}, base);
			if (!the_game().barbarian_tribes_in_use()[u32(t)]) {
				tribe = t == -1 ? no_tribe : t;
				break;
			}
		}
		tile_at(x, y).set_barbarian_tribe(static_cast<int16_t>(tribe));
		the_game().barbarian_tribes_in_use()[u32(tribe)] = 1;
		for (int32_t n = 0; n < camp_units; ++n) {
			const Unit u = civ3::players::spawn_unit(p, civ3::the_scenario().rules().basic_barbarian(), x, y, tribe, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (u) u.experience() = 0;
		}
		return;
	}
}

} // namespace civ3::players

