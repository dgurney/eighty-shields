//! The Civilopedia's sections' heads: their life, their list's callbacks,
//! their page, pictures and leaving.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};

use crate::art_loader::draw_held;
use crate::civilopedia::civilopedia_entry::civilopedia_first_letter;
use crate::civilopedia::{Civilopedia, CivilopediaEntry, Entry};
use crate::civilopedia_page::{
	Page, cut_whole, draw_file_sized, entry, entry_at, form_surface, free_allowed, free_texts,
	pedia, small_ground, the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::civilopedia_section::CivilopediaSection;
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::dispatch;
use crate::engine::form::{Form, Window};
use crate::list_box::{ListBox, ListBoxBase, ListBoxSelect, ListRowDraw, TaggedListBox};
use crate::state::UiCx;

civ3_base::literal!(civilopedia_section_keys: [&[u8]; 17] = [
	b"MENU_Main",
	b"MENU_Races",
	b"MENU_Technologies",
	b"MENU_Wonders",
	b"MENU_Small_Wonders",
	b"MENU_City_Improvements",
	b"MENU_Governments",
	b"MENU_Units",
	b"MENU_Terraform_Imps",
	b"MENU_Terrains",
	b"MENU_Goods",
	b"MENU_Game_Concepts",
	b"MENU_Index",
	b"GSMU_Bonus",
	b"GSMU_Luxury",
	b"GSMU_Strategic",
	b"GSMU_Index",
]);
civ3_base::string!(str_civilopedia_bonus_large = b"art\\Civilopedia\\Icons\\bonuslarge.pcx");
civ3_base::string!(str_civilopedia_bonus_small = b"art\\Civilopedia\\Icons\\bonussmall.pcx");
civ3_base::string!(str_civilopedia_cityimps_large = b"art\\Civilopedia\\Icons\\cityimpslarge.pcx");
civ3_base::string!(str_civilopedia_cityimps_small = b"art\\Civilopedia\\Icons\\cityimpssmall.pcx");
civ3_base::string!(str_civilopedia_govt_large = b"art\\Civilopedia\\Icons\\govtlarge.pcx");
civ3_base::string!(str_civilopedia_govt_small = b"art\\Civilopedia\\Icons\\govtsmall.pcx");
civ3_base::string!(str_civilopedia_lux_large = b"art\\Civilopedia\\Icons\\luxlarge.pcx");
civ3_base::string!(str_civilopedia_lux_small = b"art\\Civilopedia\\Icons\\luxsmall.pcx");
civ3_base::string!(str_civilopedia_menu_large = b"art\\Civilopedia\\Icons\\menu_red large.pcx");
civ3_base::string!(str_civilopedia_menu_small = b"art\\Civilopedia\\Icons\\menu_red small.pcx");
civ3_base::string!(str_civilopedia_races_large = b"art\\Civilopedia\\Icons\\races\\menularge.pcx");
civ3_base::string!(str_civilopedia_races_small = b"art\\Civilopedia\\Icons\\races\\menusmall.pcx");
civ3_base::string!(
	str_civilopedia_resources_large = b"art\\Civilopedia\\Icons\\resourceslarge.pcx"
);
civ3_base::string!(
	str_civilopedia_resources_small = b"art\\Civilopedia\\Icons\\resourcessmall.pcx"
);
civ3_base::string!(str_civilopedia_swonder_large = b"art\\Civilopedia\\Icons\\swonderlarge.pcx");
civ3_base::string!(str_civilopedia_swonder_small = b"art\\Civilopedia\\Icons\\swondersmall.pcx");
civ3_base::string!(str_civilopedia_tech_large = b"art\\Civilopedia\\Icons\\techlarge.pcx");
civ3_base::string!(str_civilopedia_tech_small = b"art\\Civilopedia\\Icons\\techsmall.pcx");
civ3_base::string!(str_civilopedia_terrain_large = b"art\\Civilopedia\\Icons\\terrainlarge.pcx");
civ3_base::string!(str_civilopedia_terrain_small = b"art\\Civilopedia\\Icons\\terrainsmall.pcx");
civ3_base::string!(str_civilopedia_unit_large = b"art\\Civilopedia\\Icons\\unitlarge.pcx");
civ3_base::string!(str_civilopedia_unit_small = b"art\\Civilopedia\\Icons\\unitsmall.pcx");
civ3_base::string!(str_civilopedia_wonders_large = b"art\\Civilopedia\\Icons\\wonderslarge.pcx");
civ3_base::string!(str_civilopedia_wonders_small = b"art\\Civilopedia\\Icons\\wonderssmall.pcx");
civ3_base::string!(
	str_civilopedia_worker_large = b"art\\Civilopedia\\Icons\\workeractionslarge.pcx"
);
civ3_base::string!(
	str_civilopedia_worker_small = b"art\\Civilopedia\\Icons\\workeractionssmall.pcx"
);

/// The rows a page shows.
const page_rows: i32 = 0xf;

/// The sections' pictures, by number.
fn large_icon(number: i32) -> &'static [u8] {
	use crate::source_literals::str_concepts_large;
	[
		str_civilopedia_menu_large,
		str_civilopedia_races_large,
		str_civilopedia_tech_large,
		str_civilopedia_wonders_large,
		str_civilopedia_swonder_large,
		str_civilopedia_cityimps_large,
		str_civilopedia_govt_large,
		str_civilopedia_unit_large,
		str_civilopedia_worker_large,
		str_civilopedia_terrain_large,
		str_civilopedia_resources_large,
		str_concepts_large,
		str_civilopedia_menu_large,
		str_civilopedia_bonus_large,
		str_civilopedia_lux_large,
		str_civilopedia_resources_large,
		str_civilopedia_resources_large,
	][number as u32 as usize]
		.get()
}
fn small_icon(number: i32) -> &'static [u8] {
	use crate::source_literals::str_concepts_small;
	[
		str_civilopedia_menu_small,
		str_civilopedia_races_small,
		str_civilopedia_tech_small,
		str_civilopedia_wonders_small,
		str_civilopedia_swonder_small,
		str_civilopedia_cityimps_small,
		str_civilopedia_govt_small,
		str_civilopedia_unit_small,
		str_civilopedia_worker_small,
		str_civilopedia_terrain_small,
		str_civilopedia_resources_small,
		str_concepts_small,
		str_civilopedia_menu_small,
		str_civilopedia_bonus_small,
		str_civilopedia_lux_small,
		str_civilopedia_resources_small,
		str_civilopedia_resources_small,
	][number as u32 as usize]
		.get()
}

