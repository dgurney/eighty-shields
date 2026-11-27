// What the victory status screen's files share (civ3/ui/victory_status*.cpp,
// civ3/ui/histograph.cpp): its labels, the civilizations it shows, the
// alliances' entries of its counts, and its texts' helpers.
#pragma once

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/victory_status.h"


namespace civ3::ui::victory_text {

// Text\labels.txt's #LABELS that the screen shows, by their byte offset in
// globals::text_labels (civ3/include/civ3/game/labels.h).
namespace label {
inline constexpr uint32_t culture = 0x648;          // "Culture", a page
inline constexpr uint32_t bc = 0x4a8, ad = 0x4ac;   // "BC", "AD", after the graph's years
inline constexpr uint32_t exit = 0x6f0;             // "Exit", the close button's tooltip
inline constexpr uint32_t histograph = 0x730;       // "HISTOGRAPH"
inline constexpr uint32_t histograph_score = 0x734; // "SCORE"
inline constexpr uint32_t show = 0x740;             // "Show", before the pages' picker
inline constexpr uint32_t power = 0x744;            // "Power", a page
inline constexpr uint32_t score = 0x748;            // "Score", a page
inline constexpr uint32_t victory_points = 0x74c;   // "Victory Points", a page in their games
inline constexpr uint32_t victory_status = 0x750;   // "Victory Status", the first page
// The side of the score's pages, from "Summary:" to "World Ranking:", and
// of the victory points' (the labels after them).
inline constexpr uint32_t current_turn_score = 0x760, your_score = 0x764; // "Current Turn:", "Your Score:"
inline constexpr uint32_t summary = 0x768;
inline constexpr uint32_t happy = 0x76c, content = 0x770, territory = 0x774, future_techs = 0x778;
inline constexpr uint32_t ranking = 0x780;
// "Points by Location:" to "Points by Conquest:", then the screen player's
// and the world's: the victory points' page.
inline constexpr uint32_t by_location = 0x784, by_capture = 0x788, by_wonder = 0x78c, by_advance = 0x790, by_kill = 0x794,
                          by_conquest = 0x798, your_points = 0x79c, world_points = 0x7a0;
// What each page's value is: power, culture, the averaged score and this
// turn's.
inline constexpr uint32_t about_power = 0x7a4, about_culture = 0x7a8, about_score = 0x7ac, about_turn_score = 0x7b0;
// The first page's title, header and columns, then each victory's rows,
// from "CIV III: CONQUESTS -- VICTORY STATUS SCREEN" to "Kings left:".
inline constexpr uint32_t title = 0xcd0;
inline constexpr uint32_t condition = 0xcd4, to_win = 0xcd8, rivals = 0xcdc, top_rival = 0xce0;
inline constexpr uint32_t domination = 0xce4, world_population = 0xce8, own_population = 0xcec, world_area = 0xcf0,
                          own_area = 0xcf4;
inline constexpr uint32_t cultural = 0xcf8, one_city = 0xcfc, entire_civilization = 0xd00;
inline constexpr uint32_t score_row = 0xd04, tie_breaker = 0xd08, current_score = 0xd0c;
inline constexpr uint32_t points_row = 0xd10, limit = 0xd14, current_points = 0xd18;
inline constexpr uint32_t space_race = 0xd1c, parts_built = 0xd20;
inline constexpr uint32_t diplomatic = 0xd24, elected = 0xd28, united_nations_built_by = 0xd2c, no_one = 0xd30;
inline constexpr uint32_t conquest = 0xd34, eliminate = 0xd38, rivals_alive = 0xd3c;
inline constexpr uint32_t time_limits = 0xd40;
inline constexpr uint32_t wonder = 0xd44, total_to_build = 0xd48, wonders_built = 0xd4c, built_by_rivals = 0xd50;
inline constexpr uint32_t turns = 0xd54, turns_in_game = 0xd58, current_turn = 0xd5c;
inline constexpr uint32_t instant_elimination = 0xd60;
inline constexpr uint32_t elimination = 0xd64, lose_cities = 0xd68, cities_lost = 0xd6c;
inline constexpr uint32_t regicide = 0xd70, lose_one_king = 0xd74, lose_all_kings = 0xd78, kings_left = 0xd7c;
} // namespace label

// Game::flags: the victories and losses the game has, as the setup's rules
// give them (civ3/game/victory.cpp's).
inline constexpr uint32_t allows_domination = 0x1, allows_space_race = 0x2, allows_diplomatic = 0x4,
                          allows_conquest = 0x8, allows_culture = 0x10, allows_wonders = 0x10000;
// The losses: of cities (elimination), of the kings (regicide, and all of
// them for 0x1000), any of them headed by "INSTANT ELIMINATION".
inline constexpr uint32_t elimination_games = 0x400, regicide_games = 0x1800, all_kings_games = 0x1000,
                          instant_losses = 0x1c00;
// The games of victory points (the score's histograph page is theirs), and
// their points of the victory locations and of captured units.
inline constexpr uint32_t point_games = 0x26000, location_points = 0x2000, capture_points = 0x24000;
// The wonder flag of the United Nations, whose builder the diplomatic row
// names (civ3/game/victory.cpp's).
inline constexpr uint32_t united_nations = 0x2000;
// Game::unknown_340, the setup's victory conditions: the cities a player
// may lose, the culture of a city's victory, the domination's percentages
// of the land and of the population.
inline constexpr uint32_t cities_to_lose = 0, city_culture_to_win = 1, domination_land = 3, domination_population = 4;
// The terrain type of a lake, which the domination counts as land
// (civ3/game/victory.cpp's).
inline constexpr int32_t lake = 0xb;
// The entries of the counts: the players' 32, then an alliance's at 32 and
// its number (1 to 4), 37 in all.
inline constexpr uint32_t alliance_base = 32, entry_count = 37;
// The debug bit that shows every civilization outside a network game.
inline constexpr uint32_t debug_see_all = 4;

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
inline uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

inline int32_t screen_player(const rc::Cpu& c) { return the_main_screen(c).screen_player(); }
inline Player player_at(const rc::Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
inline bool in_game(const rc::Cpu& c, int32_t id) { return (the_game(c).player_bits() & bit(id)) != 0; }
inline biq::GameSetup game_setup(const rc::Cpu& c) { return the_scenario(c).game_setup(); }

inline bool multiplayer(rc::Cpu& c, uint32_t depth = 0) {
	return direct_at<net::is_multiplayer>(c, depth);
}
// Whether the scenario's alliances win together (its alliances, and their
// victory's kind not 0).
inline bool alliances_win(rc::Cpu& c, uint32_t depth) {
	return direct_at<biq::game_setup::has_alliances>(c, depth, game_setup(c)) &&
	       game_setup(c).alliance_victory_type() != 0;
}
inline int32_t alliance_of(rc::Cpu& c, uint32_t depth, int32_t race) {
	return direct_at<biq::game_setup::civ_alliance>(c, depth, game_setup(c), race);
}
// An alliance's name (the scenario's GAME record's).
inline gaddr<char> alliance_name(const rc::Cpu& c, int32_t alliance) {
	return game_setup(c).alliance_names()[u32(alliance)].ptr();
}

// Whether the screen shows the player: all of them where the debug bit is
// set outside a network game (the original's inlined game_has_debug_bit,
// which asks is_multiplayer again and clears the network's bits), or once
// the game is over, else the screen's player and those it has met.
inline bool shown(rc::Cpu& c, uint32_t depth, VictoryStatus self, int32_t p) {
	if (!multiplayer(c, depth) && direct_at<game::has_debug_bit>(c, depth, the_game(c), debug_see_all)) return true;
	const int32_t sp = screen_player(c);
	return self.game_over() || p == sp || (player_at(c, sp).contact()[u32(p)] & 1);
}

// A label's text, as text_buffer_check_ptr gives it (the buffer's own, its
// start, or none).
inline gaddr<char> label_text(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	const gaddr<const char> line = text_labels(c)[offset / ::civ3::labels::original_pointer_size].get();
	return direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c), line);
}
inline uint32_t length(const rc::Cpu& c, gaddr<const char> text) { return static_cast<uint32_t>(Bytes(c, text).str().size()); }
inline void append(const rc::Cpu& c, gaddr<char> to, gaddr<const char> text) { Bytes(c, to).strcat(Bytes(c, text)); }

} // namespace civ3::ui::victory_text
