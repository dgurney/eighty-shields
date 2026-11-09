// The Civilopedia (C3X's Civilopedia_Form): the global form civilopedia, its
// entries read from Text\Civilopedia.txt and the pages it shows of them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/native.h"
#include "civ3/ui/controls.h"
#include "civ3/view.h"

namespace civ3 {

// A node of an entry's list of what it allows (0x10 bytes, operator new's,
// which sets nothing else of it).
struct CivilopediaAllowedLayout {
	uint32_t unset_0;                  // 0x0
	gaddr<struct CivilopediaAllowed> next; // 0x4
	int32_t entry;                     // 0x8, the entry's place among the entries
	uint32_t unset_c;                  // 0xc
};
static_assert(sizeof(CivilopediaAllowedLayout) == 0x10);

struct CivilopediaAllowed : View<CivilopediaAllowed, CivilopediaAllowedLayout> {
	using View::View;
	CIV3_FIELDS(next, entry)
};

// An entry: the base of each kind's class (0x12c bytes; its vtable
// 0x0066b004), whose constructors are inline in what makes them.
struct CivilopediaEntryLayout {
	uint32_t vtable;                   // 0x000, the slots below
	char name[0x40];                   // 0x004
	char key[0x40];                    // 0x044, e.g. "PRTO_Warrior"
	// The paths of its pictures (#ICON_<key>'s two lines), each empty for
	// none.
	char small_picture[0x40];          // 0x084
	char large_picture[0x40];          // 0x0c4
	uint8_t shown_more;                // 0x104, its second text shown instead of its page; cleared as it opens
	uint8_t pad0[3];
	int32_t place;                     // 0x108, among the entries, in their order
	int32_t kind;                      // 0x10c, by Kind
	int32_t record;                    // 0x110, its record's index in the scenario, or -1
	// Its two texts (#DESC_<key>'s and #<key>'s), each an array of the
	// heap of pointers to its lines, with their count: -1 until its page
	// has read them, and where the file has no such section.
	uint32_t more_lines;               // 0x114
	int32_t more_count;                // 0x118
	uint32_t lines;                    // 0x11c
	int32_t line_count;                // 0x120
	// The entries whose records need this one's, by kind once set up, and
	// their count.
	gaddr<CivilopediaAllowed> allowed; // 0x124
	int32_t allowed_count;             // 0x128
};
static_assert(offsetof(CivilopediaEntryLayout, name) == 0x004);
static_assert(offsetof(CivilopediaEntryLayout, key) == 0x044);
static_assert(offsetof(CivilopediaEntryLayout, small_picture) == 0x084);
static_assert(offsetof(CivilopediaEntryLayout, large_picture) == 0x0c4);
static_assert(offsetof(CivilopediaEntryLayout, shown_more) == 0x104);
static_assert(offsetof(CivilopediaEntryLayout, place) == 0x108);
static_assert(offsetof(CivilopediaEntryLayout, kind) == 0x10c);
static_assert(offsetof(CivilopediaEntryLayout, record) == 0x110);
static_assert(offsetof(CivilopediaEntryLayout, more_lines) == 0x114);
static_assert(offsetof(CivilopediaEntryLayout, more_count) == 0x118);
static_assert(offsetof(CivilopediaEntryLayout, lines) == 0x11c);
static_assert(offsetof(CivilopediaEntryLayout, line_count) == 0x120);
static_assert(offsetof(CivilopediaEntryLayout, allowed) == 0x124);
static_assert(offsetof(CivilopediaEntryLayout, allowed_count) == 0x128);
static_assert(sizeof(CivilopediaEntryLayout) == 0x12c);

struct CivilopediaEntry : View<CivilopediaEntry, CivilopediaEntryLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, key, small_picture, large_picture, shown_more, place, kind, record, more_lines,
	            more_count, lines, line_count, allowed, allowed_count)

	// What it is of: a concept, a bonus, luxury or strategic resource, a
	// government, a city improvement, a tech, a worker job, a terrain, a
	// unit, a great or small wonder, a civilization, a section's head (a
	// section's, a resources' section's and the main page's), and the
	// invalid entry.
	enum Kind : int32_t {
		concept_kind = 0,
		bonus_resource = 1,
		luxury_resource = 2,
		strategic_resource = 3,
		government = 4,
		improvement = 5,
		tech = 6,
		worker_job = 7,
		terrain = 8,
		unit = 9,
		great_wonder = 0xa,
		small_wonder = 0xb,
		civilization = 0xc,
		section = 0xd,
		resource_section = 0xe,
		main_section = 0xf,
		invalid = 0x10,
	};

	// Its vtable's slots, all thiscall.
	enum Slot : uint32_t {
		delete_slot = 0x00,            // (flags): the scalar deleting destructor
		page_slot = 0x04,              // (): its page drawn on the Civilopedia's surface
		link_slot = 0x08,              // (): itself added to the lists of the entries its record needs
		picture_slot = 0x0c,           // (x, y): its large picture drawn on the page
		icon_slot = 0x10,              // (x, y, form): its small picture drawn on a form, in a box of 0x24 a side
		leave_slot = 0x14,             // (): its page left, before another opens
	};
};