// The title's green and the small picture's red.
const green: u32 = 0x80004000;
const red: u32 = 0x80007c00;

/// The head's part of the entry at `place`, which is a section's head.
fn head<'a>(cx: &'a UiCx<'_>, place: i32) -> &'a CivilopediaSection {
	entry_at(cx, place).section().expect("a section's head")
}
fn head_mut<'a>(cx: &'a mut UiCx<'_>, place: i32) -> &'a mut CivilopediaSection {
	the_civilopedia_mut(cx)
		.entry_mut(place)
		.section_mut()
		.expect("a section's head")
}

impl CivilopediaSection {
	/// A section's head made (0x004d5c30): section `number`, which lists the
	/// entries of `kinds`, under `name`, an entry of `kind`; its key the
	/// section's (civilopedia_section_keys), and nothing chosen in its list.
	/// Its list is a window of its own, made and constructed first, as the
	/// original's member is.
	pub fn new(cx: &mut UiCx<'_>, number: i32, kinds: u32, name: &[u8], kind: i32) -> Entry {
		let list = cx.ui.windows.make::<TaggedListBox>(cx.es);
		TaggedListBox::construct(cx, list.id);
		let mut section = CivilopediaSection {
			entry: CivilopediaEntry {
				vtable: civ3_base::vtable!(civilopedia_section_vtable),
				..CivilopediaEntry::default()
			},
			kinds: 0,
			page: 0,
			paged: 0,
			listed: 0,
			pad0: 0,
			chosen: 0,
			list,
		};
		let e = &mut section.entry;
		e.kind = kind;
		e.more_count = -1;
		e.line_count = -1;
		e.allowed = None;
		e.allowed_count = 0;
		section.kinds = kinds;
		section.entry.record = number;
		section.entry.lines = None;
		section.entry.more_lines = None;
		section.paged = 0;
		section.listed = 0;
		// The original leaves this unset on the heap, and its first choice
		// reads it; initialize to -1.
		section.chosen = -1;
		// Its name and key copied, then cut to their fields.
		CivilopediaEntry::copy_text(&mut section.entry.name, name);
		section.entry.name.chars[0x3f] = 0;
		CivilopediaEntry::copy_text(
			&mut section.entry.key,
			civilopedia_section_keys.get()[number as u32 as usize],
		);
		section.entry.key.chars[0x3f] = 0;
		Entry::CivilopediaSection(Box::new(section))
	}

