// The Civilopedia (C3X's Civilopedia_Form; docs/re/interface.md, "The
// Civilopedia"): the global form civilopedia, its entries read from
// Text\Civilopedia.txt and the pages it shows of them.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// An entry, as far as the hand-written methods read it.
struct CivilopediaEntryLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000, its slot 0x14 leaves its page
	uint8_t pad0[0x44 - 0x4];
	char key[0xc0];                    // 0x044, e.g. "PRTO_Warrior"
	uint8_t shown_more;                // 0x104, cleared as it opens [guess: its "more" page]
	uint8_t pad1[0x10c - 0x105];
	int32_t kind;                      // 0x10c, the section it is of; 0xd to 0xf the game concepts [guess]
	uint8_t pad2[0x130 - 0x110];
	int8_t page;                       // 0x130, the page it opens at, where it has pages (0x131)
	uint8_t paged;                     // 0x131
};
static_assert(offsetof(CivilopediaEntryLayout, key) == 0x044);
static_assert(offsetof(CivilopediaEntryLayout, shown_more) == 0x104);
static_assert(offsetof(CivilopediaEntryLayout, kind) == 0x10c);
static_assert(offsetof(CivilopediaEntryLayout, page) == 0x130);
static_assert(offsetof(CivilopediaEntryLayout, paged) == 0x131);

struct CivilopediaEntry : View<CivilopediaEntry, CivilopediaEntryLayout> {
	using View::View;
	CIV3_FIELDS(vtable, key, shown_more, kind, page, paged)

	// Its vtable's slot that leaves its page, before another opens.
	static constexpr uint32_t leave_slot = 0x14;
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
	uint8_t pad0[0x360c - 0x4];
	int32_t current;                   // 0x360c, the entry shown, or -1
	uint8_t pad1[0x3618 - 0x3610];
	uint32_t links[0x10];              // 0x3618, by kind: a table of the kind's entries' indices [guess: count]
	uint8_t pad2[0x6628 - 0x3658];
	gaddr<CivilopediaStep> step;       // 0x6628, the history's step it is at
	uint8_t pad3[0x68e4 - 0x662c];
	uint8_t opened;                    // 0x68e4, whether it opened before, which a turn of the page sounds
	uint8_t pad4[0x9070 - 0x68e5];
	int32_t count;                     // 0x9070, the entries'
	uint8_t pad5[0x9178 - 0x9074];
	uint32_t entries;                  // 0x9178, an array of pointers to them
};
static_assert(offsetof(CivilopediaLayout, current) == 0x360c);
static_assert(offsetof(CivilopediaLayout, links) == 0x3618);
static_assert(offsetof(CivilopediaLayout, step) == 0x6628);
static_assert(offsetof(CivilopediaLayout, opened) == 0x68e4);
static_assert(offsetof(CivilopediaLayout, count) == 0x9070);
static_assert(offsetof(CivilopediaLayout, entries) == 0x9178);

struct Civilopedia : View<Civilopedia, CivilopediaLayout> {
	using View::View;
	CIV3_FIELDS(vtable, current, links, step, opened, count, entries)

	CivilopediaEntry entry(int32_t i) const {
		return {mem, rc::rd32(mem, entries().get() + static_cast<uint32_t>(i) * 4)};
	}
	// Its vtable's slot that redraws it.
	static constexpr uint32_t refresh_slot = 0x124;
};

namespace ui {

// The entry of a kind's `index`th item (0x004d3be0 / 0x004cbba0), which
// the game's texts link to: the kind's table (0x3618) read at `index`.
int32_t civilopedia_link(rc::Cpu& c, Civilopedia self, int32_t index, int32_t kind);

// The Civilopedia opened at the entry whose key is `key` (0x004d3e50 /
// 0x004cbe10, C3X's Civilopedia_open), or at none (-1) where no entry has
// it: civilopedia_show_entry with `remember`.
void civilopedia_open(rc::Cpu& c, Civilopedia self, uint32_t key, uint8_t remember);

// The Civilopedia at entry `index` (0x004d3c60 / 0x004cbc20): the page
// shown left; the entry made current where 0 <= index <= count (one past
// the last passes too), its "more" cleared and, for the game concepts
// (kinds 0xd to 0xf) with pages, its page kept, else none (-1). A form
// not shown starts its history at it and opens (civilopedia_show); one
// shown, where `remember`, drops the history after its step and adds one
// for a new entry; then it turns the page (sound 0x1a, but on its first)
// and redraws.
void civilopedia_show_entry(rc::Cpu& c, Civilopedia self, int32_t index, uint8_t remember);

// The Civilopedia opened (0x004d4fb0 / 0x004ccf10): its fonts; the art of
// art\civilopedia cut (the pages' cover-ups into globals, its eight
// backgrounds, the sections' 17 bars, the arrows, the description box's
// three parts and the advances' eight boxes); its window made in the
// middle of the screen, its close and three arrow buttons and its two
// scroll bars; then opened (sound 0x15) and run.
void civilopedia_show(rc::Cpu& c, Civilopedia self);

// The Civilopedia's entries read (0x004d1590 / 0x004c9930), once a session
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
