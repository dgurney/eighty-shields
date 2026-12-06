//! The Civilopedia (C3X's Civilopedia_Form), the global form civilopedia,
//! its entries read from Text\Civilopedia.txt and the pages it shows of
//! them.
//!
//! An entry is a value of the entries' array (`Civilopedia::entries`), its
//! base (`CivilopediaEntry`) and its class's fields in one of `Entry`'s
//! variants, one per original class: the original's array of pointers to heap
//! objects, whose virtual slots match the variant
//! (`civilopedia::entry_classes`).

pub mod civilopedia;
pub mod civilopedia_buildings;
pub mod civilopedia_classes;
pub mod civilopedia_entry;
pub mod civilopedia_form;
pub mod civilopedia_goods;
pub mod civilopedia_governments;
pub mod civilopedia_section;
pub mod civilopedia_techs;
pub mod civilopedia_terrains;
pub mod civilopedia_units;
pub mod civilopedia_worker_jobs;
pub mod entry_classes;
#[cfg(test)]
mod tests_cpp;

use civ3_base::{Fields, FixedString, Handle, Vtable};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::biq::terrain::Terrain;
use civ3_game::biq::worker_job::WorkerJob;
use civ3_game::list_classes::NodeStore;

use crate::civilopedia_section::CivilopediaSection;
use crate::controls::Button;
use crate::engine::form::Form;
use crate::popup::GamePopup;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// A node of an entry's list of what it allows (0x10 bytes, operator new's,
/// which sets nothing else of it).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CivilopediaAllowed {
	#[hash(skip)]
	pub unset_0: u32,
	/// 0x4
	#[hash(skip)]
	pub next: Option<Box<CivilopediaAllowed>>,
	/// 0x8, the entry's place among the entries
	pub entry: i32,
	/// 0xc
	#[hash(skip)]
	pub unset_c: u32,
}

/// The record an entry's `record_at` points to: the scenario's of the
/// entry's kind at its index, or a terrain's or a worker job's of the
/// entry's own, of the heap, for what the game makes up.
#[derive(Clone, Default)]
pub enum RecordAt {
	#[default]
	None,
	Scenario(i32),
	Terrain(Box<Terrain>),
	WorkerJob(Box<WorkerJob>),
}
civ3_base::pointer_layout!(RecordAt);

impl std::fmt::Debug for RecordAt {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		match self {
			RecordAt::None => write!(f, "None"),
			RecordAt::Scenario(i) => write!(f, "Scenario({i})"),
			RecordAt::Terrain(_) => write!(f, "Terrain(own)"),
			RecordAt::WorkerJob(_) => write!(f, "WorkerJob(own)"),
		}
	}
}

/// An entry (C3X's Civilopedia_Article), the part every class of them has:
/// 0x12c bytes. A class's own fields follow it.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CivilopediaEntry {
	/// Its class's vtable, its identity.
	pub vtable: Vtable,
	/// 0x004
	pub name: FixedString<0x40>,
	/// 0x044, e.g. "PRTO_Warrior"
	pub key: FixedString<0x40>,
	// The paths of its pictures (#ICON_<key>'s two lines), each empty for
	// none or the class's own.
	/// 0x084
	pub small_picture: FixedString<0x40>,
	/// 0x0c4
	pub large_picture: FixedString<0x40>,
	/// 0x104, whether its second page is shown: its description, or for a
	/// concept and a civilization the rest of its text
	pub shown_more: u8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	/// 0x108, among the entries, in their order
	pub place: i32,
	/// 0x10c, by Kind
	pub kind: i32,
	/// 0x110, its record's index in the scenario, a section's number, or -1
	pub record: i32,
	// Its two texts (#DESC_<key>'s and #<key>'s), each an array of the
	// heap of its paragraphs, with their count: -1 until its page has read
	// them, and where the file has no such section.
	/// 0x114
	#[hash(skip)]
	pub more_lines: Option<Vec<Vec<u8>>>,
	/// 0x118
	pub more_count: i32,
	/// 0x11c
	#[hash(skip)]
	pub lines: Option<Vec<Vec<u8>>>,
	/// 0x120
	pub line_count: i32,
	/// 0x124, the entries whose records need this one's, by kind once
	/// sorted (CivilopediaEntry::sort_allowed)
	#[hash(skip)]
	pub allowed: Option<Box<CivilopediaAllowed>>,
	/// 0x128, their count
	pub allowed_count: i32,
}