	/// Its destructor (0x004d5d30): no letter, no list, its texts and links
	/// freed and its list emptied; then its list's destructor.
	pub fn destruct(cx: &mut UiCx<'_>, section: &mut CivilopediaSection) {
		section.paged = 0;
		section.listed = 0;
		free_texts(&mut section.entry);
		free_allowed(&mut section.entry);
		let list = section.list.id;
		ListBox::clear(cx, list);
		TaggedListBox::destruct(cx, list);
	}

	/// Its deleting destructor (0x004d5d10): the destructor, and the entry
	/// freed, with its list's storage, where `flags` say so.
	pub fn delete_entry(cx: &mut UiCx<'_>, mut section: Box<CivilopediaSection>, flags: u32) {
		CivilopediaSection::destruct(cx, &mut section);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, section.list.id);
		}
	}
}

/// A row's picture (0x004d5ea0, the list's row callback): the row's entry's
/// small one.
pub fn civilopedia_section_draw_row(
	cx: &mut UiCx<'_>,
	form: WindowId,
	id: i32,
	row: i32,
	left: i32,
	top: i32,
	height: i32,
) {
	Entry::draw_icon(cx, id, left, top, form);
}

/// A row chosen (0x004d5ed0, the list's selection callback), for the head
/// shown: chosen again, the list closed and the entry opened; else the
/// head's letter becomes the entry's name's first (without a leading
/// "THE "), which the history's step keeps, and the alphabet is redrawn.
pub fn civilopedia_section_choose(cx: &mut UiCx<'_>, id: i32) {
	let form = pedia(cx);
	let current = the_civilopedia(cx).current;
	let (chosen, list) = {
		let s = head(cx, current);
		(s.chosen, s.list.id)
	};
	if chosen == id {
		head_mut(cx, current).chosen = -1;
		dispatch::close(cx, list);
		Civilopedia::show_entry(cx, form, id, 1);
		return;
	}
	let letter = civilopedia_first_letter(entry(cx, id).name.view());
	let s = head_mut(cx, current);
	s.paged = 1;
	s.page = letter;
	s.chosen = id;
	let page = i32::from(letter);
	let pedia = the_civilopedia_mut(cx);
	let step = pedia.step.expect("the history's step");
	pedia.steps[step].page = page;
	Civilopedia::draw_alphabet(cx, form);
	Form::blit(cx, form);
}

