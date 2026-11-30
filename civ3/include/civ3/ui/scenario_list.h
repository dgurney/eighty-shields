// The scenario list (civ3/ui/screens/scenario_list.cpp):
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
struct ScenarioScreen : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void list_selection(int32_t) override;
	void list_row_chosen(int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;

	Sprite* frame[9];            // 0x0574, the list box's frame: the corners, the edges and the middle
	int32_t unknown_598;               // 0x0598, 7
	Surface preview;            // 0x059c
	FixedString<0x104> path;           // 0x0854, the chosen scenario's file
	FixedString<0x104> labels[11];      // 0x0958, SCENARIO_WINDOW_LABELS
	int32_t previewed;                 // 0x1484, 1 once the chosen file has loaded for its description, 2 with its map's picture
	Button close_button;        // 0x1488
	Button ok_button;           // 0x1b5c
	ListBox list;               // 0x2230
	int32_t scenarios;                 // 0x2908, 0 for Conquests!' folder, else the Scenarios folders
	CIV3_FIELDS(frame, unknown_598, preview, path, labels, previewed, close_button, ok_button, list, scenarios)

	static constexpr uint32_t redraw = 0x124, show = 0x128;

	// The lists made from the folders: Conquests!' (`scenarios` 0), its BIQ
	// files, or the Scenarios folders of the current folder, Play the World's
	// and Civilization III's, each BIQ, BIX and BIC file, the current folder's
	// BIQs in the first list, the BICs in the third and the rest in the
	// second, each tagged with its folder's game; then each list sorted by
	// name, without case. The lists are empty, as the screen's destructor
	// leaves them.
	void fill_list();
	// The first BIQ file of Conquests!' folder whose name has `name` in it,
	// listed into a static list of its own: the path into the screen's `path`
	// and true; else the list emptied and false. The list keeps what it found,
	// and a later search lists the folder after it again.
	bool find_scenario(const char* name);
	// The list box set up and given the lists' files, and the scenario of
	// conquests.ini's Latest Scenario* selected, or the first file listed.
	void show_screen();
	// The list box's choice of the file `id`: its path into the screen's
	// `path`, and where the scenario loads for its description, the screen
	// shows it.
	void choose(int32_t id);

	// Its labels (0x0059eb70), its art (0x0059dab0) and its buttons
	// (0x0059d150).
	void load_labels();
	void load_art();
	void make_buttons();
	// The screen run (0x0059ec50): made, filled, shown, played and ended.
	void run_screen();
	// The chosen scenario's map's picture made (0x0059ed20).
	void describe();
	// The description's part of the paint (0x0059fc70), which its tail jump
	// reaches.
	void draw_description();
	// Its buttons' handler (0x0059f620) and its selection's slot (0x0059f670).
	void button(int32_t id);
	void select_scenario(uint32_t arg);
	// Its end (0x0059ce50): its buttons hidden, its list and Conquests!'s lists
	// of scenarios cleared, its art and surfaces released.
	uint32_t end_screen();
	uint32_t destruct();
};

namespace scenario_list {

} // namespace scenario_list

} // namespace civ3