impl CivilopediaEntry {
	pub const size: u32 = 0x12c;

	// What it is an entry of. The sections' heads are entries too: a
	// section's (which lists its entries), one of the three kinds of
	// resources' (under the resources' section) and the main one's (which
	// lists the sections).
	pub const concept_kind: i32 = 0x0;
	pub const bonus_resource: i32 = 0x1;
	pub const luxury_resource: i32 = 0x2;
	pub const strategic_resource: i32 = 0x3;
	pub const government: i32 = 0x4;
	pub const improvement: i32 = 0x5;
	pub const tech: i32 = 0x6;
	pub const worker_job: i32 = 0x7;
	pub const terrain: i32 = 0x8;
	pub const unit: i32 = 0x9;
	pub const great_wonder: i32 = 0xa;
	pub const small_wonder: i32 = 0xb;
	pub const civilization: i32 = 0xc;
	pub const section: i32 = 0xd;
	pub const resource_section: i32 = 0xe;
	pub const main_section: i32 = 0xf;
	pub const invalid: i32 = 0x10;

	pub fn is_section(&self) -> bool {
		self.kind == Self::section
			|| self.kind == Self::resource_section
			|| self.kind == Self::main_section
	}
}

/// A record's entry (0x130 bytes): a resource's, government's, building's,
/// tech's or unit type's.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CivilopediaRecordEntry {
	pub entry: CivilopediaEntry,
	/// 0x12c, its record (of its kind), which its page finds again
	#[hash(skip)]
	pub record_at: RecordAt,
}

/// A terrain's or a worker job's entry (0x134 bytes), whose record is the
/// scenario's, or its own, of the heap, for what the game makes up.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CivilopediaMadeEntry {
	pub entry: CivilopediaEntry,
	/// 0x12c, the record is its own
	pub made: u8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	/// 0x130, its record, a terrain's or a worker job's
	#[hash(skip)]
	pub record_at: RecordAt,
}

/// An entry of its class, as the entries' array holds it: one variant per
/// original class derived from CivilopediaEntry, each with its class's fields.
#[derive(Clone, Debug)]
pub enum Entry {
	/// A concept's or a civilization's (vtable civilopedia_concept_vtable).
	CivilopediaConcept(CivilopediaEntry),
	/// The entry of what has no text (vtable civilopedia_invalid_vtable).
	CivilopediaInvalid(CivilopediaEntry),
	/// A government's (vtable 0x0066af8c): it requires its tech, and shows
	/// what it allows as links in a row. Without picture files it shows
	/// its tech's pictures, and without a tech the concepts'.
	CivilopediaGovernment(CivilopediaRecordEntry),
	/// A unit type's (vtable 0x0066afa4): it requires its tech and resources
	/// (up to the first of the three that is none), and shows its figures,
	/// its cost and the type it upgrades to: the first of its upgrades that
	/// the screen's player's civilization may build, or the barbarians'
	/// where it may not build this one.
	CivilopediaUnit(CivilopediaRecordEntry),
	/// A tech's (vtable 0x0066afbc), made inline by the Civilopedia's
	/// reading. Its page shows the techs it requires, each a link in the box
	/// of as many; the techs it allows likewise (their names, each a link,
	/// where they are more than four); itself between them; and a row of
	/// links per run of a kind in the rest of what it allows, three rows of
	/// four at a time by the form's two scroll bars. The cover-ups go over
	/// the rows where it allows techs alone, and over its text where that
	/// has nothing to show. Its pictures are the tech's own: the large one
	/// tech_picture's, the small one the tech tree's.
	CivilopediaTech(CivilopediaRecordEntry),
	/// A resource's (vtable 0x0066b01c): it requires its tech, shows its
	/// tile bonus, and lists what it allows by kind in the text, the
	/// buildings that are spaceship parts as one link to the spaceship's
	/// concept.
	CivilopediaGood(CivilopediaRecordEntry),
	/// A building's (vtable 0x0066b034): it requires its tech, building,
	/// resources (up to the first of the two that is none) and government,
	/// and shows its government, cost, maintenance, culture and the tech
	/// that makes it obsolete.
	CivilopediaBuilding(CivilopediaRecordEntry),
	/// A terrain's (vtable 0x0066b04c): its page shows its movement cost and
	/// defensive bonus, its yield of food, shields and commerce, each number
	/// by its icon, and the bonuses of irrigation, mining and roads.
	CivilopediaTerrain(CivilopediaMadeEntry),
	/// A worker job's (vtable 0x0066b064): it requires its tech and
	/// resources (up to the first of the two that is none), and shows its
	/// turns.
	CivilopediaWorkerJob(CivilopediaMadeEntry),
	/// A section's head (vtable civilopedia_section_vtable).
	CivilopediaSection(Box<CivilopediaSection>),
}