impl CivilopediaSection {
	/// Its page (0x004d5fc0): the head as an entry's; the history's step's
	/// letter taken; the first time its list made (the main one's of the
	/// sections, the others' of the entries of their kinds, in the entries'
	/// order); the list scrolled to the first row at or past the letter (the
	/// last where none is), that row's entry chosen, and the list shown.
	pub fn draw_page(cx: &mut UiCx<'_>, place: i32) {
		let form = pedia(cx);
		let p = Page::new(cx);
		let list = head(cx, place).list.id;
		p.head(cx, place, green, 0x43);
		p.plain_blue_links(cx);
		let step_page = {
			let pedia = the_civilopedia(cx);
			pedia.steps[pedia.step.expect("the history's step")].page
		};
		if step_page != 0 {
			let s = head_mut(cx, place);
			s.paged = 1;
			s.page = step_page as i8;
		}
		// The rows counted, and the first at or past the letter: its row and
		// what chooses it.
		let mut rows = -1;
		let mut row = 0;
		let mut last = -1;
		let mut chosen = -1;
		let mut found = false;
		let mut count = |cx: &mut UiCx<'_>, id: i32, letter: i8| {
			rows += 1;
			let s = head_mut(cx, place);
			if s.paged != 0 && letter >= s.page && !found {
				s.page = letter;
				found = true;
				row = rows;
				chosen = id;
			}
			last = id;
		};
		let kinds = head(cx, place).kinds;
		let own = entry(cx, place).place;
		let lists = |cx: &UiCx<'_>, i: i32| {
			i != own && kinds & 1u32.wrapping_shl(entry(cx, i).kind as u32 & 0x1f) != 0
		};
		let letter_of = |cx: &UiCx<'_>, i: i32| civilopedia_first_letter(entry(cx, i).name.view());
		let entries = the_civilopedia(cx).count;
		if head(cx, place).listed != 0 {
			for i in 0..entries {
				if lists(cx, i) {
					let letter = letter_of(cx, i);
					count(cx, i, letter);
				}
			}
		} else {
			scroll_bar_defaults_large(cx);
			let rect = UiRect {
				left: 0x36,
				top: 0x77,
				right: 0x1d9,
				bottom: 0x2b1,
			};
			TaggedListBox::set_up(cx, list, Some(&rect), entries, Some(form));
			cx.ui.windows.part_mut::<ListBox>(list).row_draw =
				Some(ListRowDraw::civilopedia_section_draw_row);
			let font = p.font(cx, 2);
			list_part_set_fonts(cx, list, font, None, None);
			// The colours are RGB555's: the original asks jgl's IsRGB565 (slot
			// 0xb4) for each, even for black, which answers 0 (SurfaceFormat
			// in jgl's surface).
			list_set_normal_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			list_set_selected_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			list_set_alternate_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			let b = cx.ui.windows.part_mut::<ListBox>(list);
			b.unknown_40 = 0;
			b.unknown_18 = 0x80005960_u32 as i32;
			b.row_color = !0;
			b.unknown_20 = 0;
			Window::set_margin(cx, list, 0);
			cx.ui.windows.part_mut::<ListBoxBase>(list).gap = 0;
			let b = cx.ui.windows.part_mut::<ListBox>(list);
			b.look |= 1;
			b.selecting = 1;
			ListBox::select_row(cx, list, -1, 1);
			cx.ui.windows.part_mut::<ListBox>(list).on_select =
				Some(ListBoxSelect::civilopedia_section_choose);
			let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
			part.unknown_4c = 0x26;
			part.text_indent = 0x2f;
			let add = |cx: &mut UiCx<'_>, i: i32| {
				let name = entry(cx, i).name.view().to_vec();
				TaggedListBox::add(cx, list, Some(&name), i, 0, 0);
			};
			if entry(cx, place).kind == CivilopediaEntry::main_section {
				// The sections that list entries. What chooses a row here is
				// the section's number, not its entry, as the original has it.
				for number in 0..0x11u32 {
					let i = the_civilopedia(cx).section(number);
					if entry(cx, i).kind != CivilopediaEntry::section {
						continue;
					}
					add(cx, i);
					let letter = letter_of(cx, i);
					count(cx, number as i32, letter);
				}
			} else {
				for i in 0..entries {
					if lists(cx, i) {
						add(cx, i);
						let letter = letter_of(cx, i);
						count(cx, i, letter);
					}
				}
			}
		}
		// A head paged to a letter with no rows has no last row, whose name
		// the original reads before the entries.
		if head(cx, place).paged != 0 && !found && last != -1 {
			let letter = letter_of(cx, last);
			head_mut(cx, place).page = letter;
			row = rows - 1;
			chosen = last;
		}
		// The list's first row: the letter's, as far as the list scrolls.
		let mut first = 0;
		if rows >= page_rows {
			let most = cx.ui.windows.part::<ListBox>(list).lines - page_rows;
			first = if row <= most {
				row
			} else if most < -1 {
				-1
			} else {
				most
			};
		}
		ListBox::select(cx, list, chosen);
		cx.ui.windows.part_mut::<ListBox>(list).top = first;
		ListBox::set_up(cx, list, Some(form), ListBox::always);
		let range = cx.ui.windows.part::<ListBox>(list).lines - page_rows;
		Window::scroll_v_range(cx, list, 0, range.max(0));
		Window::scroll_v_to(cx, list, first);
		cx.ui.windows.window_mut(list).flags |= 0x80000;
		dispatch::open(cx, list, 0);
		let s = head_mut(cx, place);
		if s.listed == 0 {
			s.listed = 1;
		}
	}

	/// Its large picture (0x004d68b0), its section's, of
	/// art\Civilopedia\Icons: as civilopedia_page's draw_file, but the
	/// sprite is released before the surface.
	pub fn draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let record = entry(cx, place).record;
		let mut surface = Surface::new(cx);
		let mut sprite = Sprite::new();
		surface.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		cut_whole(cx, &mut surface, &mut sprite, large_icon(record));
		let target = form_surface(cx);
		draw_held(
			cx,
			&mut sprite,
			target,
			(x + 1) as u32,
			(y + 1) as u32,
			None,
		);
		sprite.release(cx.es);
		surface.release_surface(cx.es);
		sprite.destruct(cx.es);
		surface.destruct(cx);
	}

	/// Its small picture (0x004d6ac0), in a red square of `form`.
	pub fn draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		small_ground(cx, form, x, y, red);
		let record = entry(cx, place).record;
		draw_file_sized(
			cx,
			small_icon(record),
			0x20,
			window_surface(form),
			x + 2,
			y + 2,
		);
	}

	/// Its page left (0x004d6d20): nothing chosen, its list's window closed.
	pub fn leave_page(cx: &mut UiCx<'_>, place: i32) {
		head_mut(cx, place).chosen = -1;
		let list = head(cx, place).list.id;
		dispatch::close(cx, list);
	}
}
