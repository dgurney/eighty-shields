// The game's shared state: the original globals that more than one file uses
// whose home is the rules.
#pragma once

#include "civ3/engine/state.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/audio.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/image_strings.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/palace.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/player.h"
#include "civ3/game/remarks.h"
#include "civ3/game/replay.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_state.h"
#include "civ3/exe_names.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/timer.h"

#include <vector>

namespace civ3 {

// One object, zero-filled before the game starts and never constructed as a
// whole (the start-up constructs its members where the original does);
// each member is named after its original symbol and registered under its
// address.
// A tile's place: the pair of ints that the lava's and the replay's
// vectors hold (std::pair<int, int> in the original).
struct TilePlace {
	int32_t x;
	int32_t y;
};

struct GameState {
	Float<float> flavor_tech_base_portion;
	int32_t date_calendar;
	Float<float> flavor_relation_portion;
	int32_t flavor_relation_type;
	DeferredDeletions deferred_deletions;
	// The object leader_title is called on, which it never reads; its users
	// take it as a byte or as a dword, so it spans the dword.
	uint32_t leader_titles;
	// The lava flows of the world's turn, which nothing hashes or saves.
	std::vector<TilePlace> lava;
	int32_t tech_trade_flavor_min;
	SoundProxy* map_music;
	// The game's cities by id (a static object, not the game's).
	CityIdList city_list;
	uint8_t zoom_to_city;
	Game game;
	NewGame new_game;
	CampaignRecord campaign_record;
	const char** text_labels;
	// The tile the map lookups return for an index outside the map.
	Tile dummy_tile;
	MapBase* tile_map;
	Palace palaces[Palace::count];
	PathFinder path_finder;
	// The 32 players, constructed in place by a static initialiser.
	Player players[Player::count];
	Replay replay;
	// Where the loader keeps the header's fields: the format of the saved game
	// last loaded (the writer sets the current one), and the game's GUID.
	int32_t save_major;
	int32_t save_minor;
	uint8_t save_guid[16];
	Scenario scenario;
	History history;
	int32_t tile_record_version;
	AirbaseIdList airbase_list;
	ColonyIdList colony_list;
	RadarTowerIdList radar_tower_list;
	VictoryLocationIdList victory_location_list;
	OutpostIdList outpost_list;
	TileEffect* tile_effects;
	TradeNet trade_net;
	Tutorial tutorial;
	// The unit list, a static object (`Game+0x828`): an IdList of the units by id.
	UnitList unit_list;
	TileUnits tile_units;
	struct Unit* flak_units[flak_slots];
	std::vector<int32_t> stealth_target_candidates;
	uint16_t sound_system;
	uint32_t remarks_on;
	uint64_t remark_groups_enabled;
	uint32_t remark_group_count;
	const char* remark_group_names[32];
	const char* remark_group_main;
	const char* save_extension;
	const char* tutorial_file;
	int32_t nearest_city_distance;
	int32_t nearest_city_steps;
	// The receiver citizens, espionage and the advisors call 0x004f8c50 with,
	// which it never reads; its users take it as a byte or a dword, so it
	// spans the dword.
	uint32_t unknown_00a2a7e8;
	const char* prefs_file;
	SoundProxy interface_sounds[63];
	SoundProxy menu_music;
	SoundProxy credits_music;
	SoundProxy diplomacy_music;
	SoundProxy button_hover_sound;
	uint32_t (*popup_choices_hook)(void*, uint32_t);
	EngineTimer input_timer;
	std::vector<TilePlace> replay_city_tiles;
	uint32_t no_game_running;
	int32_t quit_game;
	FixedString<0x104> campaign_labels[19];
	FixedString<0x100> saved_search_folder;
	int32_t start_pending;
	uint8_t nuke_victims[Player::count];
	City* advisor_city;
	int32_t teleport_x;
	int32_t teleport_y;
	int32_t un_last_turn;
	uint8_t turn_limit_warned;
	uint8_t popup_choices_shown[0x118];
};
inline detail::Unconstructed<GameState> game_state_storage;
inline GameState& game_state = game_state_storage.value;

CIV3_SHARED_INIT(flavor_tech_base_portion, game_state, flavor_tech_base_portion, Float<float>, 0x1.3333340000000p-2f);
CIV3_SHARED(date_calendar, game_state, date_calendar, int32_t);
CIV3_SHARED_INIT(flavor_relation_portion, game_state, flavor_relation_portion, Float<float>, 0x1.cccccc0000000p-1f);
CIV3_SHARED(flavor_relation_type, game_state, flavor_relation_type, int32_t);
CIV3_SHARED(the_deferred_deletions, game_state, deferred_deletions, DeferredDeletions);
CIV3_SHARED(leader_titles, game_state, leader_titles, uint32_t);
CIV3_SHARED(the_lava, game_state, lava, std::vector<TilePlace>);
CIV3_SHARED(map_music, game_state, map_music, SoundProxy*);
CIV3_SHARED(the_city_list, game_state, city_list, CityIdList);
CIV3_SHARED(zoom_to_city, game_state, zoom_to_city, uint8_t);
CIV3_SHARED(nuclear_victims, game_state, nuke_victims, uint8_t[Player::count]);
CIV3_SHARED(technology_target_city, game_state, advisor_city, City*);
CIV3_SHARED(teleport_x, game_state, teleport_x, int32_t);
CIV3_SHARED(teleport_y, game_state, teleport_y, int32_t);
CIV3_SHARED(un_last_turn, game_state, un_last_turn, int32_t);
CIV3_SHARED(turn_limit_warned, game_state, turn_limit_warned, uint8_t);
CIV3_SHARED(the_game, game_state, game, Game);
CIV3_GLOBAL_PART(ai_patrol, ai_patrol, uint8_t, &game_state.game.ai_patrol);
CIV3_SHARED(the_new_game, game_state, new_game, NewGame);
CIV3_GLOBAL_PART(clean_map, clean_map, uint32_t, &game_state.new_game.clean_map);
CIV3_GLOBAL_PART(main_volume_setting, main_volume, int32_t, &game_state.new_game.main_volume);
CIV3_GLOBAL_PART(music_volume_setting, music_volume, int32_t, &game_state.new_game.music_volume);
CIV3_GLOBAL_PART(sound_volume_setting, sound_volume, int32_t, &game_state.new_game.sound_volume);
CIV3_SHARED(the_campaign_record, game_state, campaign_record, CampaignRecord);
CIV3_SHARED(text_labels, game_state, text_labels, const char**);
CIV3_SHARED(dummy_tile, game_state, dummy_tile, Tile);
CIV3_SHARED(tile_map, game_state, tile_map, MapBase*);
CIV3_SHARED(the_palaces, game_state, palaces, Palace[Palace::count]);
CIV3_SHARED(the_path_finder, game_state, path_finder, PathFinder);
CIV3_SHARED(the_players, game_state, players, Player[Player::count]);
CIV3_SHARED(the_replay, game_state, replay, Replay);
CIV3_SHARED(save_major, game_state, save_major, int32_t);
CIV3_SHARED(save_minor, game_state, save_minor, int32_t);
CIV3_SHARED(save_guid, game_state, save_guid, uint8_t[16]);
CIV3_SHARED(the_scenario, game_state, scenario, Scenario);
CIV3_GLOBAL_PART(city_level_max_sizes, scenario_city_level_max_size, int32_t[3], &game_state.scenario.rules.city_level_max_size);
CIV3_GLOBAL_PART(scenario_sections_loaded, scenario_map_sections_loaded, uint32_t, &game_state.scenario.sections_loaded[1]);
CIV3_GLOBAL_PART(explosion_shade_tables, explosion_shade_tables, uint8_t*, &game_state.scenario.explosion_palette);
CIV3_GLOBAL_PART(the_fighter, fighter, Fighter, &game_state.scenario.fighter);
// The game's map.
CIV3_GLOBAL_PART(the_map, map, Map, &game_state.scenario.map);
CIV3_GLOBAL_PART(scenario_file_path, scenario_file, FixedString<0x104>, &game_state.scenario.file);
CIV3_GLOBAL_PART(scenario_rules_choice, scenario_rules_choice, uint8_t[3], &game_state.scenario.rules_kind);
CIV3_SHARED(the_history, game_state, history, History);
CIV3_SHARED(tile_record_version, game_state, tile_record_version, int32_t);
CIV3_SHARED(the_airbase_list, game_state, airbase_list, AirbaseIdList);
CIV3_SHARED(the_colony_list, game_state, colony_list, ColonyIdList);
CIV3_SHARED(the_radar_tower_list, game_state, radar_tower_list, RadarTowerIdList);
CIV3_SHARED(the_victory_location_list, game_state, victory_location_list, VictoryLocationIdList);
CIV3_SHARED(the_outpost_list, game_state, outpost_list, OutpostIdList);
CIV3_SHARED(tile_effects, game_state, tile_effects, TileEffect*);
CIV3_SHARED(the_trade_net, game_state, trade_net, TradeNet);
CIV3_SHARED(the_tutorial, game_state, tutorial, Tutorial);
CIV3_GLOBAL_PART(achievement_city_tries, achievement_city_tries, int32_t, &game_state.tutorial.given[5]);
CIV3_GLOBAL_PART(tutorial_on, tutorial_on, uint8_t, &game_state.tutorial.on);
CIV3_SHARED(the_unit_list, game_state, unit_list, UnitList);
CIV3_SHARED(the_tile_units, game_state, tile_units, TileUnits);
CIV3_SHARED(flak_units, game_state, flak_units, struct Unit*[flak_slots]);
CIV3_SHARED(stealth_target_candidates, game_state, stealth_target_candidates, std::vector<int32_t>);

} // namespace civ3

