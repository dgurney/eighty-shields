// The Civilopedia (C3X's Civilopedia_Form): the global form civilopedia, its
// entries read from Text\Civilopedia.txt and the pages it shows of them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// An entry of another's "allows" list (0x10 bytes, operator new's; the
// bytes at 0 and 0xc are never set).
struct CivilopediaAllowedLayout {
	uint32_t unset_0;                  // 0x0
	gaddr<struct CivilopediaAllowed> next; // 0x4
	int32_t entry;                     // 0x8, the allowed entry's place
	uint32_t unset_c;                  // 0xc
};
static_assert(sizeof(CivilopediaAllowedLayout) == 0x10);

struct CivilopediaAllowed : View<CivilopediaAllowed, CivilopediaAllowedLayout> {
	using View::View;
	CIV3_FIELDS(unset_0, next, entry, unset_c)
};

// An entry, as far as the hand-written methods read it: what its classes
// share. A record's entry holds its record after it (0x12c).
struct CivilopediaEntryLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000, the slots below
	char name[0x40];                   // 0x004
	char key[0x40];                    // 0x044, e.g. "PRTO_Warrior"
	char small_icon[0x40];             // 0x084, its pictures' files, each empty for none
	char large_icon[0x40];             // 0x0c4
	uint8_t shown_more;                // 0x104, whether it shows its description, cleared as it opens
	uint8_t pad1[0x108 - 0x105];
	int32_t place;                     // 0x108, its index among the form's entries
	int32_t kind;                      // 0x10c, a record's Civilopedia::Kind; 0xd to 0xf the game concepts [guess]
	int32_t record;                    // 0x110, the index of the record it is of
	// Its description (the text's section DESC_<key>) and its text (the
	// key's), each an array of its paragraphs and their count, -1 until read.
	uint32_t description;              // 0x114
	int32_t description_count;         // 0x118
	uint32_t text;                     // 0x11c
	int32_t text_count;                // 0x120
	gaddr<CivilopediaAllowed> allows;  // 0x124, the entries that need it, the last linked first
	int32_t allows_count;              // 0x128
	uint32_t record_at;                // 0x12c, a record's entry's record
	int8_t page;                       // 0x130, the page it opens at, where it has pages (0x131)
	uint8_t paged;                     // 0x131
};
static_assert(offsetof(CivilopediaEntryLayout, name) == 0x004);
static_assert(offsetof(CivilopediaEntryLayout, key) == 0x044);
static_assert(offsetof(CivilopediaEntryLayout, small_icon) == 0x084);
static_assert(offsetof(CivilopediaEntryLayout, large_icon) == 0x0c4);
static_assert(offsetof(CivilopediaEntryLayout, shown_more) == 0x104);
static_assert(offsetof(CivilopediaEntryLayout, place) == 0x108);
static_assert(offsetof(CivilopediaEntryLayout, kind) == 0x10c);
static_assert(offsetof(CivilopediaEntryLayout, record) == 0x110);
static_assert(offsetof(CivilopediaEntryLayout, description) == 0x114);
static_assert(offsetof(CivilopediaEntryLayout, description_count) == 0x118);
static_assert(offsetof(CivilopediaEntryLayout, text) == 0x11c);
static_assert(offsetof(CivilopediaEntryLayout, text_count) == 0x120);
static_assert(offsetof(CivilopediaEntryLayout, allows) == 0x124);
static_assert(offsetof(CivilopediaEntryLayout, allows_count) == 0x128);
static_assert(offsetof(CivilopediaEntryLayout, record_at) == 0x12c);
static_assert(offsetof(CivilopediaEntryLayout, page) == 0x130);
static_assert(offsetof(CivilopediaEntryLayout, paged) == 0x131);

struct CivilopediaEntry : View<CivilopediaEntry, CivilopediaEntryLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, key, small_icon, large_icon, shown_more, place, kind, record, description,
	            description_count, text, text_count, allows, allows_count, record_at, page, paged)

	// Its vtable's slots: the deleting destructor (flags); its page drawn; it
	// added to the "allows" lists of what it needs; its large picture drawn
	// on the form at (x, y) and its small one on a window (x, y, window);
	// and its page left, before another opens.
	enum Slot : uint32_t {
		delete_slot = 0x00,
		draw_page_slot = 0x04,
		link_requirements_slot = 0x08,
		draw_large_icon_slot = 0x0c,
		draw_small_icon_slot = 0x10,
		leave_slot = 0x14,
	};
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

// The form, as far as the hand-written methods read it.
struct CivilopediaLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0x2d2c - 0x4];
	uint32_t fonts[7];                 // 0x2d2c, of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2 and 4
	uint8_t pad1[0x3008 - 0x2d48];
	embed<Sprite> bars[17];            // 0x3008, the sections' title bars, by an entry's kind
	uint8_t pad2[0x360c - 0x32f4];
	int32_t current;                   // 0x360c, the entry shown, or -1
	uint8_t pad3[0x3618 - 0x3610];
	uint32_t links[0x10];              // 0x3618, by kind: a table of the kind's entries' indices [guess: count]
	uint8_t pad4[0x6628 - 0x3658];
	gaddr<CivilopediaStep> step;       // 0x6628, the history's step it is at
	uint8_t pad5[0x68e4 - 0x662c];
	uint8_t opened;                    // 0x68e4, whether it opened before, which a turn of the page sounds
	uint8_t pad6[0x9070 - 0x68e5];
	int32_t count;                     // 0x9070, the entries'
	char texts_file[0x104];            // 0x9074, the file its texts were read from
	uint32_t entries;                  // 0x9178, an array of pointers to them
};
static_assert(offsetof(CivilopediaLayout, fonts) == 0x2d2c);
static_assert(offsetof(CivilopediaLayout, bars) == 0x3008);
static_assert(offsetof(CivilopediaLayout, current) == 0x360c);
static_assert(offsetof(CivilopediaLayout, links) == 0x3618);
static_assert(offsetof(CivilopediaLayout, step) == 0x6628);
static_assert(offsetof(CivilopediaLayout, opened) == 0x68e4);
static_assert(offsetof(CivilopediaLayout, count) == 0x9070);
static_assert(offsetof(CivilopediaLayout, texts_file) == 0x9074);
static_assert(offsetof(CivilopediaLayout, entries) == 0x9178);

struct Civilopedia : View<Civilopedia, CivilopediaLayout> {
	using View::View;
	CIV3_FIELDS(vtable, fonts, bars, current, links, step, opened, count, texts_file, entries)

	// The fonts by what the pages draw with them: a title's, a heading's and
	// the text's, whose three styles follow it.
	enum Font : uint32_t { title_font = 1, heading_font = 2, text_font = 3 };
	// An entry's kinds, each its table of `links`: the three of the
	// resources, the governments', the buildings' three, the techs' and the
	// unit types'.
	enum Kind : int32_t {
		bonus_resource = 1,
		luxury_resource = 2,
		strategic_resource = 3,
		government = 4,
		improvement = 5,
		tech = 6,
		worker_job = 7,
		unit_type = 9,
		great_wonder = 0xa,
		small_wonder = 0xb,
	};

	CivilopediaEntry entry(int32_t i) const {
		return {mem, rc::rd32(mem, entries().get() + static_cast<uint32_t>(i) * 4)};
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
