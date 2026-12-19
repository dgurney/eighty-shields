//! The Civilopedia's sections' heads: their life, their list's callbacks,
//! their page, pictures and leaving.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};

use crate::art_loader::draw_held;
use crate::civilopedia::civilopedia_entry::civilopedia_first_letter;
use crate::civilopedia::{Civilopedia, Entry, PediaItem};
use crate::civilopedia_page::{
	Page, cut_whole, draw_file_sized, entry, entry_at, form_surface, pedia, small_ground,
	the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::civilopedia_section::PediaMenu;
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::scroll_bar::scroll_bar_defaults_large;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, Window};
use crate::list_box::{ClickOnlyListBox, ListBox, ListBoxBase, ListBoxSelect, ListRowDraw};
use crate::state::UiCx;

const CIVILOPEDIA_SECTION_KEYS: [&[u8]; 17] = [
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
];
civ3_base::string!(STR_CIVILOPEDIA_BONUS_LARGE = b"art\\Civilopedia\\Icons\\bonuslarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_BONUS_SMALL = b"art\\Civilopedia\\Icons\\bonussmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_CITYIMPS_LARGE = b"art\\Civilopedia\\Icons\\cityimpslarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_CITYIMPS_SMALL = b"art\\Civilopedia\\Icons\\cityimpssmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_GOVT_LARGE = b"art\\Civilopedia\\Icons\\govtlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_GOVT_SMALL = b"art\\Civilopedia\\Icons\\govtsmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_LUX_LARGE = b"art\\Civilopedia\\Icons\\luxlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_LUX_SMALL = b"art\\Civilopedia\\Icons\\luxsmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_MENU_LARGE = b"art\\Civilopedia\\Icons\\menu_red large.pcx");
civ3_base::string!(STR_CIVILOPEDIA_MENU_SMALL = b"art\\Civilopedia\\Icons\\menu_red small.pcx");
civ3_base::string!(STR_CIVILOPEDIA_RACES_LARGE = b"art\\Civilopedia\\Icons\\races\\menularge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_RACES_SMALL = b"art\\Civilopedia\\Icons\\races\\menusmall.pcx");
civ3_base::string!(
	STR_CIVILOPEDIA_RESOURCES_LARGE = b"art\\Civilopedia\\Icons\\resourceslarge.pcx"
);
civ3_base::string!(
	STR_CIVILOPEDIA_RESOURCES_SMALL = b"art\\Civilopedia\\Icons\\resourcessmall.pcx"
);
civ3_base::string!(STR_CIVILOPEDIA_SWONDER_LARGE = b"art\\Civilopedia\\Icons\\swonderlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_SWONDER_SMALL = b"art\\Civilopedia\\Icons\\swondersmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_TECH_LARGE = b"art\\Civilopedia\\Icons\\techlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_TECH_SMALL = b"art\\Civilopedia\\Icons\\techsmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_TERRAIN_LARGE = b"art\\Civilopedia\\Icons\\terrainlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_TERRAIN_SMALL = b"art\\Civilopedia\\Icons\\terrainsmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_UNIT_LARGE = b"art\\Civilopedia\\Icons\\unitlarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_UNIT_SMALL = b"art\\Civilopedia\\Icons\\unitsmall.pcx");
civ3_base::string!(STR_CIVILOPEDIA_WONDERS_LARGE = b"art\\Civilopedia\\Icons\\wonderslarge.pcx");
civ3_base::string!(STR_CIVILOPEDIA_WONDERS_SMALL = b"art\\Civilopedia\\Icons\\wonderssmall.pcx");
civ3_base::string!(
	STR_CIVILOPEDIA_WORKER_LARGE = b"art\\Civilopedia\\Icons\\workeractionslarge.pcx"
);
civ3_base::string!(
	STR_CIVILOPEDIA_WORKER_SMALL = b"art\\Civilopedia\\Icons\\workeractionssmall.pcx"
);

/// The rows a page shows.
const PAGE_ROWS: i32 = 0xf;

/// The sections' pictures, by number.
fn large_icon(number: i32) -> &'static [u8] {
	use crate::source_literals::STR_CONCEPTS_LARGE;
	[
		STR_CIVILOPEDIA_MENU_LARGE,
		STR_CIVILOPEDIA_RACES_LARGE,
		STR_CIVILOPEDIA_TECH_LARGE,
		STR_CIVILOPEDIA_WONDERS_LARGE,
		STR_CIVILOPEDIA_SWONDER_LARGE,
		STR_CIVILOPEDIA_CITYIMPS_LARGE,
		STR_CIVILOPEDIA_GOVT_LARGE,
		STR_CIVILOPEDIA_UNIT_LARGE,
		STR_CIVILOPEDIA_WORKER_LARGE,
		STR_CIVILOPEDIA_TERRAIN_LARGE,
		STR_CIVILOPEDIA_RESOURCES_LARGE,
		STR_CONCEPTS_LARGE,
		STR_CIVILOPEDIA_MENU_LARGE,
		STR_CIVILOPEDIA_BONUS_LARGE,
		STR_CIVILOPEDIA_LUX_LARGE,
		STR_CIVILOPEDIA_RESOURCES_LARGE,
		STR_CIVILOPEDIA_RESOURCES_LARGE,
	][number as u32 as usize]
		.get()
}
pub(crate) fn small_icon(number: i32) -> &'static [u8] {
	use crate::source_literals::STR_CONCEPTS_SMALL;
	[
		STR_CIVILOPEDIA_MENU_SMALL,
		STR_CIVILOPEDIA_RACES_SMALL,
		STR_CIVILOPEDIA_TECH_SMALL,
		STR_CIVILOPEDIA_WONDERS_SMALL,
		STR_CIVILOPEDIA_SWONDER_SMALL,
		STR_CIVILOPEDIA_CITYIMPS_SMALL,
		STR_CIVILOPEDIA_GOVT_SMALL,
		STR_CIVILOPEDIA_UNIT_SMALL,
		STR_CIVILOPEDIA_WORKER_SMALL,
		STR_CIVILOPEDIA_TERRAIN_SMALL,
		STR_CIVILOPEDIA_RESOURCES_SMALL,
		STR_CONCEPTS_SMALL,
		STR_CIVILOPEDIA_MENU_SMALL,
		STR_CIVILOPEDIA_BONUS_SMALL,
		STR_CIVILOPEDIA_LUX_SMALL,
		STR_CIVILOPEDIA_RESOURCES_SMALL,
		STR_CIVILOPEDIA_RESOURCES_SMALL,
	][number as u32 as usize]
		.get()
}