impl Entry {
	/// The part every class has: the original's cast to CivilopediaEntry.
	pub fn entry(&self) -> &CivilopediaEntry {
		match self {
			Entry::CivilopediaConcept(e) | Entry::CivilopediaInvalid(e) => e,
			Entry::CivilopediaGovernment(r)
			| Entry::CivilopediaUnit(r)
			| Entry::CivilopediaTech(r)
			| Entry::CivilopediaGood(r)
			| Entry::CivilopediaBuilding(r) => &r.entry,
			Entry::CivilopediaTerrain(m) | Entry::CivilopediaWorkerJob(m) => &m.entry,
			Entry::CivilopediaSection(s) => &s.entry,
		}
	}
	pub fn entry_mut(&mut self) -> &mut CivilopediaEntry {
		match self {
			Entry::CivilopediaConcept(e) | Entry::CivilopediaInvalid(e) => e,
			Entry::CivilopediaGovernment(r)
			| Entry::CivilopediaUnit(r)
			| Entry::CivilopediaTech(r)
			| Entry::CivilopediaGood(r)
			| Entry::CivilopediaBuilding(r) => &mut r.entry,
			Entry::CivilopediaTerrain(m) | Entry::CivilopediaWorkerJob(m) => &mut m.entry,
			Entry::CivilopediaSection(s) => &mut s.entry,
		}
	}

	/// A record's entry's record (civilopedia_page::record_at's cast).
	pub fn record_at(&self) -> &RecordAt {
		match self {
			Entry::CivilopediaGovernment(r)
			| Entry::CivilopediaUnit(r)
			| Entry::CivilopediaTech(r)
			| Entry::CivilopediaGood(r)
			| Entry::CivilopediaBuilding(r) => &r.record_at,
			Entry::CivilopediaTerrain(m) | Entry::CivilopediaWorkerJob(m) => &m.record_at,
			_ => &RecordAt::None,
		}
	}
	pub fn record_at_mut(&mut self) -> Option<&mut RecordAt> {
		match self {
			Entry::CivilopediaGovernment(r)
			| Entry::CivilopediaUnit(r)
			| Entry::CivilopediaTech(r)
			| Entry::CivilopediaGood(r)
			| Entry::CivilopediaBuilding(r) => Some(&mut r.record_at),
			Entry::CivilopediaTerrain(m) | Entry::CivilopediaWorkerJob(m) => Some(&mut m.record_at),
			_ => None,
		}
	}

	/// A made entry's part, the terrain's and the worker job's.
	pub fn made(&self) -> Option<&CivilopediaMadeEntry> {
		match self {
			Entry::CivilopediaTerrain(m) | Entry::CivilopediaWorkerJob(m) => Some(m),
			_ => None,
		}
	}

	/// A section's head's part.
	pub fn section(&self) -> Option<&CivilopediaSection> {
		match self {
			Entry::CivilopediaSection(s) => Some(s),
			_ => None,
		}
	}
	pub fn section_mut(&mut self) -> Option<&mut CivilopediaSection> {
		match self {
			Entry::CivilopediaSection(s) => Some(s),
			_ => None,
		}
	}
}

/// A step of the pages' history (0x10 bytes, operator new's).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct CivilopediaStep {
	/// 0x0
	#[hash(skip)]
	pub previous: Option<CivilopediaStepRef>,
	/// 0x4
	#[hash(skip)]
	pub next: Option<CivilopediaStepRef>,
	/// 0x8, or -1
	pub entry: i32,
	/// 0xc, the letter a section's list was at, or 0
	pub page: i32,
}
pub type CivilopediaStepRef = Handle<CivilopediaStep>;

