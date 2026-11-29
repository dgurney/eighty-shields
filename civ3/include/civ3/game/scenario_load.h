// The scenario's load and what goes with it (civ3/game/scenario_load.cpp).
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"

namespace civ3::scenario {

struct RulesHeaderLayout {
	uint8_t kind;
	uint8_t default_kind;
	uint8_t loaded;
	FixedString<0x104> file;
};
static_assert(offsetof(RulesHeaderLayout, file) == 3);
struct RulesHeader : View<RulesHeader, RulesHeaderLayout> {
	using View::View;
	CIV3_FIELDS(kind, default_kind, loaded, file)
};

void set_all_sections(gaddr<uint32_t> mask);
gaddr<const char> rules_file_name(RulesHeader header, bool own);

// The BIQ data emptied (0x005940f0): no folder, every section's array and
// count none, FLAV's object made anew, GAME and RULE reset, VER# 12.8
// without a description or title, no section loaded, and no default rules.
void set_up(Scenario s);
// FLAV's object deleted and made anew (0x00595a70), or none where the
// allocation fails.
void renew_flavors(Scenario s);
// The "BIC " record's size (0x0059a270): its block from biq_size to the
// file's name, with its header, and the BIQ data's bytes.
uint32_t record_size(Scenario s);
// set_up, then the load sequence of `path` and `mask` (0x0059b480).
int32_t reload(Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask);
// The interface's art and texts read anew after a load (0x0059a760), under
// the wait cursor and the progress bar's thirteen steps, after the BIQ file
// is written; `keep`, the Civilopedia's read's last argument.
void load_art(Scenario s, bool keep);
// The default rules loaded (0x0059b200), where they are not the current
// ones or the scenario names a rules file; `with_third`, the mask's third
// word. Answers the load sequence's result, 0 without a load.
int32_t load_default(Scenario s, bool with_third);
// A scenario loaded (0x0059b030): `path`, or the one the scenario screen
// chooses where it is none or empty (which Latest Scenario keeps), in its
// folder unless a saved game's record gave it (found from `folder` where
// that is given); `screen_arg` is the screen's constructor's argument.
// Answers the load sequence's result, 1 where nothing was chosen.
int32_t load(Scenario s, gaddr<const char> path, gaddr<const char> folder, gaddr<const uint32_t> mask, uint32_t screen_arg);
// The scripts' path (0x0054d380).
void set_script_path();
// The dates' calendar from the preferences (0x005dee10).
void read_calendar();
// The LEAD records of players `a` and `b` swapped, and the map's objects of
// each the other's (0x00599cf0; the load sequence's move of the first human
// player to the first).
void swap_players(Scenario s, int32_t a, int32_t b);
// The LEAD records cut to the playable civilizations and the map's count of
// civilizations kept to them (0x00599ef0, a new game's).
void set_up_leaders(Scenario s);

} // namespace civ3::scenario