// The title's green and the small picture's red.
const GREEN: u32 = 0x80004000;
const RED: u32 = 0x80007c00;

/// The head's part of the entry at `place`, which is a section's head.
fn head<'a>(cx: &'a UiCx<'_>, place: i32) -> &'a PediaMenu {
	entry_at(cx, place).section().expect("a section's head")
}
fn head_mut<'a>(cx: &'a mut UiCx<'_>, place: i32) -> &'a mut PediaMenu {
	the_civilopedia_mut(cx)
		.entry_mut(place)
		.section_mut()
		.expect("a section's head")
}

impl PediaMenu {
	/// A section's head made (0x004d5c30): section `number`, which lists the
	/// entries of `kinds`, under `name`, an entry of `kind`; its key the
	/// section's (civilopedia_section_keys), and nothing chosen in its list.
	/// Its list is a window of its own, made and constructed first, as the
	/// original's member is.
	pub fn new_entry(cx: &mut UiCx<'_>, number: i32, kinds: u32, name: &[u8], kind: i32) -> Entry {
		let list = cx.ui.windows.make::<ClickOnlyListBox>(cx.es);
		ClickOnlyListBox::construct(cx, list.id);
		let mut section = PediaMenu {
			entry: PediaItem {
				vtable: civ3_base::vtable!(PEDIA_MENU_VTABLE),
				kind,
				record: number,
				more_count: -1,
				line_count: -1,
				..PediaItem::default()
			},
			kinds,
			page: 0,
			paged: 0,
			listed: 0,
			pad0: 0,
			// The original leaves this unset on the heap, and its first
			// choice reads it; initialize to -1.
			chosen: -1,
			list,
		};
		// Its name and key copied, then cut to their fields.
		PediaItem::copy_text(&mut section.entry.name, name);
		section.entry.name.chars[0x3f] = 0;
		PediaItem::copy_text(
			&mut section.entry.key,
			CIVILOPEDIA_SECTION_KEYS[number as u32 as usize],
		);
		section.entry.key.chars[0x3f] = 0;
		Entry::PediaMenu(Box::new(section))
	}