namespace civ3::players {

CIV3_SHARED_INIT(tech_trade_flavor_min, game_state, tech_trade_flavor_min, int32_t, 25);

} // namespace civ3::players

namespace civ3::game {

CIV3_SHARED(sound_system, game_state, sound_system, uint16_t);
CIV3_SHARED_INIT(remarks_on, game_state, remarks_on, uint32_t, 1);
CIV3_SHARED(remark_groups_enabled, game_state, remark_groups_enabled, uint64_t);
CIV3_SHARED_INIT(remark_group_count, game_state, remark_group_count, uint32_t, 1);
CIV3_SHARED_INIT(remark_group_names, game_state, remark_group_names, const char*[32], {image_strings::str_remark_group_main_text.ptr()});

} // namespace civ3::game

namespace civ3::image_strings {

CIV3_SHARED_INIT(remark_group_main, game_state, remark_group_main, const char*, str_remark_group_main_text.ptr());
CIV3_SHARED_INIT(save_extension, game_state, save_extension, const char*, str_save_extension_text.ptr());
CIV3_SHARED_INIT(tutorial_file, game_state, tutorial_file, const char*, str_tutorial_txt.ptr());
CIV3_SHARED_INIT(prefs_file, game_state, prefs_file, const char*, str_prefs_file_text.ptr());

} // namespace civ3::image_strings