// A section's head (0x820 bytes), as far as the hand-written methods read
// it.
struct CivilopediaSectionLayout {
	static constexpr bool partial = true;

	embed<CivilopediaEntry> entry;     // 0x000
	uint8_t pad0[4];
	int8_t page;                       // 0x130, the page it opens at, where it has pages (0x131)
	uint8_t paged;                     // 0x131
};
static_assert(offsetof(CivilopediaSectionLayout, page) == 0x130);
static_assert(offsetof(CivilopediaSectionLayout, paged) == 0x131);

struct CivilopediaSection : View<CivilopediaSection, CivilopediaSectionLayout> {
	using View::View;
	CIV3_FIELDS(entry, page, paged)
};

// A record's entry (0x130 bytes): a resource's, government's, building's,
// tech's or unit type's.
struct CivilopediaRecordEntryLayout {
	embed<CivilopediaEntry> entry;     // 0x000
	uint32_t record_at;                // 0x12c, its record, which its page finds again
};
static_assert(offsetof(CivilopediaRecordEntryLayout, record_at) == 0x12c);
static_assert(sizeof(CivilopediaRecordEntryLayout) == 0x130);

struct CivilopediaRecordEntry : View<CivilopediaRecordEntry, CivilopediaRecordEntryLayout> {
	using View::View;
	CIV3_FIELDS(entry, record_at)
};

// A step of the pages' history (0x10 bytes, operator new's).
struct CivilopediaStepLayout {
	uint32_t previous;                 // 0x0
	uint32_t next;                     // 0x4
	int32_t entry;                     // 0x8, or -1
	int32_t page;                      // 0xc
};
static_assert(sizeof(CivilopediaStepLayout) == 0x10);

struct CivilopediaStep : View<CivilopediaStep, CivilopediaStepLayout> {
	using View::View;
	CIV3_FIELDS(previous, next, entry, page)
};

// The form, as far as the hand-written methods read it. A page's links
// are its surface's (Surface's link_count, spots and targets), each
// target an entry's place.
struct CivilopediaLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint8_t pad0[0x2d2c - 0x574];
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	uint32_t fonts[7];                 // 0x2d2c
	uint8_t pad1[0x2ea8 - 0x2d48];
	// The boxes of one to four advances, of those a tech requires and of
	// those it allows: (4 - count) * 2, and the next.
	embed<Sprite> advance_boxes[8];    // 0x2ea8
	embed<Sprite> bars[17];            // 0x3008, the heading's, by the entry's kind
	uint8_t pad2[0x360c - 0x32f4];
	int32_t current;                   // 0x360c, the entry shown, or -1
	uint8_t pad3[0x3618 - 0x3610];
	uint32_t links[0x10];              // 0x3618, by kind: a table of the kind's entries' places by record, -1 for none
	uint8_t pad4[0x6628 - 0x3658];
	gaddr<CivilopediaStep> step;       // 0x6628, the history's step it is at
	uint8_t pad5[0x68e4 - 0x662c];
	uint8_t opened;                    // 0x68e4, whether it opened before, which a turn of the page sounds
	uint8_t page_scrolled;             // 0x68e5, the page shown has set its scroll bars and where it is scrolled to
	uint8_t pad6[0x9068 - 0x68e6];
	// The first row and column that a tech's page shows of what it
	// allows, which its scroll bars (civilopedia_text_scroll and
	// civilopedia_list_scroll) move.
	int32_t row;                       // 0x9068
	int32_t column;                    // 0x906c
	int32_t count;                     // 0x9070, the entries'
	char texts[0x104];                 // 0x9074, the path of the file read
	uint32_t entries;                  // 0x9178, an array of pointers to them
};
static_assert(offsetof(CivilopediaLayout, fonts) == 0x2d2c);
static_assert(offsetof(CivilopediaLayout, advance_boxes) == 0x2ea8);
static_assert(offsetof(CivilopediaLayout, bars) == 0x3008);
static_assert(offsetof(CivilopediaLayout, current) == 0x360c);
static_assert(offsetof(CivilopediaLayout, links) == 0x3618);
static_assert(offsetof(CivilopediaLayout, step) == 0x6628);
static_assert(offsetof(CivilopediaLayout, opened) == 0x68e4);
static_assert(offsetof(CivilopediaLayout, page_scrolled) == 0x68e5);
static_assert(offsetof(CivilopediaLayout, row) == 0x9068);
static_assert(offsetof(CivilopediaLayout, column) == 0x906c);
static_assert(offsetof(CivilopediaLayout, count) == 0x9070);
static_assert(offsetof(CivilopediaLayout, texts) == 0x9074);
static_assert(offsetof(CivilopediaLayout, entries) == 0x9178);

