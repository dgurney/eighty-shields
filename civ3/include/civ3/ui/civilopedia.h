// The Civilopedia (C3X's Civilopedia_Form): the global form civilopedia, its
// entries read from Text\Civilopedia.txt and the pages it shows of them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/view.h"

namespace civ3 {

// One of the entries an entry's page links to, a node of the heap's, as far
// as the hand-written methods read it.
struct CivilopediaLinkLayout {
	static constexpr bool partial = true;

	uint32_t unknown_0;                // 0x0
	uint32_t next;                     // 0x4, or null
	int32_t entry;                     // 0x8, the linked entry's place among the form's
};
static_assert(offsetof(CivilopediaLinkLayout, next) == 0x4);
static_assert(offsetof(CivilopediaLinkLayout, entry) == 0x8);

struct CivilopediaLink : View<CivilopediaLink, CivilopediaLinkLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, next, entry)
};

// An entry (C3X's Civilopedia_Article), the part every class of them has:
// 0x12c bytes. A class's own fields follow it.
struct CivilopediaEntryLayout {
	uint32_t vtable;                   // 0x000, CivilopediaEntry's slots
	char name[0x40];                   // 0x004
	char key[0x40];                    // 0x044, e.g. "PRTO_Warrior"
	// Its two pictures' paths (#ICON_<key>'s second and first lines), empty
	// for the class's own or none.
	char small_icon[0x40];             // 0x084
	char large_icon[0x40];             // 0x0c4
	// Whether its second page is shown: its description, or for a concept
	// and a civilization the rest of its text.
	uint8_t shown_more;                // 0x104
	uint8_t pad0[3];
	int32_t index;                     // 0x108, its place among the form's entries
	int32_t kind;                      // 0x10c, Kind
	int32_t record;                    // 0x110, its record's index, a section's number, or -1
	// Its texts' paragraphs, each an array of the heap's strings, read as
	// its page is first drawn (-1 until then): #DESC_<key>'s and #<key>'s.
	uint32_t description;              // 0x114
	int32_t description_count;         // 0x118
	uint32_t text;                     // 0x11c
	int32_t text_count;                // 0x120
	gaddr<CivilopediaLink> links;      // 0x124, the entries its page links to, by kind (civilopedia_entry_sort_links)
	uint32_t unknown_128;              // 0x128, 0 from the constructors
};
static_assert(offsetof(CivilopediaEntryLayout, key) == 0x044);
static_assert(offsetof(CivilopediaEntryLayout, small_icon) == 0x084);
static_assert(offsetof(CivilopediaEntryLayout, large_icon) == 0x0c4);
static_assert(offsetof(CivilopediaEntryLayout, shown_more) == 0x104);
static_assert(offsetof(CivilopediaEntryLayout, index) == 0x108);
static_assert(offsetof(CivilopediaEntryLayout, kind) == 0x10c);
static_assert(offsetof(CivilopediaEntryLayout, record) == 0x110);
static_assert(offsetof(CivilopediaEntryLayout, description) == 0x114);
static_assert(offsetof(CivilopediaEntryLayout, text) == 0x11c);
static_assert(offsetof(CivilopediaEntryLayout, links) == 0x124);
static_assert(sizeof(CivilopediaEntryLayout) == 0x12c);

struct CivilopediaEntry : View<CivilopediaEntry, CivilopediaEntryLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, key, small_icon, large_icon, shown_more, index, kind, record, description, description_count,
	            text, text_count, links, unknown_128)

	// What it is an entry of. The sections' heads are entries too: a
	// section's (which lists its entries), one of the three kinds of
	// resources' (under the resources' section) and the main one's (which
	// lists the sections).
	enum Kind : int32_t {
		concept_kind = 0x0,
		bonus_resource = 0x1,
		luxury_resource = 0x2,
		strategic_resource = 0x3,
		government = 0x4,
		improvement = 0x5,
		tech = 0x6,
		worker_job = 0x7,
		terrain = 0x8,
		unit = 0x9,
		great_wonder = 0xa,
		small_wonder = 0xb,
		civilization = 0xc,
		section = 0xd,
		resource_section = 0xe,
		main_section = 0xf,
		invalid = 0x10,
	};

	// Its vtable's slots, all thiscall: the deleting destructor (flags);
	// its page drawn on the form; its links made, as the entries are read
	// (nothing, for the classes without); its large picture at (x, y) of
	// the form and its small one at (x, y) of `form`; and its page left,
	// before another opens.
	enum Slot : uint32_t {
		delete_slot = 0x0,
		draw_slot = 0x4,
		link_slot = 0x8,
		large_icon_slot = 0xc,
		small_icon_slot = 0x10,
		leave_slot = 0x14,
	};

	bool is_section() const { return kind() == section || kind() == resource_section || kind() == main_section; }
};