/// `civ3::Civilopedia` (vtable civilopedia_vtable, 0x0066b0a8; its
/// surface's civilopedia_surface_vtable, 0x0066b094), the form, 0x917c
/// bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Civilopedia {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, the path of the icons' file read (Civilopedia::read)
	pub icons: FixedString<0x104>,
	/// 0x0678, a popup of its own, which nothing shows [guess]
	#[hash(skip)]
	pub popup: Embedded<GamePopup>,
	/// 0x2d2c, its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's
	/// styles 1, 2 and 4
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 7],
	// Its art (Civilopedia::show): the backgrounds of its eight looks; the
	// boxes of one to four advances, of those a tech requires and of those
	// it allows ((4 - count) * 2, and the next); the heading's bars, by the
	// entry's kind; the history's arrows forward and back and the second
	// page's button's pictures, three each (normal, lit, pressed), and the
	// back, next and up arrows'.
	/// 0x2d48
	#[hash(skip)]
	pub backgrounds: [Held<Sprite>; 8],
	/// 0x2ea8
	#[hash(skip)]
	pub advance_boxes: [Held<Sprite>; 8],
	/// 0x3008
	#[hash(skip)]
	pub bars: [Held<Sprite>; 17],
	/// 0x32f4
	#[hash(skip)]
	pub forward_arrows: [Held<Sprite>; 3],
	/// 0x3378
	#[hash(skip)]
	pub backward_arrows: [Held<Sprite>; 3],
	/// 0x33fc
	#[hash(skip)]
	pub more_pictures: [Held<Sprite>; 3],
	/// 0x3480
	#[hash(skip)]
	pub back_arrows: [Held<Sprite>; 3],
	/// 0x3504
	#[hash(skip)]
	pub next_arrows: [Held<Sprite>; 3],
	/// 0x3588
	#[hash(skip)]
	pub up_arrows: [Held<Sprite>; 3],
	/// 0x360c, the entry shown, or -1
	pub current: i32,
	/// 0x3610, the letter of its alphabet the pointer is on, or -1
	pub hover_letter: i8,
	#[hash(skip)]
	pub pad0: [u8; 3],
	/// 0x3614, what the pointer was last on: a link's region or -1, or over
	/// the alphabet a pixel
	pub hover: i32,
	/// 0x3618, by kind (up to `section`, which has the sections' heads by
	/// number): a table of the kind's entries' places by record, -1 for
	/// none
	#[hash(skip)]
	pub links: [Option<Vec<i32>>; 0x11],
	// Its buttons: close (0), up (3), next (1) and back (2) among the
	// kind's entries, forward (4) and backward (5) in the history, and the
	// entry's second page (6).
	/// 0x365c
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x3d30
	#[hash(skip)]
	pub up_button: Embedded<Button>,
	/// 0x4404
	#[hash(skip)]
	pub next_button: Embedded<Button>,
	/// 0x4ad8
	#[hash(skip)]
	pub back_button: Embedded<Button>,
	/// 0x51ac
	#[hash(skip)]
	pub forward_button: Embedded<Button>,
	/// 0x5880
	#[hash(skip)]
	pub backward_button: Embedded<Button>,
	/// 0x5f54
	#[hash(skip)]
	pub more_button: Embedded<Button>,
	/// 0x6628, the history's step it is at
	#[hash(skip)]
	pub step: Option<CivilopediaStepRef>,
	/// 0x662c, of the screen's size, filled with 0xff as the entries are
	/// read
	#[hash(skip)]
	pub hit_surface: Held<Surface>,
	/// 0x68e4, whether the next entry shown sounds the page's turn; a
	/// button that sounded clears it
	pub page_sound: u8,
	/// 0x68e5, the page shown has set its scroll bars and where it is
	/// scrolled to
	pub page_scrolled: u8,
	#[hash(skip)]
	pub pad1: [u8; 2],
	// The scroll bars of what a tech's page shows that it allows, down and
	// across, and the first row and column shown, which they move.
	/// 0x68e8
	#[hash(skip)]
	pub row_scroll: Embedded<ScrollBar>,
	/// 0x7ca8
	#[hash(skip)]
	pub column_scroll: Embedded<ScrollBar>,
	/// 0x9068
	pub row: i32,
	/// 0x906c
	pub column: i32,
	/// 0x9070, the entries'
	pub count: i32,
	/// 0x9074, the path of the file read
	pub texts: FixedString<0x104>,
	/// 0x9178, an array of the heap of them
	#[hash(skip)]
	pub entries: Option<Vec<Entry>>,
	/// The history's steps, which only the form points to.
	#[hash(skip)]
	pub steps: NodeStore<CivilopediaStep>,
}

