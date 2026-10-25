// The scenario list (civ3/game/scenario_list.cpp, docs/re/exe-os.md, 3.5):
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

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A name list's item, 0x18 bytes: its virtual base at +0x10, whose slot 0
// deletes the item.
struct NameItemLayout {
	uint32_t vbtable;                  // 0x00, globals::name_item_vbtable: [1] is the base's offset, 0x10
	gaddr<char> name;                  // 0x04, a copy of the list's `name`
	uint32_t unknown_8;                // 0x08, the list's unknown_20
	uint32_t tag;                      // 0x0c, the list's tag
	uint32_t base_vtable;              // 0x10, globals::name_item_vtable
	uint32_t base_arena;               // 0x14
};
static_assert(offsetof(NameItemLayout, name) == 0x04);
static_assert(offsetof(NameItemLayout, unknown_8) == 0x08);
static_assert(offsetof(NameItemLayout, tag) == 0x0c);
static_assert(offsetof(NameItemLayout, base_vtable) == 0x10);
static_assert(offsetof(NameItemLayout, base_arena) == 0x14);
static_assert(sizeof(NameItemLayout) == 0x18);

struct NameItem : View<NameItem, NameItemLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, name, unknown_8, tag, base_vtable, base_arena)
};

// A node, 0x1c bytes, in a circle through `next` and `prev`; its virtual
// base at +0x14, whose slot 0 deletes the node.
struct NameNodeLayout {
	uint32_t vbtable;                  // 0x00, globals::name_node_vbtable: [1] is the base's offset, 0x14
	int32_t id;                        // 0x04, add's argument
	gaddr<NameItem> item;              // 0x08
	uint32_t next;                     // 0x0c, a NameNode
	uint32_t prev;                     // 0x10
	uint32_t base_vtable;              // 0x14, globals::name_node_vtable
	uint32_t base_arena;               // 0x18
};
static_assert(offsetof(NameNodeLayout, id) == 0x04);
static_assert(offsetof(NameNodeLayout, item) == 0x08);
static_assert(offsetof(NameNodeLayout, next) == 0x0c);
static_assert(offsetof(NameNodeLayout, prev) == 0x10);
static_assert(offsetof(NameNodeLayout, base_vtable) == 0x14);
static_assert(offsetof(NameNodeLayout, base_arena) == 0x18);
static_assert(sizeof(NameNodeLayout) == 0x1c);

struct NameNode : View<NameNode, NameNodeLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, id, item, next, prev, base_vtable, base_arena)
};

// The list, 0x30 bytes, with a cursor. Its add (name_list_add) makes a node
// with the id it is given and an item, which the list's slot 0 fills with
// `name` (copied), unknown_20 and `tag`, and appends it; slot 4 frees an
// item's name. Its virtual base at +0x28.
struct NameListLayout {
	uint32_t vtable;                   // 0x00, globals::name_list_vtable
	uint32_t vbtable;                  // 0x04
	uint32_t first;                    // 0x08, a NameNode, or 0
	uint32_t cursor;                   // 0x0c
	int32_t count;                     // 0x10
	int32_t index;                     // 0x14, the cursor's
	uint32_t arena;                    // 0x18, that the nodes and items are made in, or 0
	gaddr<char> name;                  // 0x1c, what add's item takes
	uint32_t unknown_20;               // 0x20
	uint32_t tag;                      // 0x24
	uint32_t base_vtable;              // 0x28
	uint32_t base_arena;               // 0x2c
};
static_assert(offsetof(NameListLayout, first) == 0x08);
static_assert(offsetof(NameListLayout, cursor) == 0x0c);
static_assert(offsetof(NameListLayout, count) == 0x10);
static_assert(offsetof(NameListLayout, index) == 0x14);
static_assert(offsetof(NameListLayout, arena) == 0x18);
static_assert(offsetof(NameListLayout, name) == 0x1c);
static_assert(offsetof(NameListLayout, unknown_20) == 0x20);
static_assert(offsetof(NameListLayout, tag) == 0x24);
static_assert(offsetof(NameListLayout, base_vtable) == 0x28);
static_assert(offsetof(NameListLayout, base_arena) == 0x2c);
static_assert(sizeof(NameListLayout) == 0x30);

struct NameList : View<NameList, NameListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, vbtable, first, cursor, count, index, arena, name, unknown_20, tag, base_vtable, base_arena)

	NameNode at_cursor() const { return {mem, cursor()}; }
	// The cursor's item (name_list_current), which a list with nodes has.
	NameItem current() const { return {mem, at_cursor().item().get()}; }
	// The cursor at the first node, where the list has one.
	void rewind() const {
		if (count() - 1 >= 0) {
			index() = 0;
			cursor() = first().get();
		}
	}
	// The cursor at the next node, its index back to 0 past the last
	// (name_list_next).
	void advance() const {
		if (!first()) return;
		cursor() = at_cursor().next().get();
		index() += 1;
		if (index() == count()) index() = 0;
	}
};

// The tags of the items: the magic of the game whose folder had the file.
constexpr uint32_t tag_conquests = 0x51434942;   // "BICQ"
constexpr uint32_t tag_ptw = 0x58434942;         // "BICX"
constexpr uint32_t tag_civ3 = 0x20434942;        // "BIC "