namespace civ3::map {

CIV3_SHARED(nearest_city_distance, game_state, nearest_city_distance, int32_t);
CIV3_SHARED(nearest_city_steps, game_state, nearest_city_steps, int32_t);

} // namespace civ3::map

namespace civ3::culture {

CIV3_SHARED(opinion_receiver, game_state, unknown_00a2a7e8, uint32_t);

} // namespace civ3::culture

namespace civ3 {

inline City* find_city(GameState& rules_state, int32_t id) { return find_city(&rules_state.city_list, id); }

// A player by index, 0 to 31. Where the original indexes past the array
// (-1, 32), its caller reads what the original finds there by name.
inline Player* player(GameState& rules_state, uint32_t i) { return &rules_state.players[i]; }

inline Unit* find_unit(GameState& rules_state, int32_t id) { return find_unit(&rules_state.unit_list, id); }

} // namespace civ3

namespace civ3::game {

inline bool player_in_game(GameState& rules_state, int32_t id) { return (rules_state.game.player_bits & bit(id)) != 0; }

inline bool player_is_human(GameState& rules_state, int32_t id) { return (rules_state.game.human_players & bit(id)) != 0; }

template <class... Args>
uint32_t print_main_remark(GameState& rules_state, int32_t level, const char* format, Args... args) {
	if (!rules_state.remarks_on || (level && !rules_state.remark_groups_enabled)) return 0;
	return print_remark(rules_state, rules_state.remark_group_main, level, format, args...);
}

} // namespace civ3::game