impl Civilopedia {
	pub const size: u32 = 0x917c;

	// The sections, by number.
	pub const main: u32 = 0;
	pub const tribes: u32 = 1;
	pub const advances: u32 = 2;
	pub const great_wonders: u32 = 3;
	pub const small_wonders: u32 = 4;
	pub const improvements: u32 = 5;
	pub const governments: u32 = 6;
	pub const units: u32 = 7;
	pub const worker_jobs: u32 = 8;
	pub const terrains: u32 = 9;
	pub const resources: u32 = 10;
	pub const concepts: u32 = 11;
	pub const everything: u32 = 12;
	pub const bonus_resources: u32 = 13;
	pub const luxury_resources: u32 = 14;
	pub const strategic_resources: u32 = 15;
	pub const all_resources: u32 = 16;

	// Its buttons' ids.
	pub const close_id: i32 = 0;
	pub const next_id: i32 = 1;
	pub const back_id: i32 = 2;
	pub const up_id: i32 = 3;
	pub const forward_id: i32 = 4;
	pub const backward_id: i32 = 5;
	pub const more_id: i32 = 6;

	/// The entry at `i`: a pointer of the entries' array.
	#[track_caller]
	pub fn entry(&self, i: i32) -> &Entry {
		&self
			.entries
			.as_ref()
			.expect("the Civilopedia's entries are read")[i as u32 as usize]
	}
	#[track_caller]
	pub fn entry_mut(&mut self, i: i32) -> &mut Entry {
		&mut self
			.entries
			.as_mut()
			.expect("the Civilopedia's entries are read")[i as u32 as usize]
	}

	/// The place of a kind's entry of the record `index`, or -1: its table
	/// read at the index. A table not made, or an index past it, which the
	/// original reads past, has none.
	pub fn link(&self, kind: i32, index: i32) -> i32 {
		self.links[kind as u32 as usize]
			.as_ref()
			.and_then(|places| places.get(index as u32 as usize))
			.copied()
			.unwrap_or(-1)
	}

	/// The place of the head of section `number` (Section).
	pub fn section(&self, number: u32) -> i32 {
		self.link(CivilopediaEntry::section, number as i32)
	}
}

