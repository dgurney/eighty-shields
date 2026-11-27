// A new game's setup and the game's reset: the players' civilizations, the
// map generated or the scenario's, the start, and the setup's preferences
// saved; and the reset of the game's lists and counts at a game's end and a
// new one's start.
//
// The setup draws the random civilizations on the C runtime's rand, whose
// state is the game's, in the original's order.

#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/city.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/clamp.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/native/game_statics.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/tile.h"
#include "civ3/game/scenario_load.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/new_game.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/palace_view.h"

namespace {

using civ3::CustomLeader;
using civ3::CustomLeaderLayout;
using namespace civ3;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::NewGame;
using civ3::Scenario;
using civ3::WorldCharacteristics;
using civ3::by_value;
using civ3::gaddr;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

CIV3_GLOBAL(scenario_sections_loaded, scenario_map_sections_loaded, uint32_t);
CIV3_GLOBAL(grid_shown, map_grid_shown, int32_t);
CIV3_GLOBAL(new_game_palace_view, palace_view, PalaceView);

// The last byte of Game::barbarian_tribes_in_use is outside the original clear.
constexpr uint32_t cleared_game_bytes = 0x4b;
using SetupCivilizations = Array<Field<int32_t>, Player::count>;

// A list of objects emptied as the reset inlines it: its free list and last
// cleared, then where it has slots each one freed and its object, if any,
// handed to the deferred deletion.
void empty(Cpu& c, IdList list) {
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	if (!list.slots().get()) return;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const civ3::gaddr<civ3::IdItem> item = list.slots()[u32(i)].item()) civ3::direct<civ3::id_list::deferred_delete>(c, item);
		list.slots()[u32(i)].item() = 0;
	}
}

// The setup's frame: the places of the locals whose addresses it passes
// on, below the entry esp, and the depth of its calls below them: the
// players' civilizations by player (from player 1), the civilizations of a
// scenario's start locations (from player 0, -2 for any), the custom
// leader, the screen of the players' choices, an object of 0x6c860 bytes,
// and the screen player's civilization, which the screen gives.
constexpr uint32_t setup_depth = 0x6cc1c;


// The setup's modes: the players' choices taken as they are (a quick
// start), and a scenario's (whose map, where it has one, is the
// scenario's); the others ask them on the screen.
constexpr int32_t mode_new = 0, mode_automatic = 2, mode_scenario = 3;
// What the screen gives where the players' choices were made (else -1,
// cancelled).
constexpr int32_t screen_done = 1;
// A world size's limits: the map's width and height, even, from 16 to 362,
// its distance between civilizations from 1, and its civilizations from 1
// to 31.
constexpr uint32_t size_min = 0x10, size_max = 0x16a, players_max = 0x1f;
// Game::flags: the AI's random civilizations are left to the start, which
// gives them by the culture groups of their neighbours [likely: the
// "culturally linked start locations" rule].
constexpr uint32_t culturally_linked = 1u << 6;
// A player's civilization that the start locations give: any.
constexpr int32_t any_civilization = -2;
// The progress dialog's steps of a new game: the start's and the map's.
constexpr int32_t steps_generated = 5, steps_scenario = 0xe;

int32_t rand_(Cpu& c, uint32_t depth) { return static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)); }
bool seafaring_civ(Cpu& c, uint32_t depth, int32_t civ) {
	const biq::Civilization record = the_scenario(c).civilizations()[u32(civ)];
	return static_cast<uint8_t>(record.has_trait_at(c, depth, static_cast<int32_t>(civ3::biq::Civilization::seafaring))) != 0;
}
bool playable(Cpu& c, uint32_t depth, int32_t civ) {
	return static_cast<uint32_t>(civ3::direct_at<civ3::biq::game_setup::is_playable>(c, depth,
		the_scenario(c).game_setup(), civ)) != 0;
}
// A draw where the civilizations start: rand() of the count but the
// barbarians' (its low word), 0 for a word of 0; its low word.
int32_t draw_start(Cpu& c, uint32_t depth, int32_t civ_count) {
	const uint32_t of = u32(civ_count - 1) & 0xffff;
	return of == 0 ? 0 : (rand_(c, depth) % static_cast<int32_t>(of)) & 0xffff;
}
// The civilization `at` places after `start`, of all but the barbarians
// (RACE 0); the original's idiv.
int32_t civ_after(Cpu& c, int32_t start, int32_t at, int32_t civ_count) {
	const int32_t of = civ_count - 1;
	if (of == 0 || (of == -1 && plus(start, at) == INT32_MIN)) civ3::divide_error(c, "game_set_up");
	return plus(start, at) % of + 1;
}

} // namespace

