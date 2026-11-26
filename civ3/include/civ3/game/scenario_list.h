// The scenario list (civ3/game/scenario_list.cpp):
// the screen that Civ-Content's "Load Scenario" and Conquests! open, which
// lists the scenario files that the folders hold, and the search of
// Conquests!' folder for a campaign's file that the Campaigns screen's Next
// button plays.
//
// The files are kept in three static name lists (`scenario_list_biq`,
// `_bix` and `_bic`), a list template's instances whose items are a file's
// name, a dword and a tag: "BICQ" for the current folder, "BICX" for Play
// the World's and "BIC " for Civilization III's, the magic of each game's
// own scenarios. Each node has an id, the place of its file in the order
// the folders were listed in, which the screen's list box shows them by.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/name_list.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The tags of the items: the magic of the game whose folder had the file.
constexpr uint32_t tag_conquests = 0x51434942;   // "BICQ"
constexpr uint32_t tag_ptw = 0x58434942;         // "BICX"
constexpr uint32_t tag_civ3 = 0x20434942;        // "BIC "

// The scenario screen (0x0059cc90 constructs it on the stack of whoever
// opens it, with `scenarios`), as far as the list's functions read and
// write it.
struct ScenarioScreenLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint32_t frame[9];                 // 0x0574, the list box's frame: the corners, the edges and the middle
	int32_t unknown_598;               // 0x0598, 7
	embed<Surface> preview;            // 0x059c
	char path[0x104];                  // 0x0854, the chosen scenario's file
	char labels[11][0x104];             // 0x0958, SCENARIO_WINDOW_LABELS
	int32_t previewed;                 // 0x1484, 1 once the chosen file has loaded for its description, 2 with its map's picture
	embed<Button> close_button;        // 0x1488
	embed<Button> ok_button;           // 0x1b5c
	embed<ListBox> list;               // 0x2230
	int32_t scenarios;                 // 0x2908, 0 for Conquests!' folder, else the Scenarios folders
};
static_assert(offsetof(ScenarioScreenLayout, frame) == 0x0574);
static_assert(offsetof(ScenarioScreenLayout, unknown_598) == 0x0598);
static_assert(offsetof(ScenarioScreenLayout, path) == 0x0854);
static_assert(offsetof(ScenarioScreenLayout, previewed) == 0x1484);
static_assert(offsetof(ScenarioScreenLayout, preview) == 0x059c);
static_assert(offsetof(ScenarioScreenLayout, labels) == 0x0958);
static_assert(offsetof(ScenarioScreenLayout, close_button) == 0x1488);
static_assert(offsetof(ScenarioScreenLayout, ok_button) == 0x1b5c);
static_assert(offsetof(ScenarioScreenLayout, list) == 0x2230);
static_assert(offsetof(ScenarioScreenLayout, scenarios) == 0x2908);

struct ScenarioScreen : View<ScenarioScreen, ScenarioScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, frame, unknown_598, preview, path, labels, previewed, close_button, ok_button, list, scenarios)

	static constexpr uint32_t redraw = 0x124, show = 0x128;
};

// The three lists (scenario_lists_fill's), for what reads them by name.
CIV3_GLOBAL(scenario_biq_files, scenario_list_biq, NameList);
CIV3_GLOBAL(scenario_bix_files, scenario_list_bix, NameList);
CIV3_GLOBAL(scenario_bic_files, scenario_list_bic, NameList);

namespace scenario_list {

// The lists made from the folders: Conquests!' (`scenarios` 0), its BIQ
// files, or the Scenarios folders of the current folder, Play the World's
// and Civilization III's, each BIQ, BIX and BIC file, the current folder's
// BIQs in the first list, the BICs in the third and the rest in the
// second, each tagged with its folder's game; then each list sorted by
// name, without case. The lists are empty, as the screen's destructor
// leaves them.
void fill(rc::Cpu& c, ScenarioScreen screen);
// The first BIQ file of Conquests!' folder whose name has `name` in it,
// listed into a static list of its own: the path into the screen's `path`
// and true; else the list emptied and false. The list keeps what it found,
// and a later search lists the folder after it again.
bool find(rc::Cpu& c, ScenarioScreen screen, gaddr<const char> name);
// The list box set up and given the lists' files, and the scenario of
// conquests.ini's Latest Scenario selected, or the first file listed.
void show(rc::Cpu& c, ScenarioScreen screen);
// The list box's choice of the file `id`: its path into the screen's
// `path`, and where the scenario loads for its description, the screen
// shows it.
void choose(rc::Cpu& c, ScenarioScreen screen, int32_t id);

} // namespace scenario_list

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::scenario_list::fill, scenario_lists_fill);
CIV3_NATIVE(thiscall, civ3::scenario_list::find, conquests_scenario_find);
CIV3_NATIVE(thiscall, civ3::scenario_list::show, scenario_screen_list);
CIV3_NATIVE(thiscall, civ3::scenario_list::choose, scenario_screen_choose);
