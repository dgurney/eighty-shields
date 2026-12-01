// The Civilopedia (C3X's Civilopedia_Form): the global form civilopedia, its
// entries read from Text\Civilopedia.txt and the pages it shows of them.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/by_value.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/classes.h"

namespace civ3 {

// A node of an entry's list of what it allows (0x10 bytes, operator new's,
// which sets nothing else of it).
struct CivilopediaAllowed {
	uint32_t unset_0;                  // 0x0
	struct CivilopediaAllowed* next; // 0x4
	int32_t entry;                     // 0x8, the entry's place among the entries
	uint32_t unset_c;                  // 0xc
	CIV3_FIELDS(next, entry)
};

// An entry (C3X's Civilopedia_Article), the part every class of them has:
// 0x12c bytes. A class's own fields follow it.
struct CivilopediaEntry {
	// The base's destructor does nothing of its own: each class's frees what
	// it holds. Virtual, so that a deleting destructor ends the whole entry.
	virtual ~CivilopediaEntry() = default;
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	FixedString<0x40> name;            // 0x004
	FixedString<0x40> key;             // 0x044, e.g. "PRTO_Warrior"
	// The paths of its pictures (#ICON_<key>'s two lines), each empty for
	// none or the class's own.
	FixedString<0x40> small_picture;   // 0x084
	FixedString<0x40> large_picture;   // 0x0c4
	// Whether its second page is shown: its description, or for a concept
	// and a civilization the rest of its text.
	uint8_t shown_more;                // 0x104
	uint8_t pad0[3];
	int32_t place;                     // 0x108, among the entries, in their order
	int32_t kind;                      // 0x10c, by Kind
	int32_t record;                    // 0x110, its record's index in the scenario, a section's number, or -1
	// Its two texts (#DESC_<key>'s and #<key>'s), each an array of the
	// heap of pointers to its paragraphs, with their count: -1 until its
	// page has read them, and where the file has no such section.
	const char** more_lines; // 0x114
	int32_t more_count;                // 0x118
	const char** lines;    // 0x11c
	int32_t line_count;                // 0x120
	// The entries whose records need this one's, by kind once sorted
	// (CivilopediaEntry::sort_allowed), and their count.
	CivilopediaAllowed* allowed; // 0x124
	int32_t allowed_count;             // 0x128
	CIV3_FIELDS(vtable, name, key, small_picture, large_picture, shown_more, place, kind, record, more_lines,
	            more_count, lines, line_count, allowed, allowed_count)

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

	// (flags): the scalar deleting destructor.
	virtual CivilopediaEntry* delete_entry(uint32_t);
	// Its page drawn on the Civilopedia's surface.
	virtual void draw_page();
	// Itself added to the lists of the entries its record needs.
	virtual void link_entry();
	// (x, y): its large picture drawn on the page.
	virtual void draw_picture(int32_t, int32_t);
	// (x, y, form): its small picture drawn on a form, in a box of 0x24 a side.
	virtual void draw_icon(int32_t, int32_t, Form*);
	// Its page left, before another opens.
	virtual void leave_page();

	bool is_section() const { return kind == section || kind == resource_section || kind == main_section; }

	// An entry's name and its small picture's path (0x004cd720, 0x004cd730).
	char* get_name();
	char* get_small_picture();
	// An entry's links put in the order its page shows them, by the linked
	// entries' kinds (0x004cda00): the techs, governments, small wonders, great
	// wonders, improvements, units, resources and worker jobs, each kind's
	// last first; those of other kinds are dropped.
	void sort_allowed();
	// An entry as another's page shows it (0x004cdc00): its small picture at
	// (x, y) of the form, and its name in the form's small font by `style`: to
	// the picture's right (1, 2), right-aligned under it (3), left-aligned (4),
	// wrapped in 0x5a pixels (5), centred in them (6), or centred under it;
	// styles 3, 4 and 6 cut a name too wide and end it with "...".
	void draw_link(int32_t x, int32_t y, int32_t style);
	// `text` copied into one of the entry's four texts (name, key,
	// small_picture, large_picture), cut to it. The original's strcpy runs a
	// text of 0x40 bytes or more on into the texts after it and the entry's
	// numbers (its kind and record among them), and from 0x110 bytes into its
	// pointers; only hand-edited text files hold texts that long. The callers
	// then cut each at 0x3f, as the original does.
	void copy_text(FixedString<0x40>& field, std::string_view text);
};

// A record's entry (0x130 bytes): a resource's, government's, building's,
// tech's or unit type's.
struct CivilopediaRecordEntry : CivilopediaEntry {
	void* record_at;             // 0x12c, its record (of its kind), which its page finds again
	CIV3_FIELDS(record_at)