struct Civilopedia : View<Civilopedia, CivilopediaLayout> {
	using View::View;
	CIV3_FIELDS(form, fonts, advance_boxes, bars, current, links, step, opened, page_scrolled, row, column, count,
	            texts, entries)

	CivilopediaEntry entry(int32_t i) const {
		return {mem, rc::rd32(mem, entries().get() + static_cast<uint32_t>(i) * 4)};
	}
	// The place of a kind's entry of the record `index`, or -1.
	int32_t link(int32_t kind, int32_t index) const {
		return static_cast<int32_t>(
		    rc::rd32(mem, links()[static_cast<uint32_t>(kind)] + static_cast<uint32_t>(index) * 4));
	}
	// Its vtable's slot that redraws it.
	static constexpr uint32_t refresh_slot = 0x124;
};

namespace ui {

// The entry of a kind's `index`th item (0x004cbba0), which
// the game's texts link to: the kind's table (0x3618) read at `index`.
int32_t civilopedia_link(rc::Cpu& c, Civilopedia self, int32_t index, int32_t kind);

// The Civilopedia opened at the entry whose key is `key` (0x004cbe10,
// C3X's Civilopedia_open), or at none (-1) where no entry has
// it: civilopedia_show_entry with `remember`.
void civilopedia_open(rc::Cpu& c, Civilopedia self, uint32_t key, uint8_t remember);

// The Civilopedia at entry `index` (0x004cbc20): the page
// shown left; the entry made current where 0 <= index <= count (one past
// the last passes too), its "more" cleared and, for the game concepts
// (kinds 0xd to 0xf) with pages, its page kept, else none (-1). A form
// not shown starts its history at it and opens (civilopedia_show); one
// shown, where `remember`, drops the history after its step and adds one
// for a new entry; then it turns the page (sound 0x1a, but on its first)
// and redraws.
void civilopedia_show_entry(rc::Cpu& c, Civilopedia self, int32_t index, uint8_t remember);

// The Civilopedia opened (0x004ccf10): its fonts; the art of
// art\civilopedia cut (the pages' cover-ups into globals, its eight
// backgrounds, the sections' 17 bars, the arrows, the description box's
// three parts and the advances' eight boxes); its window made in the
// middle of the screen, its close and three arrow buttons and its two
// scroll bars; then opened (sound 0x15) and run.
void civilopedia_show(rc::Cpu& c, Civilopedia self);

// The Civilopedia's entries read (0x004c9930), once a session
// where `keep` and the two files (`texts`, Text\Civilopedia.txt's, and
// `icons`, as the scenario resolves them) are those read before: the old
// entries freed; the game concepts' keys (GAME_CONCEPTS_KEYS) listed; the
// tables of each kind's records' entries made; then the entries: the 17
// sections' heads, the concepts (each from Text\Civilopedia.txt where the
// scenario's file has not its section), the techs, buildings, goods, unit
// types (but those that are another's, which share its entry), worker
// jobs (and one more), terrains (and those up to 17), governments and
// civilizations (but the barbarians), each the invalid entry ("INVALID")
// where its key is empty. Sorted, each kind's table of them filled, their
// icons' two lines read (#ICON_<key>), and each set up.
void civilopedia_read(rc::Cpu& c, Civilopedia self, uint32_t texts, uint32_t icons, uint8_t keep);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_link, civilopedia_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_open, civilopedia_open);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_show_entry, civilopedia_show_entry);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_show, civilopedia_show);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_read, civilopedia_read);