// A step of the pages' history (0x10 bytes, operator new's).
struct CivilopediaStepLayout {
	uint32_t previous;                 // 0x0
	uint32_t next;                     // 0x4
	int32_t entry;                     // 0x8, or -1
	int32_t page;                      // 0xc, the letter a section's list was at, or 0
};
static_assert(sizeof(CivilopediaStepLayout) == 0x10);

struct CivilopediaStep : View<CivilopediaStep, CivilopediaStepLayout> {
	using View::View;
	CIV3_FIELDS(previous, next, entry, page)
};

// The form (constructor civilopedia_construct), 0x917c bytes.
struct CivilopediaLayout {
	embed<Form> form;                  // 0x0000
	char icons_path[0x104];            // 0x0574, the icons' file it read last (civilopedia_read)
	uint8_t popup[0x2d2c - 0x678];     // 0x0678, a popup of its own, which nothing shows [guess]
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	uint32_t fonts[7];                 // 0x2d2c
	// Its art (civilopedia_show): the backgrounds of its eight looks, the
	// advances' eight boxes, the sections' bars by an entry's kind (the last
	// the invalid entry's), the history's arrows forward and back and the
	// description button's pictures, three each (normal, lit, pressed), and
	// the back, next and up arrows'.
	embed<Sprite> backgrounds[8];      // 0x2d48
	embed<Sprite> boxes[8];            // 0x2ea8
	embed<Sprite> bars[17];            // 0x3008
	embed<Sprite> forward_arrows[3];   // 0x32f4
	embed<Sprite> backward_arrows[3];  // 0x3378
	embed<Sprite> more_pictures[3];    // 0x33fc
	embed<Sprite> back_arrows[3];      // 0x3480
	embed<Sprite> next_arrows[3];      // 0x3504
	embed<Sprite> up_arrows[3];        // 0x3588
	int32_t current;                   // 0x360c, the entry shown, or -1
	int8_t hover_letter;               // 0x3610, the letter of its alphabet the pointer is on, or -1
	uint8_t pad0[3];
	int32_t hover;                     // 0x3614, what the pointer was last on: a link's region or -1, or over the alphabet a pixel
	// By kind (up to `section`, which has the sections' heads by number):
	// a table of the kind's records' entries, -1 for none.
	uint32_t links[0x11];              // 0x3618
	// Its buttons: close (0), up (3), next (1) and back (2) among the
	// kind's entries, forward (4) and backward (5) in the history, and the
	// entry's second page (6).
	embed<Button> close_button;        // 0x365c
	embed<Button> up_button;           // 0x3d30
	embed<Button> next_button;         // 0x4404
	embed<Button> back_button;         // 0x4ad8
	embed<Button> forward_button;      // 0x51ac
	embed<Button> backward_button;     // 0x5880
	embed<Button> more_button;         // 0x5f54
	gaddr<CivilopediaStep> step;       // 0x6628, the history's step it is at
	embed<Surface> hit_surface;        // 0x662c, of the screen's size, filled with 0xff as the entries are read
	uint8_t page_sound;                // 0x68e4, whether the next entry shown sounds the page's turn; a button that sounded clears it
	uint8_t pad1[3];
	embed<ScrollBar> text_scroll;      // 0x68e8
	embed<ScrollBar> list_scroll;      // 0x7ca8
	int32_t scroll_positions[2];       // 0x9068, where each scroll bar was moved to
	int32_t count;                     // 0x9070, the entries'
	char texts_path[0x104];            // 0x9074, the texts' file it read last
	uint32_t entries;                  // 0x9178, an array of pointers to them
};
static_assert(offsetof(CivilopediaLayout, icons_path) == 0x574);
static_assert(offsetof(CivilopediaLayout, fonts) == 0x2d2c);
static_assert(offsetof(CivilopediaLayout, backgrounds) == 0x2d48);
static_assert(offsetof(CivilopediaLayout, boxes) == 0x2ea8);
static_assert(offsetof(CivilopediaLayout, bars) == 0x3008);
static_assert(offsetof(CivilopediaLayout, forward_arrows) == 0x32f4);
static_assert(offsetof(CivilopediaLayout, backward_arrows) == 0x3378);
static_assert(offsetof(CivilopediaLayout, more_pictures) == 0x33fc);
static_assert(offsetof(CivilopediaLayout, back_arrows) == 0x3480);
static_assert(offsetof(CivilopediaLayout, next_arrows) == 0x3504);
static_assert(offsetof(CivilopediaLayout, up_arrows) == 0x3588);
static_assert(offsetof(CivilopediaLayout, current) == 0x360c);
static_assert(offsetof(CivilopediaLayout, hover_letter) == 0x3610);
static_assert(offsetof(CivilopediaLayout, hover) == 0x3614);
static_assert(offsetof(CivilopediaLayout, links) == 0x3618);
static_assert(offsetof(CivilopediaLayout, close_button) == 0x365c);
static_assert(offsetof(CivilopediaLayout, up_button) == 0x3d30);
static_assert(offsetof(CivilopediaLayout, next_button) == 0x4404);
static_assert(offsetof(CivilopediaLayout, back_button) == 0x4ad8);
static_assert(offsetof(CivilopediaLayout, forward_button) == 0x51ac);
static_assert(offsetof(CivilopediaLayout, backward_button) == 0x5880);
static_assert(offsetof(CivilopediaLayout, more_button) == 0x5f54);
static_assert(offsetof(CivilopediaLayout, step) == 0x6628);
static_assert(offsetof(CivilopediaLayout, hit_surface) == 0x662c);
static_assert(offsetof(CivilopediaLayout, page_sound) == 0x68e4);
static_assert(offsetof(CivilopediaLayout, text_scroll) == 0x68e8);
static_assert(offsetof(CivilopediaLayout, list_scroll) == 0x7ca8);
static_assert(offsetof(CivilopediaLayout, scroll_positions) == 0x9068);
static_assert(offsetof(CivilopediaLayout, count) == 0x9070);
static_assert(offsetof(CivilopediaLayout, texts_path) == 0x9074);
static_assert(offsetof(CivilopediaLayout, entries) == 0x9178);
static_assert(sizeof(CivilopediaLayout) == 0x917c);