namespace civ3::game {

// The screen player's civilization drawn where it is the random one (the
// count of civilizations): one playable that no player has, from a place
// drawn on rand; -1 where none is.
static int32_t draw_screen_civ(Cpu& c, uint32_t depth, SetupCivilizations civs) {
	const Scenario s = the_scenario(c);
	const int32_t start = draw_start(c, depth, s.civilization_count());
	bool free = false;
	int32_t civ = 0;
	for (int32_t j = 1; j < s.civilization_count(); ++j) {
		civ = civ_after(c, start, j, s.civilization_count());
		if (playable(c, depth, civ)) {
			free = true;
			for (int32_t k = 0; k < the_map(c).civ_count(); ++k) {
				free = civs[u32(k)] != civ;
				if (!free) break;
			}
		}
		if (free) break;
	}
	return free ? civ : -1;
}

int32_t set_up(Cpu& c, int32_t mode) {
	constexpr uint32_t depth = setup_depth;
	const Map map = the_map(c);
	const Scenario s = the_scenario(c);
	const NewGame ng = the_new_game(c);
	const Game g = the_game(c);

	civ3::storage_t<int32_t[Player::count]> civs_storage{};
	const SetupCivilizations civs = civ3::local_view<int32_t[Player::count]>(civs_storage);
	civ3::storage_t<CustomLeader> leader_storage{};
	const CustomLeader leader = civ3::local_view<CustomLeader>(leader_storage);
	const Bytes saved_leader = civ3::bytes_of(ng.leader_name());
	const auto civ_at = [&](int32_t k) { return civs[u32(k)]; };
	const bool generated = !(mode == mode_scenario && scenario_sections_loaded(c) != 0);
	for (uint32_t k = 0; k < Player::count; ++k) civs[k] = -1;
	civ3::bytes_of(leader).copy(saved_leader, sizeof(CustomLeaderLayout));
	civ3::direct_at<civ3::scenario::read_calendar>(c, depth);
	if (!civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && the_tutorial(c).on())
		ng.difficulty() = 0;
	if (generated) {
		const auto world_size = [&] () -> civ3::biq::WorldSize { return s.world_sizes()[u32(map.world().world_size())]; };
		const auto clamp = [&](int32_t v, uint32_t lo, uint32_t hi) {
			return civ3::direct_at<civ3::clamp_int>(c, depth, v, static_cast<int32_t>(lo),
				static_cast<int32_t>(hi));
		};
		map.width() = static_cast<int32_t>(u32(clamp(world_size().width(), size_min, size_max)) & ~1u);
		map.height() = static_cast<int32_t>(u32(clamp(world_size().height(), size_min, size_max)) & ~1u);
		map.civ_distance() = clamp(world_size().civ_distance(), 1, size_max);
		const int32_t players = s.leader_count() > 0 && s.first_human_player() > -1 ? s.leader_count().get()
		                                                                             : world_size().civ_count().get();
		map.civ_count() = clamp(players, 1, players_max);
	}
	civ3::direct_at<civ3::scenario::set_up_leaders>(c, depth, s);
	int32_t screen_civ = 0, count = 1;
	if (mode == mode_automatic) {
		g.flags() = ng.rules();
		g.difficulty() = ng.difficulty();
		const int32_t limit = ng.turn_limit();
		g.turn_limit() = limit < 1 ? 1 : limit > 1000 ? 1000 : limit;
		g.victory_point_limit() = ng.victory_point_limit();
		const int32_t conditions[] = {
			ng.cities_to_eliminate(), ng.one_city_culture(), ng.all_cities_culture(), ng.domination_terrain(),
			ng.domination_population(), ng.points_wonders(), ng.points_kills(), ng.points_advances(),
			ng.points_cities(), ng.points_locations(), ng.points_princess()
		};
		for (uint32_t k = 0; k < std::size(conditions); ++k) g.unknown_340()[k] = conditions[k];
		g.gold_for_capture() = ng.gold_for_capture();
		g.aggression() = ng.aggression();
		screen_civ = ng.factions()[0];
		if (screen_civ <= 0 || screen_civ > s.civilization_count()) screen_civ = 1;
		// Each other player's faction, or where it is none of the
		// civilizations the random one (the count), but none past the
		// seventh player where the game is not of the setup's kind 2.
		for (int32_t i = 1; i < map.civ_count(); ++i) {
			int32_t f = ng.factions()[u32(i)];
			if (f < 0 || f > s.civilization_count()) {
				const bool kind = static_cast<uint8_t>(civ3::direct_at<civ3::game::has_setup_kind>(c, depth,
					g, 2)) != 0;
				f = !kind && i >= 7 ? 0 : s.civilization_count().get();
			}
			civ_at(i - 1) = f;
			if (f != 0 && f != -1) ++count;
		}
		if (count >= map.civ_count()) count = map.civ_count();
		// A civilization that two players have, or one the screen player
		// has, becomes the random one for the others.
		for (int32_t i = 1; i < count; ++i) {
			const int32_t v = civ_at(i - 1);
			if (v <= 0 || v >= s.civilization_count()) continue;
			if (screen_civ == v) {
				civ_at(i - 1) = s.civilization_count().get();
				continue;
			}
			for (int32_t k = 1; k < count; ++k)
				if (k != i && civ_at(k - 1) == civ_at(i - 1)) civ_at(k - 1) = s.civilization_count().get();
		}
		if (screen_civ == s.civilization_count()) screen_civ = draw_screen_civ(c, depth, civs);
	} else {
		civ3::storage_t<PlayerSetup> screen_storage{};
		const PlayerSetup screen = civ3::local_view<PlayerSetup>(screen_storage);
		civ3::storage_t<int32_t> chosen_civilization_storage{};
		const Local<int32_t> chosen_civilization = civ3::local_view<int32_t>(chosen_civilization_storage);
		direct_at<ui::player_setup_screen_construct>(c, depth, screen);
		const bool cancelled =
			direct_at<ui::player_setup_screen_run>(c, depth, screen, chosen_civilization.ptr(), civs.ptr().as<int32_t>(),
			                                       leader.ptr().as<CustomLeaderLayout>(), uint8_t{mode == mode_new}) != screen_done;
		screen_civ = chosen_civilization;
		for (int32_t k = 0; k < map.civ_count(); ++k)
			if (civ_at(k) != 0 && civ_at(k) != -1) ++count;
		if (screen_civ == s.civilization_count()) screen_civ = draw_screen_civ(c, depth, civs);
		direct_at<ui::player_setup_screen_destruct>(c, depth, screen);
		if (cancelled) return 1;
	}
	map.civ_count() = count < 1 ? 1 : count > 31 ? 31 : count;
	s.game_setup().unknown_1a72() = mode == mode_scenario ? 1 : 0;
	saved_leader.copy(civ3::bytes_of(leader), sizeof(CustomLeaderLayout));
	// The seafaring civilizations, whose players start by the sea; the AI's
	// random ones drawn on rand, but where the start draws them: one not
	// playable, or one no player has.
	int32_t seafaring = seafaring_civ(c, depth, screen_civ) ? 1 : 0;
	for (int32_t k = 0; k < count; ++k) {
		if (!(g.flags() & culturally_linked) && civ_at(k) == s.civilization_count()) {
			const int32_t start = draw_start(c, depth, s.civilization_count());
			for (int32_t j = 0; j < s.civilization_count(); ++j) {
				const int32_t civ = civ_after(c, start, j, s.civilization_count());
				bool take = !playable(c, depth, civ);
				if (!take) {
					take = true;
					for (int32_t q = 0; q < count && take; ++q)
						if (civ_at(q) == civ || screen_civ == civ) take = false;
				}
				if (take) {
					civ_at(k) = civ;
					break;
				}
			}
		}
		const int32_t v = civ_at(k);
		if (v != 0 && v >= 0 && v < s.civilization_count() && seafaring_civ(c, depth, v)) ++seafaring;
	}
	// The same civilizations as the last game's keep its count.
	if (mode == mode_new) {
		bool same = screen_civ == ng.final_civs()[0];
		for (int32_t k = 0; same && k < count; ++k)
			// The original indexes this array through the adjacent words.
			same = civ_at(k) == ng.final_civs()[u32(k) + 1];
		if (same) seafaring = ng.seafaring();
	}
	ng.seafaring() = seafaring;
	if (generated) {
		civ3::direct_at<civ3::map::prepare_generation>(c, depth, map);
		direct_at<map::generate_world>(c, depth, map, ng.seed().get(), seafaring);
		const WorldCharacteristics w = map.world();
		ng.seed() = map.seed();
		ng.final_aridity() = w.final_aridity();
		ng.final_barbarian_activity() = w.barbarian_activity();
		ng.final_landmass() = w.final_landmass();
		ng.final_ocean_coverage() = w.final_ocean_coverage();
		ng.final_temperature() = w.final_temperature();
		ng.final_age() = w.final_age();
		ng.final_world_size() = w.world_size();
	} else {
		// The scenario's start locations, of player 0 on, any for the
		// random civilization.
		civ3::storage_t<int32_t[Player::count]> scenario_civs_storage{};
		const SetupCivilizations scenario_civs = civ3::local_view<int32_t[Player::count]>(scenario_civs_storage);
		for (uint32_t k = 0; k < Player::count; ++k) scenario_civs[k] = -1;
		scenario_civs[0] = screen_civ;
		for (int32_t k = 1; k < count; ++k) {
			const int32_t v = civ_at(k - 1);
			scenario_civs[u32(k)] = v == s.civilization_count() ? any_civilization : v;
		}
		direct_at<map::set_up_scenario>(c, depth, map, count, scenario_civs.ptr().as<int32_t>());
		screen_civ = scenario_civs[0];
		for (int32_t k = 1; k < count; ++k) {
			const int32_t v = scenario_civs[u32(k)];
			civ_at(k - 1) = v == any_civilization ? s.civilization_count().get() : v;
		}
		ng.seed() = 0;
	}
	if (direct_at<prefs::read_int>(c, depth, ::civ3::source_literals::str_grid_on.ptr().as<const char>(), 0, 0) != 0 &&
	    grid_shown(c) == 0)
		the_map_renderer(c).toggle_grid_at(c, depth);
	const uint32_t steps = u32(count + (scenario_sections_loaded(c) != 0 ? steps_scenario : steps_generated));
	civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth, civ3::the_main_gui(c), steps, 1,
		civ3::DrawingFont::none(c));
	direct_at<start_players>(c, depth, count, civs.ptr().as<int32_t>(), screen_civ, by_value<CustomLeader>{leader},
	                         false);
	const int32_t screen_player = civ3::the_main_screen(c).screen_player();
	direct_at<initialize_map_music>(c, depth, u32(screen_player), u32(player(c, u32(screen_player)).era()), uint8_t{1});
	ng.final_civs()[0] = screen_civ;
	// The original uses the unclamped count. A full scenario's list can
	// extend the copy through seafaring and into the adjoining list's vptr.
	for (int32_t k = 0; k < count; ++k) ng.final_civs()[u32(k) + 1] = civ_at(k);
	direct_at<prefs::write_setup>(c, depth);
	return 0;
}