	/// Its deleting destructor (0x004d5d10) and destructor (0x004d5d30): its
	/// list emptied and ended, and the entry freed with its list's storage.
	pub fn destroy(cx: &mut UiCx<'_>, section: Box<PediaMenu>) {
		let list = section.list.id;
		ListBox::close(cx, list);
		ClickOnlyListBox::destruct(cx, list);
		cx.ui.windows.free(cx.es, list);
	}
}

/// A row's picture (0x004d5ea0, the list's row callback): the row's entry's
/// small one.
pub fn pedia_menu_draw_row(cx: &mut UiCx<'_>, form: WindowId, id: i32, left: i32, top: i32) {
	Entry::display_small_icon(cx, id, left, top, form);
}

/// A row chosen (0x004d5ed0, the list's selection callback), for the head
/// shown: chosen again, the list closed and the entry opened; else the
/// head's letter becomes the entry's name's first (without a leading
/// "THE "), which the history's step keeps, and the alphabet is redrawn.
pub fn pedia_menu_choose(cx: &mut UiCx<'_>, id: i32) {
	let form = pedia(cx);
	let current = the_civilopedia(cx).current;
	let (chosen, list) = {
		let s = head(cx, current);
		(s.chosen, s.list.id)
	};
	if chosen == id {
		head_mut(cx, current).chosen = -1;
		dispatch::hide(cx, list);
		Civilopedia::view_entry(cx, form, id, true);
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
	Civilopedia::draw_nav_box(cx, form);
	GraphicWindow::blit(cx, form);
}

impl PediaMenu {
	/// Its page (0x004d5fc0): the head as an entry's; the history's step's
	/// letter taken; the first time its list made (the main one's of the
	/// sections, the others' of the entries of their kinds, in the entries'
	/// order); the list scrolled to the first row at or past the letter (the
	/// last where none is), that row's entry chosen, and the list shown.
	pub fn display(cx: &mut UiCx<'_>, place: i32) {
		let form = pedia(cx);
		let p = Page::new(cx);
		let list = head(cx, place).list.id;
		p.head(cx, place, GREEN, 0x43);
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
		// The rows, each with what chooses it and its letter.
		let mut rows: Vec<(i32, i8)> = Vec::new();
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
					rows.push((i, letter_of(cx, i)));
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
			ClickOnlyListBox::set_up(cx, list, Some(&rect), entries, Some(form));
			cx.ui.windows.part_mut::<ListBox>(list).row_draw = Some(ListRowDraw::PediaMenuDrawRow);
			let font = p.font(cx, 2);
			list_part_set_fonts(cx, list, font, None, None);
			// The colours are RGB555's: the original asks `JGLSys::screen_mask` (slot
			// 0xb4) for each, even for black, which answers 0 (BufferFormat
			// in jgl's surface).
			list_set_normal_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			list_set_selected_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			list_set_alternate_text_style(cx, list, 0x80000000_u32 as i32, -1, 1, 1);
			let list_box = cx.ui.windows.part_mut::<ListBox>(list);
			list_box.selected_frame_width = 0;
			list_box.selected_text = 0x80005960_u32 as i32;
			list_box.row_color = !0;
			list_box.selected_tint_percent = 0;
			Window::set_margin(cx, list, 0);
			cx.ui.windows.part_mut::<ListBoxBase>(list).gap = 0;
			let list_box = cx.ui.windows.part_mut::<ListBox>(list);
			list_box.look |= 1;
			list_box.selecting = 1;
			ListBox::set_selected_pos(cx, list, -1, 1);
			cx.ui.windows.part_mut::<ListBox>(list).on_select =
				Some(ListBoxSelect::PediaMenuChoose);
			let part = cx.ui.windows.part_mut::<ListBoxBase>(list);
			part.fixed_row_height = 0x26;
			part.text_indent = 0x2f;
			let add = |cx: &mut UiCx<'_>, i: i32| {
				let name = entry(cx, i).name.view().to_vec();
				ClickOnlyListBox::add(cx, list, Some(&name), i, 0, 0);
			};
			if entry(cx, place).kind == PediaItem::MAIN_SECTION {
				// The sections that list entries. What chooses a row here is
				// the section's number, not its entry, as the original has it.
				for number in 0..0x11u32 {
					let i = the_civilopedia(cx).section(number);
					if entry(cx, i).kind != PediaItem::SECTION {
						continue;
					}
					add(cx, i);
					rows.push((number as i32, letter_of(cx, i)));
				}
			} else {
				for i in 0..entries {
					if lists(cx, i) {
						add(cx, i);
						rows.push((i, letter_of(cx, i)));
					}
				}
			}
		}
		// The first row at or past the head's letter: its row, what chooses
		// it, and its letter for the head's. Where none is, the row before
		// the last, and the letter of the entry at the place of what chooses
		// the last. A head paged to a letter with no rows has no last row,
		// whose name the original reads before the entries.
		let last_row = rows.len() as i32 - 1;
		let (paged, page) = {
			let s = head(cx, place);
			(s.paged != 0, s.page)
		};
		let found = if paged {
			rows.iter().position(|&(_, letter)| letter >= page)
		} else {
			None
		};
		let (row, chosen) = match (found, rows.last()) {
			(Some(k), _) => {
				let (chosen, letter) = rows[k];
				head_mut(cx, place).page = letter;
				(k as i32, chosen)
			}
			(None, Some(&(last, _))) if paged => {
				let letter = letter_of(cx, last);
				head_mut(cx, place).page = letter;
				(last_row - 1, last)
			}
			_ => (0, -1),
		};
		// The list's first row: the letter's, as far as the list scrolls.
		let first = if last_row >= PAGE_ROWS {
			let most = cx.ui.windows.part::<ListBox>(list).lines - PAGE_ROWS;
			if row <= most { row } else { most.max(-1) }
		} else {
			0
		};
		ListBox::set_selected_id(cx, list, chosen);
		cx.ui.windows.part_mut::<ListBox>(list).top = first;
		ListBox::set_up(cx, list, Some(form), ListBox::ALWAYS);
		let range = cx.ui.windows.part::<ListBox>(list).lines - PAGE_ROWS;
		Window::scroll_v_range(cx, list, 0, range.max(0));
		Window::scroll_v_to(cx, list, first);
		cx.ui.windows.window_mut(list).flags |= 0x80000;
		dispatch::show(cx, list, 0);
		head_mut(cx, place).listed = 1;
	}

	/// Its large picture (0x004d68b0), its section's, of
	/// art\Civilopedia\Icons: as civilopedia_page's draw_file, but the
	/// sprite is released before the surface.
	pub fn display_large_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let record = entry(cx, place).record;
		let mut surface = Buffer::new(cx);
		let mut sprite = Sprite::new();
		surface.init(cx, 0x80, 0x80, 0, 1, 0);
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
		sprite.close(cx.es);
		surface.close(cx.es);
		sprite.destruct(cx.es);
		surface.destruct(cx);
	}

	/// Its small picture (0x004d6ac0), in a red square of `form`.
	pub fn display_small_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		small_ground(cx, form, x, y, RED);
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
	pub fn hide(cx: &mut UiCx<'_>, place: i32) {
		head_mut(cx, place).chosen = -1;
		let list = head(cx, place).list.id;
		dispatch::hide(cx, list);
	}
}