struct Civilopedia : View<Civilopedia, CivilopediaLayout> {
	using View::View;
	CIV3_FIELDS(form, icons_path, fonts, backgrounds, boxes, bars, forward_arrows, backward_arrows, more_pictures,
	            back_arrows, next_arrows, up_arrows, current, hover_letter, hover, links, close_button, up_button,
	            next_button, back_button, forward_button, backward_button, more_button, step, hit_surface, page_sound,
	            text_scroll, list_scroll, scroll_positions, count, texts_path, entries)

	CivilopediaEntry entry(int32_t i) const {
		return {mem, rc::rd32(mem, entries().get() + static_cast<uint32_t>(i) * 4)};
	}
	// The head of section `number` (Section), its place among the entries.
	int32_t section(uint32_t number) const {
		return static_cast<int32_t>(rc::rd32(mem, links()[CivilopediaEntry::section] + number * 4));
	}
	uint32_t surface() const { return addr + Form::surface_at; }

	// The sections, by number.
	enum Section : uint32_t {
		main = 0,
		tribes = 1,
		advances = 2,
		great_wonders = 3,
		small_wonders = 4,
		improvements = 5,
		governments = 6,
		units = 7,
		worker_jobs = 8,
		terrains = 9,
		resources = 10,
		concepts = 11,
		everything = 12,
		bonus_resources = 13,
		luxury_resources = 14,
		strategic_resources = 15,
		all_resources = 16,
	};

	// Its vtable's slots that close its window and redraw it.
	static constexpr uint32_t close_slot = 0x114, refresh_slot = 0x124;
	// Its buttons' ids.
	enum ButtonId : int32_t { close_id, next_id, back_id, up_id, forward_id, backward_id, more_id };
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
// the last passes too), its second page left and, for a section's head
// with a letter chosen, its letter kept, else none (-1). A form
// not shown starts its history at it and opens (civilopedia_show); one
// shown, where `remember`, drops the history after its step and adds one
// for a new entry; then it turns the page (sound 0x1a, unless a button
// sounded) and redraws.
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
// icons' two lines read (#ICON_<key>), their links made and sorted.
void civilopedia_read(rc::Cpu& c, Civilopedia self, uint32_t texts, uint32_t icons, uint8_t keep);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_link, civilopedia_link);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_open, civilopedia_open);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_show_entry, civilopedia_show_entry);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_show, civilopedia_show);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_read, civilopedia_read);