// The units' list, then the units on each tile's (which holds no objects,
// and whose slots it frees whether it has them or not), the palaces, the
// palace's view and the history, then the cities', colonies' and airbases'
// lists, the victory locations', radar towers' and outposts' cleared by
// their own method, the main screen's selected unit and its units, and the
// game's counts and arrays.
void reset(Cpu& c) {
	empty(c, civ3::the_unit_list(c));
	const TileUnits tile_units = the_tile_units(c);
	tile_units.free_head() = -1;
	tile_units.free_count() = 0;
	tile_units.last() = -1;
	for (int32_t i = 0; i < tile_units.capacity(); ++i) {
		tile_units.slots()[u32(i)].next() = -1;
		tile_units.slots()[u32(i)].unit() = 0;
	}
	for (uint32_t p = 0; p < Palace::count; ++p) direct<palaces::reset>(c, the_palaces(c)[p]);
	direct<ui::palace_view_reset>(c, new_game_palace_view(c));
	civ3::direct<civ3::game::history_clear>(c, civ3::the_history(c));
	empty(c, civ3::the_city_list(c));
	empty(c, colonies(c));
	empty(c, airbases(c));
	civ3::direct<civ3::id_list::clear>(c, victory_locations(c), true);
	civ3::direct<civ3::id_list::clear>(c, radar_towers(c), true);
	civ3::direct<civ3::id_list::clear>(c, outposts(c), true);
	civ3::direct<civ3::ui::main_screen_select_unit>(c, civ3::the_main_screen(c), civ3::Unit::none(c), 0);
	the_main_screen(c).site_unit() = -1;
	civ3::direct<civ3::ui::main_screen_reset_units>(c, civ3::the_main_screen(c));
	for (uint32_t k = 0; k < 4; ++k) the_main_screen(c).dirty_area()[k] = -1;
	const Game g = the_game(c);
	g.play_time() = 0;
	g.ticks_at_save() = platform::timer::ticks(c);
	g.debug_bits() = 0;
	g.human_players() = 0;
	g.player_bits() = 0;
	g.races() = 0;
	g.end_kind() = -1;
	g.winner() = -1;
	g.un_countdown() = 0;
	g.turn() = 0;
	g.unit_count() = 0;
	g.city_count() = 0;
	g.colony_count() = 0;
	g.airbase_count() = 0;
	g.radar_tower_count() = 0;
	g.outpost_count() = 0;
	g.victory_location_count() = 0;
	g.nuclear_events() = 0;
	g.warming_level() = 0;
	civ3::direct<civ3::game::reset_wonder_arrays>(c, g);
	civ3::direct<civ3::game::reset_tech_array>(c, g);
	for (uint32_t k = 0; k < cleared_game_bytes; ++k) g.barbarian_tribes_in_use()[k] = 0;
	civ3::bytes_of(g.unknown_13c()).fill(0, sizeof(GameLayout::unknown_13c));
	civ3::direct<civ3::game::reset_building_arrays>(c, g);
}

} // namespace civ3::game

CIV3_ADAPTER(game_reset, civ3::game::reset);
CIV3_ADAPTER(game_set_up, civ3::game::set_up);