impl WindowClass for Civilopedia {
	const CLASS: ClassId = ClassId::Civilopedia;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let popup = windows.make::<GamePopup>(es);
		let close_button = windows.make::<Button>(es);
		let up_button = windows.make::<Button>(es);
		let next_button = windows.make::<Button>(es);
		let back_button = windows.make::<Button>(es);
		let forward_button = windows.make::<Button>(es);
		let backward_button = windows.make::<Button>(es);
		let more_button = windows.make::<Button>(es);
		let row_scroll = windows.make::<ScrollBar>(es);
		let column_scroll = windows.make::<ScrollBar>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let backgrounds = std::array::from_fn(|_| sprite());
		let advance_boxes = std::array::from_fn(|_| sprite());
		let bars = std::array::from_fn(|_| sprite());
		let forward_arrows = std::array::from_fn(|_| sprite());
		let backward_arrows = std::array::from_fn(|_| sprite());
		let more_pictures = std::array::from_fn(|_| sprite());
		let back_arrows = std::array::from_fn(|_| sprite());
		let next_arrows = std::array::from_fn(|_| sprite());
		let up_arrows = std::array::from_fn(|_| sprite());
		Self {
			form: Form::zeroed(windows, es),
			icons: FixedString::new(),
			popup,
			fonts: [None; 7],
			backgrounds,
			advance_boxes,
			bars,
			forward_arrows,
			backward_arrows,
			more_pictures,
			back_arrows,
			next_arrows,
			up_arrows,
			current: 0,
			hover_letter: 0,
			pad0: [0; 3],
			hover: 0,
			links: std::array::from_fn(|_| None),
			close_button,
			up_button,
			next_button,
			back_button,
			forward_button,
			backward_button,
			more_button,
			step: None,
			hit_surface: Held(es.surfaces.insert(Surface::default())),
			page_sound: 0,
			page_scrolled: 0,
			pad1: [0; 2],
			row_scroll,
			column_scroll,
			row: 0,
			column: 0,
			count: 0,
			texts: FixedString::new(),
			entries: None,
			steps: NodeStore::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.popup.id);
		for button in [
			self.close_button,
			self.up_button,
			self.next_button,
			self.back_button,
			self.forward_button,
			self.backward_button,
			self.more_button,
		] {
			out.push(button.id);
		}
		out.push(self.row_scroll.id);
		out.push(self.column_scroll.id);
		// The sections' heads' lists, which the entries hold.
		for entry in self.entries.iter().flatten() {
			if let Some(section) = entry.section() {
				out.push(section.list.id);
			}
		}
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		let sprites = self
			.backgrounds
			.iter()
			.chain(&self.advance_boxes)
			.chain(&self.bars)
			.chain(&self.forward_arrows)
			.chain(&self.backward_arrows)
			.chain(&self.more_pictures)
			.chain(&self.back_arrows)
			.chain(&self.next_arrows)
			.chain(&self.up_arrows);
		for sprite in sprites {
			es.sprites.remove(sprite.0);
		}
		es.surfaces.remove(self.hit_surface.0);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(CivilopediaAllowed::LAYOUT.size, 0x10);
		assert_eq!(original_offset!(CivilopediaAllowed, "next"), 0x4);
		assert_eq!(original_offset!(CivilopediaAllowed, "entry"), 0x8);
		assert_eq!(CivilopediaEntry::LAYOUT.size, CivilopediaEntry::size);
		for (path, at) in [
			("name", 0x004),
			("key", 0x044),
			("small_picture", 0x084),
			("large_picture", 0x0c4),
			("shown_more", 0x104),
			("place", 0x108),
			("kind", 0x10c),
			("record", 0x110),
			("more_lines", 0x114),
			("more_count", 0x118),
			("lines", 0x11c),
			("line_count", 0x120),
			("allowed", 0x124),
			("allowed_count", 0x128),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&CivilopediaEntry::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(CivilopediaRecordEntry::LAYOUT.size, 0x130);
		assert_eq!(original_offset!(CivilopediaRecordEntry, "record_at"), 0x12c);
		assert_eq!(CivilopediaMadeEntry::LAYOUT.size, 0x134);
		assert_eq!(original_offset!(CivilopediaMadeEntry, "made"), 0x12c);
		assert_eq!(original_offset!(CivilopediaMadeEntry, "record_at"), 0x130);
		assert_eq!(CivilopediaStep::LAYOUT.size, 0x10);
		assert_eq!(original_offset!(CivilopediaStep, "entry"), 0x8);
		assert_eq!(original_offset!(CivilopediaStep, "page"), 0xc);
		assert_eq!(Civilopedia::LAYOUT.size, Civilopedia::size);
		for (path, at) in [
			("icons", 0x0574),
			("popup", 0x0678),
			("fonts", 0x2d2c),
			("backgrounds", 0x2d48),
			("advance_boxes", 0x2ea8),
			("bars", 0x3008),
			("forward_arrows", 0x32f4),
			("backward_arrows", 0x3378),
			("more_pictures", 0x33fc),
			("back_arrows", 0x3480),
			("next_arrows", 0x3504),
			("up_arrows", 0x3588),
			("current", 0x360c),
			("hover_letter", 0x3610),
			("hover", 0x3614),
			("links", 0x3618),
			("close_button", 0x365c),
			("up_button", 0x3d30),
			("next_button", 0x4404),
			("back_button", 0x4ad8),
			("forward_button", 0x51ac),
			("backward_button", 0x5880),
			("more_button", 0x5f54),
			("step", 0x6628),
			("hit_surface", 0x662c),
			("page_sound", 0x68e4),
			("page_scrolled", 0x68e5),
			("row_scroll", 0x68e8),
			("column_scroll", 0x7ca8),
			("row", 0x9068),
			("column", 0x906c),
			("count", 0x9070),
			("texts", 0x9074),
			("entries", 0x9178),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Civilopedia::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