// The list box's virtual base, a window [guess], as far as the scenario
// screen's set-up reads and writes it.
struct ListBoxBaseLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x00, slot 4: the set-up's call with the screen [guess: its parent]
	uint8_t pad0[0x38 - 0x4];
	int32_t row_height;                // 0x38
	uint8_t pad1[0x4c - 0x3c];
	int32_t unknown_4c;                // 0x4c, 0x1e from the scenario screen
	uint8_t pad2[0xd0 - 0x50];
	int32_t count;                     // 0xd0, the rows
};
static_assert(offsetof(ListBoxBaseLayout, row_height) == 0x38);
static_assert(offsetof(ListBoxBaseLayout, unknown_4c) == 0x4c);
static_assert(offsetof(ListBoxBaseLayout, count) == 0xd0);

struct ListBoxBase : View<ListBoxBase, ListBoxBaseLayout> {
	using View::View;
	CIV3_FIELDS(vtable, row_height, unknown_4c, count)

	static constexpr uint32_t attach = 0x4;
};

// The scenario screen's list box, 0x6d8 bytes with its virtual bases: the
// second's offset from the vbptr is the vbtable's third entry (0x5d8).
struct ListBoxLayout {
	uint32_t vtable;                   // 0x00
	uint32_t vbtable;                  // 0x04
	uint8_t pad0[0x10 - 0x8];
	int32_t selecting;                 // 0x10, 1 while the set-up selects a row
	uint8_t pad1[0x18 - 0x14];
	int32_t unknown_18;                // 0x18, -1 from the scenario screen
	uint32_t row_color;                // 0x1c, a 16-bit colour [guess: of the chosen row]
	int32_t unknown_20;                // 0x20, 0x24 from the scenario screen
	uint8_t pad2[0x40 - 0x24];
	int32_t unknown_40;                // 0x40, 0 from the scenario screen
	uint8_t pad3[0x48 - 0x44];
	uint32_t frame;                    // 0x48, nine sprites, the frame's pieces
	uint32_t row_draw;                 // 0x4c, a function that draws a row
	uint8_t pad4[0x6d8 - 0x50];
};
static_assert(offsetof(ListBoxLayout, vbtable) == 0x04);
static_assert(offsetof(ListBoxLayout, selecting) == 0x10);
static_assert(offsetof(ListBoxLayout, unknown_18) == 0x18);
static_assert(offsetof(ListBoxLayout, row_color) == 0x1c);
static_assert(offsetof(ListBoxLayout, unknown_20) == 0x20);
static_assert(offsetof(ListBoxLayout, unknown_40) == 0x40);
static_assert(offsetof(ListBoxLayout, frame) == 0x48);
static_assert(offsetof(ListBoxLayout, row_draw) == 0x4c);
static_assert(sizeof(ListBoxLayout) == 0x6d8);

struct ListBox : View<ListBox, ListBoxLayout> {
	using View::View;
	CIV3_FIELDS(vtable, vbtable, selecting, unknown_18, row_color, unknown_20, unknown_40, frame, row_draw)

	// The virtual base that the vbtable's third entry places from the vbptr.
	ListBoxBase base() const {
		const uint32_t vbptr = addr + static_cast<uint32_t>(offsetof(ListBoxLayout, vbtable));
		return {mem, vbptr + rc::rd32(mem, vbtable() + 8)};
	}
};

// The scenario screen (0x005aa950 constructs it on the stack of whoever
// opens it, with `scenarios`), as far as the list's functions read and
// write it.
struct ScenarioScreenLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000, slots 0x124 and 0x128 [guess: redraw]
	uint8_t pad0[0x574 - 0x4];
	uint32_t frame[9];                 // 0x0574, the list box's frame: the corners, the edges and the middle
	int32_t unknown_598;               // 0x0598, 7
	uint8_t pad1[0x854 - 0x59c];
	char path[0x104];                  // 0x0854, the chosen scenario's file
	uint8_t pad2[0x1484 - 0x958];
	int32_t previewed;                 // 0x1484, the chosen file loaded for its description
	uint8_t pad3[0x2230 - 0x1488];
	embed<ListBox> list;               // 0x2230
	int32_t scenarios;                 // 0x2908, 0 for Conquests!' folder, else the Scenarios folders
};
static_assert(offsetof(ScenarioScreenLayout, frame) == 0x0574);
static_assert(offsetof(ScenarioScreenLayout, unknown_598) == 0x0598);
static_assert(offsetof(ScenarioScreenLayout, path) == 0x0854);
static_assert(offsetof(ScenarioScreenLayout, previewed) == 0x1484);
static_assert(offsetof(ScenarioScreenLayout, list) == 0x2230);
static_assert(offsetof(ScenarioScreenLayout, scenarios) == 0x2908);

struct ScenarioScreen : View<ScenarioScreen, ScenarioScreenLayout> {
	using View::View;
	CIV3_FIELDS(vtable, frame, unknown_598, path, previewed, list, scenarios)

	static constexpr uint32_t redraw = 0x124, show = 0x128;
};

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
