// The network game's setup (globals::mp_setup): the game's type and kind, the
// map's and the rules' choices, the saved game that the host loads, the
// session's address, the victory conditions and the version, which the host
// sends whole to every machine (net::SetupGameMessage) and the game's start
// takes (mp_setup_start_game, civ3/net/setup_start.cpp). After it, its eight
// slots as the main menu resets them (civ3/ui/front_end.cpp): each a name
// (globals::mp_slot_names, 0x104 bytes each) and two words.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/text.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <type_traits>
#include <string_view>

namespace civ3 {

// A member of `bytes` that spill_text passes over without writing: padding
// that nothing reads.
struct SpillSkip {
	size_t bytes;
};

// strcpy of `text` into the first of `fields` that runs past it: its bytes
// and NUL laid over the fields in order, the members that follow the first
// in its layout.
template <class... F> void spill_text(std::string_view text, F&&... fields) {
	size_t at = 0;
	const auto put = [&](auto&& field) {
		if constexpr (std::is_same_v<std::remove_cvref_t<decltype(field)>, SpillSkip>) {
			at = std::min(at + field.bytes, text.size() + 1);
		} else {
			auto* const to = reinterpret_cast<uint8_t*>(&field);
			for (size_t k = 0; k < sizeof field && at <= text.size(); ++k, ++at)
				to[k] = at < text.size() ? static_cast<uint8_t>(text[at]) : 0;
		}
	};
	(put(fields), ...);
	if (at <= text.size()) platform::fatal("%zu bytes of text past the fields after it", text.size() + 1 - at);
}

// The session's `lock` (mp_lock, 0x00990370): the game has one session, so
// one host lock stands for its critical section, whose bytes nothing reads.
inline std::recursive_mutex& session_lock() {
	static std::recursive_mutex lock;
	return lock;
}

namespace mp_setup {

inline constexpr uint32_t slots = 8;
// The game's type (globals::mp_game_type): the main menu's hotseat and e-mail
// games; the others are the lobby's.
enum Type : int32_t { hotseat = 3, email = 4 };
// What the game starts from (`game_kind`, globals::mp_game_kind): a new map,
// a scenario of the host's, a saved game, or a scenario that the host checks
// as one of the tournament's (scenario_file_is_tournament, 0x0059aa50)
// [guess: from LOAD_TOURNAMENT_ERROR]. It is the game mode picker's choice
// (0x00484ea5), whose choices are these four (0x0048ad72 to 0x0048add4, the
// labels 0x198 to 0x1a4 that the screen draws for it, 0x00488d6c), and new
// map where the scenario's load fails (0x00485109) or the saved game's choice
// is cancelled (0x0048570c).
enum Kind : int32_t { new_map = 0, scenario = 1, saved_game = 2, tournament = 3 };

struct MpSetupLayout {
	int32_t game_type;                 // 0x000, globals::mp_game_type, a Type
	int32_t game_kind;                 // 0x004, globals::mp_game_kind, a Kind
	// The rules' kind that the session's description gives its game
	// (MpGame::rules, 0x0048f9a5): the lobby's run clears it (0x0047f42d), the
	// staging screen's handler sets it (0x004850e9, 0x004850f4).
	int32_t game_rules;                // 0x008
	// The new map's choices, which the game's start clamps into the map's
	// world characteristics (0x0048e1cb to 0x0048e31b): its climate,
	// barbarians, landmass, water, temperature, age and size (a WSIZ record);
	// and the random state the map is generated from and that the
	// resynchronisation's saved game gives the game's generator.
	int32_t aridity;                   // 0x00c, 0 to 3
	int32_t barbarians;                // 0x010, -1 to 4
	int32_t landmass;                  // 0x014, 0 to 3
	int32_t ocean_coverage;            // 0x018, 0 to 4; 4 for a tournament (0x0048bba0)
	int32_t temperature;               // 0x01c, 0 to 3
	int32_t age;                       // 0x020, 0 to 3
	int32_t world_size;                // 0x024, 0 to 4
	uint32_t seed;                     // 0x028
	// The rules' file, conquests.biq from the reset (0x00484942).
	FixedString<0x104> rules_file;     // 0x02c
	// globals::mp_load_path: the saved game the host loads, of at most 0xff
	// characters, as the setup's next field follows it.
	FixedString<0x100> load_path;      // 0x130
	uint32_t rules;                    // 0x230, the game's flags (Game::flags) at its start
	// globals::mp_turn_timer: the staging screen's choice of Slow, Normal,
	// Fast or None (0x0048ac72), None kept as -1.
	int32_t turn_timer;                // 0x234
	int32_t machine_count;             // 0x238, globals::mp_machine_count, the machines in the session, the host's among them
	// globals::mp_session_address, of at most 0xff characters too (the
	// session's description copies 0x103 of them, 0x0048f981, which can take
	// the difficulty's bytes after them).
	FixedString<0x100> session_address; // 0x23c
	int32_t difficulty;                // 0x33c, a DIFF record
	int32_t turn_limit;                // 0x340, 0 for the game's own, 540
	int32_t victory_points;            // 0x344, 0 for the game's own, 50000
	int32_t time_limit;                // 0x348, in minutes, 0 for none
	uint32_t ai_patrol;                // 0x34c, Game::ai_patrol at the countdown's end (0x0048bc5b)
	// The host's version (globals::version_major and the others, which
	// mp_send_game_setup writes), which a machine's setup message is checked
	// against (0x00490831): its major and minor numbers, and its letter.
	int32_t version_major;             // 0x350
	int32_t version_minor;             // 0x354
	uint8_t version_letter;            // 0x358
	uint8_t pad1[0x35c - 0x359];
	// The GAME record's victory conditions (from 0x009c4150, 0x00493f7c),
	// each 0 for the game's own (the start's defaults), into Game::unknown_340,
	// the gold for capturing a flag unit and the AI's aggression.
	int32_t victory[11];               // 0x35c
	int32_t gold_for_capture;          // 0x388
	int32_t aggression;                // 0x38c
};
static_assert(offsetof(MpSetupLayout, game_kind) == 0x004);
static_assert(offsetof(MpSetupLayout, aridity) == 0x00c);
static_assert(offsetof(MpSetupLayout, world_size) == 0x024);
static_assert(offsetof(MpSetupLayout, seed) == 0x028);
static_assert(offsetof(MpSetupLayout, rules_file) == 0x02c);
static_assert(offsetof(MpSetupLayout, load_path) == 0x130);
static_assert(offsetof(MpSetupLayout, rules) == 0x230);
static_assert(offsetof(MpSetupLayout, turn_timer) == 0x234);
static_assert(offsetof(MpSetupLayout, machine_count) == 0x238);
static_assert(offsetof(MpSetupLayout, session_address) == 0x23c);
static_assert(offsetof(MpSetupLayout, difficulty) == 0x33c);
static_assert(offsetof(MpSetupLayout, turn_limit) == 0x340);
static_assert(offsetof(MpSetupLayout, time_limit) == 0x348);
static_assert(offsetof(MpSetupLayout, ai_patrol) == 0x34c);
static_assert(offsetof(MpSetupLayout, version_major) == 0x350);
static_assert(offsetof(MpSetupLayout, version_letter) == 0x358);
static_assert(offsetof(MpSetupLayout, victory) == 0x35c);
static_assert(offsetof(MpSetupLayout, gold_for_capture) == 0x388);
static_assert(offsetof(MpSetupLayout, aggression) == 0x38c);
static_assert(sizeof(MpSetupLayout) == 0x390);

struct MpSetup : View<MpSetup, MpSetupLayout> {
	using View::View;
	CIV3_FIELDS(game_type, game_kind, game_rules, aridity, barbarians, landmass, ocean_coverage, temperature, age, world_size, seed,
	            rules_file, load_path, rules, turn_timer, machine_count, session_address, difficulty, turn_limit, victory_points,
	            time_limit, ai_patrol, version_major, version_minor, version_letter, victory, gold_for_capture, aggression)
};

} // namespace mp_setup
} // namespace civ3