	// The fields its class's constructor sets.
	CivilopediaRecordEntry() = default;
	// A tech's, unit type's or government's, as the Civilopedia's reading
	// makes it inline: no texts nor links, of `kind`, its name and key copied
	// whole and cut to their fields, then record `record` at `at`.
	CivilopediaRecordEntry(int32_t kind, int32_t record, void* at, const char* name, const char* key);
};

// A terrain's or a worker job's entry (0x134 bytes), whose record is the
// scenario's, or its own, of the heap, for what the game makes up.
struct CivilopediaMadeEntry : CivilopediaEntry {
	uint8_t made;                      // 0x12c, the record is its own
	uint8_t pad0[3];
	void* record_at;             // 0x130, its record, a terrain's or a worker job's
	CIV3_FIELDS(made, record_at)
};

struct CivilopediaConcept : CivilopediaEntry {
	// A concept's or a civilization's entry (vtable civilopedia_concept_vtable),
	// as the Civilopedia's reading makes it inline: no texts nor links, its
	// name and key copied whole and cut to their fields. A concept's has no
	// record, set last; a civilization's its RACE record, set first.
	CivilopediaConcept(const char* name, const char* key);
	CivilopediaConcept(int32_t civilization, const char* name, const char* key);
	// Its deleting destructor and destructor (0x004ce040, 0x004ce060): its
	// texts and links freed.
	~CivilopediaConcept() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	// Its page (0x004ce140): its kind's bar, its large picture and its name;
	// its texts read where they are not yet; then its text's paragraphs, or its
	// description's where its second page is shown and it has one.
	void draw_page() override;
	void link_entry() override;
	// Its pictures (0x004ce420, 0x004ce570): its own, or the Civilopedia's
	// icon where it has none, read and drawn at (x, y) of the Civilopedia, and
	// the small one in a red square of `form`.
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

struct CivilopediaInvalid : CivilopediaEntry {
	// The entry of what has no text (vtable civilopedia_invalid_vtable), made
	// inline as a concept's is, of its own kind.
	CivilopediaInvalid(const char* name, const char* key);
	// As a concept's (0x004d6d50, 0x004d6d70), but its page (0x004d6e50) shows
	// its text and then its description, and its pictures (0x004d7110,
	// 0x004d7150) are a black square of the Civilopedia and a red one of
	// `form`.
	~CivilopediaInvalid() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

struct CivilopediaGovernment : CivilopediaRecordEntry {
	using CivilopediaRecordEntry::CivilopediaRecordEntry;
	~CivilopediaGovernment() override;
	Vtable class_vtable() const override;
	// A government's (vtable 0x0066af8c): it requires its tech, and shows what
	// it allows as links in a row. Without picture files it shows its tech's
	// pictures, and without a tech the concepts'.
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

struct CivilopediaUnit : CivilopediaRecordEntry {
	using CivilopediaRecordEntry::CivilopediaRecordEntry;
	~CivilopediaUnit() override;
	Vtable class_vtable() const override;
	// A unit type's (vtable 0x0066afa4): it requires its tech and resources (up
	// to the first of the three that is none), and shows its figures, its cost
	// and the type it upgrades to: the first of its upgrades that the screen's
	// player's civilization may build, or the barbarians' where it may not build
	// this one.
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

struct CivilopediaTech : CivilopediaRecordEntry {
	using CivilopediaRecordEntry::CivilopediaRecordEntry;
	~CivilopediaTech() override;
	Vtable class_vtable() const override;
	// A tech's (vtable 0x0066afbc), made inline by the Civilopedia's reading. Its
	// page shows the techs it requires, each a link in the box of as many; the
	// techs it allows likewise (their names, each a link, where they are more
	// than four); itself between them; and a row of links per run of a kind in
	// the rest of what it allows, three rows of four at a time by the form's two
	// scroll bars. The cover-ups go over the rows where it allows techs alone,
	// and over its text where that has nothing to show. Its pictures are the
	// tech's own: the large one tech_picture's, the small one the tech tree's.
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
	// Slot 0x14, its page left: the two scroll bars closed and the rows back at
	// their start.
	void leave_page() override;