namespace civ3::labels {

inline char* get(GameState& rules_state, uint32_t offset) {
	return the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(offset / original_pointer_size)]);
}

} // namespace civ3::labels

// The tile at an index of the map's tiles, or the dummy tile for an index
// outside them, or for a map without its tiles. It and the map's helpers
// (map_tile 0x005d16a0, map_wrap_x 0x00426c00, map_in_bounds 0x00426bd0)
// are inline because the path search's enemy scans call them for every tile
// they inspect.
inline civ3::Tile* civ3::Map::tile(GameState& rules_state, int32_t index) {
	if (!tiles || index < 0) return &rules_state.dummy_tile;
	if (index >= tile_count) return &rules_state.dummy_tile;
	return tiles[index];
}

inline civ3::Tile* civ3::Map::tile_at(GameState& rules_state, int32_t x, int32_t y) { return tile(rules_state, tile_index(x, y)); }

namespace civ3::map {

// The tile at (x, y) on the game's map.
inline Tile* tile_at(GameState& rules_state, int32_t x, int32_t y) { return rules_state.scenario.map.tile_at(rules_state, x, y); }

} // namespace civ3::map

namespace civ3::scenario {

inline biq::Building* building(GameState& rules_state, int32_t i) { return &rules_state.scenario.buildings[static_cast<uint32_t>(i)]; }

inline biq::Civilization* civilization(GameState& rules_state, int32_t i) { return &rules_state.scenario.civilizations[static_cast<uint32_t>(i)]; }

inline biq::Government* government(GameState& rules_state, int32_t i) { return &rules_state.scenario.governments[static_cast<uint32_t>(i)]; }

inline biq::Resource* resource(GameState& rules_state, int32_t i) { return &rules_state.scenario.resources[static_cast<uint32_t>(i)]; }

inline biq::Tech* tech(GameState& rules_state, int32_t i) { return &rules_state.scenario.techs[static_cast<uint32_t>(i)]; }

inline biq::Terrain* terrain(GameState& rules_state, int32_t i) { return &rules_state.scenario.terrains[static_cast<uint32_t>(i)]; }

inline biq::UnitType* unit_type(GameState& rules_state, int32_t i) { return &rules_state.scenario.unit_types[static_cast<uint32_t>(i)]; }

} // namespace civ3::scenario

namespace civ3::units {

// A walk of the units on a tile as the original's: the first through the
// tile's get_unit and tile_units_get, with the walk's `next` a local of the
// frame at `next` (its address is passed), and the others as the original
// inlines tile_units_get. The calls are `depth` below the entry esp, below
// `next` where it is a local.
struct Stack {
	int32_t* next;

	int32_t first(GameState& rules_state, Tile* t) const {
		const auto slot = t->get_unit();
		return rules_state.tile_units.get(slot, next);
	}
	int32_t after(GameState& rules_state) const {
		return rules_state.tile_units.get((*next), next);
	}
};

} // namespace civ3::units


namespace civ3 {
CIV3_SHARED(interface_sounds, game_state, interface_sounds, SoundProxy[63]);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(menu_music, game_state, menu_music, SoundProxy);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(credits_music, game_state, credits_music, SoundProxy);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(diplomacy_music, game_state, diplomacy_music, SoundProxy);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(button_hover_sound, game_state, button_hover_sound, SoundProxy);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(popup_choices_hook, game_state, popup_choices_hook, uint32_t (*)(void*, uint32_t));
} // namespace civ3

namespace civ3 {
CIV3_SHARED(input_timer, game_state, input_timer, EngineTimer);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(the_replay_city_tiles, game_state, replay_city_tiles, std::vector<TilePlace>);
} // namespace civ3

namespace civ3 {
CIV3_SHARED_INIT(no_game_running, game_state, no_game_running, uint32_t, 1);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(quit_game, game_state, quit_game, int32_t);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(campaign_labels, game_state, campaign_labels, FixedString<0x104>[19]);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(saved_search_folder, game_state, saved_search_folder, FixedString<0x100>);
} // namespace civ3

namespace civ3 {
CIV3_SHARED(start_pending, game_state, start_pending, int32_t);
} // namespace civ3

namespace civ3::ui {
CIV3_SHARED(popup_choices_shown, game_state, popup_choices_shown, uint8_t[0x118]);
} // namespace civ3::ui