	// Its small picture at (x, y) of the page and its name, by style: beside
	// the picture with its cost under it (1) or alone (2), under the picture to
	// its right (3) or its left (4), cut with an ellipsis where it is wider than
	// 0x82, on one line of that width (5), which is all its page asks for, or
	// centred.
	void draw_link(int32_t x, int32_t y, int32_t style);
};

// A resource's (vtable 0x0066b01c): it requires its tech, shows its tile
// bonus, and lists what it allows by kind in the text, the buildings that
// are spaceship parts as one link to the spaceship's concept.
struct CivilopediaGood : CivilopediaRecordEntry {
	// Its constructor (0x004ce710), of the GOOD record's index: the kind is
	// the record's (a luxury's 2, a strategic one's 3, else 1), the name and
	// key its, cut to 0x3f bytes.
	explicit CivilopediaGood(int32_t record);
	~CivilopediaGood() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

// A building's (vtable 0x0066b034): it requires its tech, building,
// resources (up to the first of the two that is none) and government, and
// shows its government, cost, maintenance, culture and the tech that makes
// it obsolete.
struct CivilopediaBuilding : CivilopediaRecordEntry {
	// Its constructor (0x004d04e0), of the BLDG record's index: the kind is a
	// great wonder's (0xa), a small wonder's (0xb) or an improvement's (5).
	explicit CivilopediaBuilding(int32_t record);
	~CivilopediaBuilding() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

// A terrain's (vtable 0x0066b04c): its page shows its movement cost and
// defensive bonus, its yield of food, shields and commerce, each number by
// its icon, and the bonuses of irrigation, mining and roads.
struct CivilopediaTerrain : CivilopediaMadeEntry {
	// Of the TERR record's index, the entry's name the terrain's
	// (terrain_name); or, where `made`, an index past the scenario's, for a
	// record of its own: a river (0, 0 and 1 of food, shields and commerce),
	// grassland with one more shield, or the coast with one more food, each
	// with the bonuses, defence and movement of its terrain, clamped as a
	// record's are. One further past has a record as constructed and no name.
	CivilopediaTerrain(int32_t index, uint8_t made);
	// Its texts freed, its own record ended and freed, then its links.
	~CivilopediaTerrain() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

// A worker job's (vtable 0x0066b064): it requires its tech and resources (up
// to the first of the two that is none), and shows its turns.
struct CivilopediaWorkerJob : CivilopediaMadeEntry {
	// Of the TFRM record's index; or, where `made`, the index past the
	// scenario's, for a record of its own as constructed: "Build Colony",
	// under TFRM_Build_Colony.
	CivilopediaWorkerJob(int32_t index, uint8_t made);
	// Its texts and links freed, then its own record.
	~CivilopediaWorkerJob() override;
	Vtable class_vtable() const override;
	CivilopediaEntry* delete_entry(uint32_t) override;
	void draw_page() override;
	void link_entry() override;
	void draw_picture(int32_t, int32_t) override;
	void draw_icon(int32_t, int32_t, Form*) override;
};

// A step of the pages' history (0x10 bytes, operator new's).
struct CivilopediaStep {
	struct CivilopediaStep* previous; // 0x0
	struct CivilopediaStep* next; // 0x4
	int32_t entry;                     // 0x8, or -1
	int32_t page;                      // 0xc, the letter a section's list was at, or 0
	CIV3_FIELDS(previous, next, entry, page)
};

// The form, 0x917c bytes.
struct Civilopedia : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	// Slot 0x6c: the pointer moved: the letter it is on lit (with a sound), or
	// the hand's cursor over a link of the page's text.
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t follow_number_link(uint32_t, int32_t) override;
	// Slots 0x164 and 0x160: a link of the page's text followed, by an entry's
	// key (none shown where no entry has it) and by its place. 0.
	uint32_t follow_name_link(uint32_t, const char*) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	// Slot 0xe8: a scroll bar moved: its position kept, the form redrawn.
	uint32_t scroll_moved(int32_t, int32_t) override;
	// Slot 0x8c: a key. Escape closes it; left and right (and 4 and 6 of the
	// number pad) go back and forward in the history; up (and 8) goes up. 1.
	uint32_t key_down(uint32_t, int32_t) override;
	// Slot 0x58: its own drawing. Its background (by the shown entry's kind,
	// the first on a second page), its title, its alphabet, its buttons (the
	// arrows lit only where they lead somewhere), and the entry's page with the
	// button of its second page where it has a description; "Invalid Entry"
	// for none shown.
	void paint() override;
	void delete_owned(uint32_t) override;
	FixedString<0x104> icons;          // 0x0574, the path of the icons' file read (Civilopedia::read)
	GamePopup popup;     // 0x0678, a popup of its own, which nothing shows [guess]
	// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1, 2
	// and 4.
	DrawingFont* fonts[7];       // 0x2d2c
	// Its art (Civilopedia::show): the backgrounds of its eight looks; the
	// boxes of one to four advances, of those a tech requires and of those
	// it allows ((4 - count) * 2, and the next); the heading's bars, by the
	// entry's kind; the history's arrows forward and back and the second
	// page's button's pictures, three each (normal, lit, pressed), and the
	// back, next and up arrows'.
	Sprite backgrounds[8];      // 0x2d48
	Sprite advance_boxes[8];    // 0x2ea8
	Sprite bars[17];            // 0x3008
	Sprite forward_arrows[3];   // 0x32f4
	Sprite backward_arrows[3];  // 0x3378
	Sprite more_pictures[3];    // 0x33fc
	Sprite back_arrows[3];      // 0x3480
	Sprite next_arrows[3];      // 0x3504
	Sprite up_arrows[3];        // 0x3588
	int32_t current;                   // 0x360c, the entry shown, or -1
	int8_t hover_letter;               // 0x3610, the letter of its alphabet the pointer is on, or -1
	uint8_t pad0[3];
	int32_t hover;                     // 0x3614, what the pointer was last on: a link's region or -1, or over the alphabet a pixel
	// By kind (up to `section`, which has the sections' heads by number):
	// a table of the kind's entries' places by record, -1 for none.
	int32_t* links[0x11];              // 0x3618
	// Its buttons: close (0), up (3), next (1) and back (2) among the
	// kind's entries, forward (4) and backward (5) in the history, and the
	// entry's second page (6).
	Button close_button;        // 0x365c
	Button up_button;           // 0x3d30
	Button next_button;         // 0x4404
	Button back_button;         // 0x4ad8
	Button forward_button;      // 0x51ac
	Button backward_button;     // 0x5880
	Button more_button;         // 0x5f54
	CivilopediaStep* step;       // 0x6628, the history's step it is at
	Surface hit_surface;        // 0x662c, of the screen's size, filled with 0xff as the entries are read
	uint8_t page_sound;                // 0x68e4, whether the next entry shown sounds the page's turn; a button that sounded clears it
	uint8_t page_scrolled;             // 0x68e5, the page shown has set its scroll bars and where it is scrolled to
	uint8_t pad1[2];
	// The scroll bars of what a tech's page shows that it allows, down and
	// across, and the first row and column shown, which they move.
	ScrollBar row_scroll;       // 0x68e8
	ScrollBar column_scroll;    // 0x7ca8
	int32_t row;                       // 0x9068
	int32_t column;                    // 0x906c
	int32_t count;                     // 0x9070, the entries'
	FixedString<0x104> texts;          // 0x9074, the path of the file read
	CivilopediaEntry** entries; // 0x9178, an array of pointers to them
	CIV3_FIELDS(icons, fonts, backgrounds, advance_boxes, bars, forward_arrows, backward_arrows, more_pictures,
	            back_arrows, next_arrows, up_arrows, current, hover_letter, hover, links, close_button, up_button,
	            next_button, back_button, forward_button, backward_button, more_button, step, hit_surface, page_sound,
	            page_scrolled, row_scroll, column_scroll, row, column, count, texts, entries)

	CivilopediaEntry* entry(int32_t i) const {
		return entries[i];
	}
	// The place of a kind's entry of the record `index`, or -1.
	int32_t link(int32_t kind, int32_t index) const {
		return links[kind][index];
	}
	// The place of the head of section `number` (Section).
	int32_t section(uint32_t number) const { return link(CivilopediaEntry::section, static_cast<int32_t>(number)); }
	Surface* surface() { return this; }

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

	// The next entry of the shown one's kind, around from the last to the
	// first (0x004cbe90); the main section for none shown, and nothing from
	// the main section.
	void next();
	// The section the shown entry is of (0x004cbf00): an entry's section's
	// head, a resources' head's resources, and from a head, none shown or an
	// invalid entry the main section or the index.
	void up();
	// Its alphabet drawn (0x004cc600): 26 letters, four in a row, the one the
	// pointer is on lit, and the shown entry's (a head's list's chosen row's)
	// marked.
	void draw_alphabet();
	// Slot 0x74: a click. On a letter of the alphabet: the shown entry's
	// section's head (the head itself, for one) opened at the letter. Off it,
	// the lit letter put out.
	void click(int32_t x, int32_t y);
	// The Civilopedia closed (0x004cd590): its buttons hidden, its art and the
	// history freed, its scroll bars reset, its window closed and the shown
	// entry's page left.
	void close_civilopedia();
	// Its constructor and destructor (0x004d71c0, 0x004d73f0), its deleting
	// destructor (slot 0, 0x004d77c0) and that of its surface's vtable
	// (civilopedia_surface_vtable's slot 0xc, 0x004d73e0).
	Civilopedia();
	~Civilopedia();
	// The entry of a kind's `index`th item (0x004cbba0), which
	// the game's texts link to: the kind's table (0x3618) read at `index`.
	int32_t linked_entry(int32_t index, int32_t kind);
	// The record (0x004cbbf0) and the kind (0x004cbbc0) of the entry a link
	// names, -1 for a link below 0 or past the count; a link of the count
	// passes, reading the pointer after the last.
	int32_t link_record(int32_t link);
	int32_t link_kind(int32_t link);
	// The place of the entry of a kind (CivilopediaEntry::kind) whose name is
	// `name` (0x004cbb20), -1 for none.
	int32_t find(const char* name, int32_t kind);
	// Its entries freed, and the tables of links of the first sixteen kinds.
	void clear();
	// The index of the entry of `key`, or -1.
	int32_t find_key(const char* key);
	// The Civilopedia opened (0x004ccf10): its fonts; the art of
	// art\civilopedia cut (the pages' cover-ups into globals, its eight
	// backgrounds, the sections' 17 bars, the arrows, the description box's
	// three parts and the advances' eight boxes); its window made in the
	// middle of the screen, its close and three arrow buttons and its two
	// scroll bars; then opened (sound 0x15) and run.
	void show();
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
	// icons' two lines read (#ICON_<key>), and each added to the lists of
	// what its record needs, which are then sorted.
	void read(const char* texts, const char* icons, uint8_t keep);

	// The Civilopedia opened at the entry whose key is `key` (0x004cbe10,
	// C3X's Civilopedia_open), or at none (-1) where no entry has
	// it: show_entry with `remember`.
	void open_entry(const char* key, uint8_t remember);
	// The Civilopedia at entry `index` (0x004cbc20): the page
	// shown left; the entry made current where 0 <= index <= count (one past
	// the last passes too), its second page left and, for a section's head
	// with a letter chosen, its letter kept, else none (-1). A form
	// not shown starts its history at it and opens (Civilopedia::show); one
	// shown, where `remember`, drops the history after its step and adds one
	// for a new entry; then it turns the page (sound 0x1a, unless a button
	// sounded) and redraws.
	void show_entry(int32_t index, uint8_t remember);
	// Slot 0xd4: a button (Civilopedia::ButtonId), each with its sound.
	void button(int32_t id);
};

namespace ui {

// The entries' order (qsort's comparison, of two places in the entries'
// array): by their names, German letters spelt out, raised and without a
// leading "THE ", then by their keys raised.
int32_t civilopedia_compare(const void* a, const void* b);

} // namespace ui
} // namespace civ3

