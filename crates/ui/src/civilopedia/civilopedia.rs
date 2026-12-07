//! The Civilopedia's entries read, ordered and found, an entry opened, and
//! the form shown.

use civ3_base::FixedString;
use civ3_base::crt::qsort::qsort;
use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::Text;
use civ3_base::literals::source::{str_civilopedia_description_box, str_civilopedia_file};
use civ3_engine::files::TextReader;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::labels;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::civilopedia::{
	Civilopedia, CivilopediaEntry, CivilopediaRecordEntry, CivilopediaStep, Entry,
};
use crate::civilopedia_page::label;
use crate::civilopedia_section::CivilopediaSection;
use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, Window};
use crate::image_strings;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

civ3_base::literal!(civilopedia_bars: [&[u8]; 17] = [
	b"art\\Civilopedia\\bar-red.pcx",
	b"art\\Civilopedia\\bar-orange.pcx",
	b"art\\Civilopedia\\bar-orange.pcx",
	b"art\\Civilopedia\\bar-orange.pcx",
	b"art\\Civilopedia\\bar-purple.pcx",
	b"art\\Civilopedia\\bar-yello.pcx",
	b"art\\Civilopedia\\bar-grey.pcx",
	b"art\\Civilopedia\\bar-green.pcx",
	b"art\\Civilopedia\\bar-green.pcx",
	b"art\\Civilopedia\\bar-blue.pcx",
	b"art\\Civilopedia\\bar-yello.pcx",
	b"art\\Civilopedia\\bar-yello.pcx",
	b"art\\Civilopedia\\bar-red.pcx",
	b"art\\Civilopedia\\bar-red.pcx",
	b"art\\Civilopedia\\bar-orange.pcx",
	b"art\\Civilopedia\\bar-red.pcx",
	b"art\\Civilopedia\\bar-red.pcx",
]);
civ3_base::string!(str_civilopedia_advances = b"art\\civilopedia\\advances.pcx");
civ3_base::string!(str_civilopedia_arrows = b"art\\civilopedia\\civilo_Up_Next_Back_ARROWS.pcx");
civ3_base::string!(str_civilopedia_fwdback_arrows = b"art\\civilopedia\\fwdbackarrows.pcx");
civ3_base::string!(str_game_concepts_keys = b"GAME_CONCEPTS_KEYS");
civ3_base::string!(str_the = b"THE ");

/// The backgrounds of the form's eight looks (civilopedia_backgrounds, a
/// table of the image that no code writes).
const civilopedia_backgrounds: [Text; 8] = [
	image_strings::str_civilopedia_backgrounds_0,
	image_strings::str_civilopedia_backgrounds_1,
	image_strings::str_civilopedia_backgrounds_2,
	image_strings::str_civilopedia_backgrounds_3,
	image_strings::str_civilopedia_backgrounds_4,
	image_strings::str_civilopedia_backgrounds_5,
	image_strings::str_civilopedia_backgrounds_6,
	image_strings::str_civilopedia_backgrounds_7,
];
/// The pages' cover-ups (civilopedia_cover_pictures).
const civilopedia_cover_pictures: [Text; 8] = [
	image_strings::str_civilopedia_cover_pictures_0,
	image_strings::str_civilopedia_cover_pictures_1,
	image_strings::str_civilopedia_cover_pictures_2,
	image_strings::str_civilopedia_cover_pictures_3,
	image_strings::str_civilopedia_cover_pictures_4,
	image_strings::str_civilopedia_cover_pictures_5,
	image_strings::str_civilopedia_cover_pictures_6,
	image_strings::str_civilopedia_cover_pictures_7,
];

fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Civilopedia {
	cx.ui.windows.part::<Civilopedia>(id)
}
fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Civilopedia {
	cx.ui.windows.part_mut::<Civilopedia>(id)
}

/// The bytes of two texts compared as strcmp does them, unsigned: -1, 0 or
/// 1.
fn compare_text(a: &[u8], b: &[u8]) -> i32 {
	let mut k = 0;
	loop {
		let x = a.get(k).copied().unwrap_or(0);
		let y = b.get(k).copied().unwrap_or(0);
		if x != y {
			return if x < y { -1 } else { 1 };
		}
		if x == 0 {
			return 0;
		}
		k += 1;
	}
}

/// An entry's name for its order: copied with the German letters spelt out
/// (ß, ä, ö, ü as ss, ae, oe, ue), raised, and without a leading "THE ".
/// The original spells it into 0x48 bytes of its frame, which a name of
/// many such letters runs past; the whole name is spelt here.
fn sorting_name(from: &[u8]) -> Vec<u8> {
	let mut to = Vec::with_capacity(from.len());
	for &ch in from {
		match ch {
			0xdf => to.extend_from_slice(b"ss"),
			0xe4 => to.extend_from_slice(b"ae"),
			0xf6 => to.extend_from_slice(b"oe"),
			0xfc => to.extend_from_slice(b"ue"),
			_ => to.push(ch),
		}
	}
	to
}

fn drop_article(name: &mut Vec<u8>) {
	for b in name.iter_mut().take_while(|b| **b != 0) {
		b.make_ascii_uppercase();
	}
	let the = str_the.get();
	if name.starts_with(the) {
		name.drain(..the.len());
	}
}

/// The entries' order (qsort's comparison): by their names as sorting_name
/// makes them, then by their keys raised.
pub fn civilopedia_compare(x: &Entry, y: &Entry) -> i32 {
	let (x, y) = (x.entry(), y.entry());
	let mut first = sorting_name(x.name.view());
	let mut second = sorting_name(y.name.view());
	drop_article(&mut first);
	drop_article(&mut second);
	let by_name = compare_text(&first, &second);
	if by_name != 0 {
		return by_name;
	}
	let mut first = FixedString::<0x48>::new();
	let mut second = FixedString::<0x48>::new();
	first.assign(x.key.view());
	second.assign(y.key.view());
	second.chars.make_ascii_uppercase();
	first.chars.make_ascii_uppercase();
	compare_text(first.view(), second.view())
}

impl Civilopedia {
	/// Its entries and the kinds' tables of links freed: the tables of the
	/// first sixteen kinds alone, at the entries' indexes.
	pub fn clear(cx: &mut UiCx<'_>, id: WindowId) {
		let pedia = form_mut(cx, id);
		if let Some(entries) = pedia.entries.take() {
			let count = pedia.count;
			for k in 0..count.min(0x10).max(0) as usize {
				pedia.links[k] = None;
			}
			let mut entries = entries.into_iter();
			for _ in 0..count.max(0) {
				if let Some(entry) = entries.next() {
					Entry::delete_entry(cx, entry, 1);
				}
			}
		}
		form_mut(cx, id).count = 0;
	}

	/// The index of the entry of `key`, or -1.
	pub fn find_key(cx: &UiCx<'_>, id: WindowId, key: &[u8]) -> i32 {
		let pedia = form(cx, id);
		(0..pedia.count)
			.find(|&k| compare_text(key, pedia.entry(k).entry().key.view()) == 0)
			.unwrap_or(-1)
	}

	/// The entry of a kind's `index`th item (0x004cbba0), which the game's
	/// texts link to: the kind's table read at `index`.
	pub fn linked_entry(
		ui: &crate::state::InterfaceState,
		id: WindowId,
		index: i32,
		kind: i32,
	) -> i32 {
		ui.windows.part::<Civilopedia>(id).link(kind, index)
	}

	/// The record (0x004cbbf0) of the entry a link names, -1 for a link
	/// below 0 or past the count. A link of the count, which the original
	/// takes and reads the pointer after the last of, has none here.
	pub fn link_record(cx: &mut UiCx<'_>, id: WindowId, link: i32) -> i32 {
		let pedia = form(cx, id);
		if link < 0 || link >= pedia.count {
			return -1;
		}
		pedia.entry(link).entry().record
	}

	/// The kind (0x004cbbc0) of the entry a link names, likewise.
	pub fn link_kind(cx: &mut UiCx<'_>, id: WindowId, link: i32) -> i32 {
		let pedia = form(cx, id);
		if link < 0 || link >= pedia.count {
			return -1;
		}
		pedia.entry(link).entry().kind
	}

	/// The place of the entry of a kind whose name is `name` (0x004cbb20),
	/// -1 for none.
	pub fn find(cx: &UiCx<'_>, id: WindowId, name: &[u8], kind: i32) -> i32 {
		let pedia = form(cx, id);
		(0..pedia.count)
			.find(|&i| {
				let e = pedia.entry(i).entry();
				e.kind == kind && civ3_base::text::until_nul(name) == e.name.view()
			})
			.unwrap_or(-1)
	}

	/// The Civilopedia opened at the entry whose key is `key` (0x004cbe10,
	/// C3X's Civilopedia_open), or at none (-1) where no entry has it:
	/// show_entry with `remember`.
	pub fn open_entry(cx: &mut UiCx<'_>, id: WindowId, key: &[u8], remember: u8) {
		let key = civ3_base::text::until_nul(key);
		let pedia = form(cx, id);
		let found = (0..pedia.count)
			.find(|&i| key == pedia.entry(i).entry().key.view())
			.unwrap_or(-1);
		Civilopedia::show_entry(cx, id, found, remember);
	}

	/// The Civilopedia at entry `index` (0x004cbc20): the page shown left;
	/// the entry made current where 0 <= index < count, its second page
	/// left and, for a section's head with a letter chosen, its letter
	/// kept, else none (-1); the original takes one past the last too, and
	/// writes past the entries. A form not shown starts its history at it
	/// and opens (Civilopedia::show); one shown, where `remember`, drops
	/// the history after its step and adds one for a new entry; then it
	/// turns the page (sound 0x1a, unless a button sounded) and redraws.
	pub fn show_entry(cx: &mut UiCx<'_>, id: WindowId, index: i32, remember: u8) {
		let shown = |cx: &mut UiCx<'_>| Window::shown(cx, id) != 0;
		if shown(cx) && form(cx, id).current != -1 {
			let current = form(cx, id).current;
			Entry::leave_page(cx, current);
		}
		let mut paged = false;
		let mut page = 0;
		let pedia = form_mut(cx, id);
		if index >= 0 && index < pedia.count {
			pedia.current = index;
			pedia.entry_mut(index).entry_mut().shown_more = 0;
			if let Some(head) = pedia.entry(index).section()
				&& head.paged != 0
			{
				paged = true;
				page = i32::from(head.page);
			}
		} else {
			pedia.current = -1;
		}
		if !shown(cx) {
			let pedia = form_mut(cx, id);
			let step = pedia.steps.insert(CivilopediaStep {
				previous: None,
				next: None,
				entry: pedia.current,
				page: if paged { page } else { 0 },
			});
			pedia.step = Some(step);
			Civilopedia::show(cx, id);
			return;
		}
		if remember != 0 {
			let pedia = form_mut(cx, id);
			let step = pedia.step.expect("the history's step");
			while let Some(next) = pedia.steps[step].next {
				pedia.steps[step].next = pedia.steps[next].next;
				pedia.steps.remove(next);
			}
			if pedia.current != pedia.steps[step].entry {
				let current = pedia.current;
				let added = pedia.steps.insert(CivilopediaStep {
					previous: Some(step),
					next: None,
					entry: current,
					page: 0,
				});
				pedia.steps[step].next = Some(added);
				pedia.step = Some(added);
			}
			let step = pedia.step.expect("the history's step");
			pedia.steps[step].page = if paged { page } else { 0 };
		}
		if form(cx, id).page_sound != 0 {
			play_sound_effect(&mut cx.rules(), 0x1a);
		} else {
			form_mut(cx, id).page_sound = 1;
		}
		dispatch::refresh(cx, id);
	}

	/// The Civilopedia opened (0x004ccf10): its fonts; the art of
	/// art\civilopedia cut (the pages' cover-ups into globals, its eight
	/// backgrounds, the sections' 17 bars, the arrows, the description box's
	/// three parts and the advances' eight boxes); its window made in the
	/// middle of the screen, its close and three arrow buttons and its two
	/// scroll bars; then opened (sound 0x15) and run.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		// The pictures' surface, where the original's frame has it.
		let mut surface = Surface::new(cx);
		let pedia = form_mut(cx, id);
		pedia.hover_letter = -1;
		pedia.hover = -1;
		pedia.page_sound = 1;
		// Its fonts: of sizes 0x18, 0x12, 0xe and 0xc, and 0xc's styles 1,
		// 2 and 4.
		const fonts: [(i32, i32); 7] = [
			(0x18, 0),
			(0x12, 0),
			(0xe, 0),
			(0xc, 0),
			(0xc, 1),
			(0xc, 2),
			(0xc, 4),
		];
		for (k, (size, style)) in fonts.into_iter().enumerate() {
			let font = font_get(cx, size, style);
			form_mut(cx, id).fonts[k] = font;
		}
		// Blue, the same in both of jgl's formats, which the original asks
		// IsRGB565 (slot 0xb4) about first.
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_style1(0x8000001f, !0, 2, 2);
		let read = |cx: &mut UiCx<'_>, surface: &mut Surface, name: &[u8]| {
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.read_pcx(cx, &path, None, 0, 0x100, 1);
		};
		let cut = |cx: &mut UiCx<'_>,
		           surface: &mut Surface,
		           sprite: SpriteRef,
		           x: i32,
		           y: i32,
		           w: i32,
		           h: i32| {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.copy_surface(cx.es, Some(surface), x, y, w, h, 1, 1);
			cx.es.sprites[sprite] = lent;
		};
		// The whole picture, its height asked first (none without its jgl
		// surface).
		let whole = |cx: &mut UiCx<'_>, surface: &mut Surface, sprite: SpriteRef| {
			let (w, h) = match surface.jgl_surface {
				Some(graphics) => {
					let jgl = &cx.es.jgl_state.surfaces[graphics];
					(jgl.get_width() as i32, jgl.get_height() as i32)
				}
				None => (0, 0),
			};
			cut(cx, surface, sprite, 0, 0, w, h);
		};
		// The pages' cover-ups, the game's own, and the backgrounds of its
		// eight looks [guess: A to G by the kind shown].
		for k in 0..8 {
			read(cx, &mut surface, civilopedia_cover_pictures[k].get());
			let cover = cx.ui.civilopedia_covers[k];
			whole(cx, &mut surface, cover);
		}
		for k in 0..8 {
			read(cx, &mut surface, civilopedia_backgrounds[k].get());
			// Capture the full 677-px background directly rather than
			// through copy_surface (which rounds odd widths down to even), so
			// the 677-px window does not leave a 1-px magenta strip along its
			// right edge.
			let background = form(cx, id).backgrounds[k].0;
			let mut lent = std::mem::take(&mut cx.es.sprites[background]);
			if let Some(graphics) = surface.jgl_surface
				&& cx.es.jgl_state.surfaces[graphics].format().bits == 8
			{
				lent.capture8(cx.es, Some(&surface), 0xac, 0xb, 0x2a5, 0x2de, 1, 1);
			}
			lent.palette = surface.own_palette.take();
			cx.es.sprites[background] = lent;
		}
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		Form::create(
			cx,
			id,
			(width - 0x400) / 2 + 0xac,
			(height - 0x300) / 2 + 0xb,
			0x2a5,
			0x2de,
			None,
			0,
			None,
			None,
			None,
		);
		// The bars of the 17 sections, each its colour's picture.
		for k in 0..17 {
			read(cx, &mut surface, civilopedia_bars.get()[k]);
			let bar = form(cx, id).bars[k].0;
			whole(cx, &mut surface, bar);
		}
		// The arrows forward and back, three each (normal, lit and pressed
		// [guess]).
		read(cx, &mut surface, str_civilopedia_fwdback_arrows.get());
		let (mut x, mut k) = (0x35, 0);
		while x < 0x95 {
			let (backward, forward) = {
				let pedia = form(cx, id);
				(pedia.backward_arrows[k].0, pedia.forward_arrows[k].0)
			};
			cut(cx, &mut surface, backward, x - 0x10, 1, 0x10, 0x18);
			cut(cx, &mut surface, forward, x, 1, 0x10, 0x18);
			x += 0x20;
			k += 1;
		}
		read(cx, &mut surface, str_civilopedia_description_box.get());
		let (mut x, mut k) = (1, 0);
		while x < 0x136 {
			let more = form(cx, id).more_pictures[k].0;
			cut(cx, &mut surface, more, x, 1, 0x66, 0x11);
			x += 0x67;
			k += 1;
		}
		// The advances' eight boxes, two in a row.
		read(cx, &mut surface, str_civilopedia_advances.get());
		for k in 0..8 {
			let sprite = form(cx, id).advance_boxes[k as usize].0;
			let x = if k & 1 != 0 { 0x87 } else { 1 };
			cut(cx, &mut surface, sprite, x, k / 2 * 0xcb + 1, 0x85, 0xca);
		}
		// The up, next and back arrows.
		read(cx, &mut surface, str_civilopedia_arrows.get());
		let (mut x, mut up, mut k) = (0x11, 1, 0);
		while x < 0x71 {
			let (back, next, up_arrow) = {
				let pedia = form(cx, id);
				(
					pedia.back_arrows[k].0,
					pedia.next_arrows[k].0,
					pedia.up_arrows[k].0,
				)
			};
			cut(cx, &mut surface, back, x - 0x10, 1, 0x10, 0x18);
			cut(cx, &mut surface, next, x, 1, 0x10, 0x18);
			cut(cx, &mut surface, up_arrow, up, 0x1a, 0x18, 0x10);
			x += 0x20;
			up += 0x19;
			k += 1;
		}
		surface.release_surface(cx.es);
		// Its buttons: the close button (0), the up (3), back (2) and next (1)
		// arrows, each its pictures.
		let button = |cx: &mut UiCx<'_>,
		              control: WindowId,
		              button_id: i32,
		              x: i32,
		              y: i32,
		              pictures: [SpriteRef; 3]| {
			let (w, h) = {
				let first = &cx.es.sprites[pictures[0]];
				(first.width, first.height)
			};
			Button::create_button(cx, control, None, button_id, x, y, w, h, Some(id), 0);
			let images = &mut cx.ui.windows.part_mut::<Button>(control).images;
			for k in 0..3 {
				images[k] = Some(pictures[k]);
			}
		};
		let close_sprites = cx.ui.close_button_sprites;
		let pedia = form(cx, id);
		let ups = pedia.up_arrows.map(|s| s.0);
		let backs = pedia.back_arrows.map(|s| s.0);
		let nexts = pedia.next_arrows.map(|s| s.0);
		let (close_button, up_button, back_button, next_button) = (
			pedia.close_button.id,
			pedia.up_button.id,
			pedia.back_button.id,
			pedia.next_button.id,
		);
		let width = |cx: &UiCx<'_>, sprite: SpriteRef| cx.es.sprites[sprite].width;
		let close = width(cx, close_sprites[0]);
		button(cx, close_button, 0, 0x24c - close / 2, 0x2b6, close_sprites);
		let up = width(cx, ups[0]);
		button(cx, up_button, 3, 0x24c - up / 2, 0x14b, ups);
		let back = width(cx, backs[0]);
		button(cx, back_button, 2, 0x243 - back / 2 - back, 0x15b, backs);
		let next = width(cx, nexts[0]);
		button(cx, next_button, 1, next / 2 + 0xa + 0x24c, 0x15b, nexts);
		// The scroll bars of a tech's page: of the rows and of the columns of
		// what it allows; the game's one Civilopedia's, whichever this is.
		let the = cx.ui.civilopedia.id;
		let (row_bar, column_bar) = {
			let pedia = form(cx, the);
			(pedia.row_scroll.id, pedia.column_scroll.id)
		};
		ScrollBar::create(cx, row_bar, 0x1b, 0x228, 0x14, 0x96, Some(id), 0, 0);
		dispatch::close(cx, row_bar);
		ScrollBar::create(cx, column_bar, 0x94, 0x208, 0x12c, 0x14, Some(id), 1, 0);
		cx.ui.windows.part_mut::<ScrollBar>(column_bar).colors[1] = Some(cx.ui.slider_track_sprite);
		dispatch::close(cx, column_bar);
		window_open(cx, id, 0);
		play_sound_effect(&mut cx.rules(), 0x15);
		crate::popup::popup_reset::close_popups(cx, false);
		dispatch::run(cx, id, 0, None, None);
		surface.destruct(cx);
	}

	/// The Civilopedia's entries read (0x004c9930), once a session where
	/// `keep` and the two files (`texts`, Text\Civilopedia.txt's, and
	/// `icons`, as the scenario resolves them) are those read before: the old
	/// entries freed; the game concepts' keys (GAME_CONCEPTS_KEYS) listed;
	/// the tables of each kind's records' entries made; then the entries: the
	/// 17 sections' heads, the concepts (each from Text\Civilopedia.txt where
	/// the scenario's file has not its section), the techs, buildings,
	/// goods, unit types (but those that are another's, which share its
	/// entry), worker jobs (and one more), terrains (and those up to 17),
	/// governments and civilizations (but the barbarians), each the invalid
	/// entry ("INVALID") where its key is empty. Sorted, each kind's table of
	/// them filled, their icons' two lines read (#ICON_<key>), and each added
	/// to the lists of what its record needs, which are then sorted.
	pub fn read(cx: &mut UiCx<'_>, id: WindowId, texts: &[u8], icons: &[u8], keep: u8) {
		// The text reader, where the original's frame has it; it ends at
		// each return.
		let mut reader = TextReader::new();
		Civilopedia::read_with(cx, id, texts, icons, keep, &mut reader);
		reader.destruct();
	}

	fn read_with(
		cx: &mut UiCx<'_>,
		id: WindowId,
		texts: &[u8],
		icons: &[u8],
		keep: u8,
		reader: &mut TextReader,
	) {
		let resolve = |cx: &mut UiCx<'_>, name: &[u8]| {
			Scenario::resolve(&mut cx.rules(), name, true).to_vec()
		};
		let pedia = form_mut(cx, id);
		pedia.current = -1;
		pedia.step = None;
		let mut icons_path = FixedString::<260>::new();
		let mut texts_path = FixedString::<260>::new();
		icons_path.assign(&resolve(cx, icons));
		texts_path.assign(&resolve(cx, texts));
		// The same files read before are kept, where `keep`.
		let pedia = form(cx, id);
		if keep != 0
			&& same_ignoring_case(pedia.texts.view(), texts_path.view())
			&& same_ignoring_case(pedia.icons.view(), icons_path.view())
		{
			return;
		}
		let pedia = form_mut(cx, id);
		pedia.texts.assign(texts_path.view());
		pedia.icons.assign(icons_path.view());
		let texts_at = pedia.texts.view().to_vec();
		let icons_at = pedia.icons.view().to_vec();
		Civilopedia::clear(cx, id);
		reader.init(0x400);
		// A read past the file's end is an empty line, where the original
		// reads the null line it gives.
		let read_line =
			|reader: &mut TextReader| reader.read_line().map(<[u8]>::to_vec).unwrap_or_default();
		// The game concepts' keys (GAME_CONCEPTS_KEYS), up to an empty line or
		// one of '#', a list of the heap's copies.
		let mut keys: Vec<Vec<u8>> = Vec::new();
		if !reader.open(cx.es, Some(&texts_at), Some(str_game_concepts_keys.get())) {
			loop {
				let line = read_line(reader);
				let first = line.first().copied().unwrap_or(0);
				if first == 0 || first == b'#' {
					break;
				}
				keys.push(line);
			}
		}
		// Each kind's table of its records' entries, -1 for none.
		let pedia = form_mut(cx, id);
		pedia.links[CivilopediaEntry::concept_kind as usize] = None;
		let s = &cx.gs.scenario;
		let goods = s.resource_count;
		let governments = s.government_count;
		let buildings = s.building_count;
		let techs = s.tech_count;
		let jobs = s.worker_job_count;
		let terrains = s.terrain_count;
		let unit_types = s.unit_type_count;
		let civs = s.civilization_count;
		let pedia = form_mut(cx, id);
		let table = |pedia: &mut Civilopedia, kind: i32, n: i32, always: bool| {
			if n != 0 || always {
				pedia.links[kind as usize] = Some(vec![-1; n.max(0) as usize]);
			}
		};
		let shared_tables = |pedia: &mut Civilopedia, n: i32, kinds: [i32; 3]| {
			if n != 0 {
				for kind in kinds {
					pedia.links[kind as usize] = Some(vec![-1; n.max(0) as usize]);
				}
			}
		};
		shared_tables(
			pedia,
			goods,
			[
				CivilopediaEntry::bonus_resource,
				CivilopediaEntry::luxury_resource,
				CivilopediaEntry::strategic_resource,
			],
		);
		table(pedia, CivilopediaEntry::government, governments, false);
		shared_tables(
			pedia,
			buildings,
			[
				CivilopediaEntry::improvement,
				CivilopediaEntry::great_wonder,
				CivilopediaEntry::small_wonder,
			],
		);
		table(pedia, CivilopediaEntry::tech, techs, false);
		table(pedia, CivilopediaEntry::worker_job, jobs + 1, true);
		table(pedia, CivilopediaEntry::terrain, terrains + 3, true);
		table(pedia, CivilopediaEntry::unit, unit_types, false);
		table(pedia, CivilopediaEntry::section, 17, true);
		table(pedia, CivilopediaEntry::civilization, civs, false);
		// The entries: the sections, the concepts, and the records', but
		// the unit types that are another's and the barbarians. The
		// original's count is right for a scenario of 14 terrains, and it
		// makes as many entries as its terrains need, past its array of
		// them or short of it for another number; these are made up to the
		// count, which is the number made.
		let duplicates = (0..unit_types)
			.filter(|&k| scenario::unit_type(cx.gs, k).base_type != -1)
			.count() as i32;
		let count = civs - duplicates
			+ governments
			+ terrains
			+ jobs
			+ unit_types
			+ goods
			+ buildings
			+ techs
			+ keys.len() as i32
			+ 0x14;
		let mut entries: Vec<Entry> = Vec::with_capacity(count.max(0) as usize);
		let add = |cx: &mut UiCx<'_>, entries: &mut Vec<Entry>, e: Entry| {
			if (entries.len() as i32) < count {
				entries.push(e);
			} else {
				Entry::delete_entry(cx, e, 1);
			}
		};
		// A section's head: its name's label, its number (Civilopedia's
		// sections), the kinds of entries it lists and its own kind.
		const sections: [(u32, i32, u32, i32); 17] = [
			(labels::civilopedia_main, 0, 0x2000, 0xf),
			(labels::game_concepts, 0xb, 1, 0xd),
			(labels::governments, 6, 0x10, 0xd),
			(labels::city_improvements, 5, 0x20, 0xd),
			(labels::civilization_advances, 2, 0x40, 0xd),
			(labels::resources, 0xa, 0x4000, 0xd),
			(labels::worker_actions, 8, 0x80, 0xd),
			(labels::terrain, 9, 0x100, 0xd),
			(labels::units_section, 7, 0x200, 0xd),
			(labels::great_wonders, 3, 0x400, 0xd),
			(labels::small_wonders, 4, 0x800, 0xd),
			(labels::tribes, 1, 0x1000, 0xd),
			(labels::civilopedia_index, 0xc, 0x1fff, 0xd),
			(labels::bonus_resources, 0xd, 2, 0xe),
			(labels::luxury_resources, 0xe, 4, 0xe),
			(labels::strategic_resources, 0xf, 8, 0xe),
			(labels::resource_index, 0x10, 0xe, 0xe),
		];
		for (name, number, kinds, kind) in sections {
			let name = label(cx, name).unwrap_or_default();
			let e = CivilopediaSection::new(cx, number, kinds, &name, kind);
			add(cx, &mut entries, e);
		}
		// The entries the original makes inline: the invalid one of a key.
		let invalid = |cx: &UiCx<'_>, key: &[u8]| {
			let name = label(cx, labels::invalid).unwrap_or_default();
			CivilopediaEntry::invalid_entry(&name, key)
		};
		// The concepts, each its first line from Text\Civilopedia.txt where
		// the scenario's file has not its section; the keys freed.
		for key in keys {
			let mut failed = reader.open(cx.es, Some(&texts_at), Some(&key));
			if failed && !same_ignoring_case(&texts_at, str_civilopedia_file.get()) {
				failed = reader.open(cx.es, Some(str_civilopedia_file.get()), Some(&key));
			}
			let line = if failed {
				Vec::new()
			} else {
				read_line(reader)
			};
			let found = !failed && line.first() != Some(&b'#');
			let e = if found {
				CivilopediaEntry::concept(&line, &key)
			} else {
				invalid(cx, &key)
			};
			add(cx, &mut entries, e);
		}
		// A record's entry, the invalid one where its key is empty.
		let record = |cx: &mut UiCx<'_>,
		              entries: &mut Vec<Entry>,
		              name: Vec<u8>,
		              key: &[u8],
		              make: &dyn Fn(&mut UiCx<'_>) -> Entry| {
			let e = if key.is_empty() {
				invalid(cx, &name)
			} else {
				make(cx)
			};
			add(cx, entries, e);
		};
		for i in 0..techs {
			let t = scenario::tech(cx.gs, i);
			let (name, key) = (t.name.view().to_vec(), t.civilopedia.view().to_vec());
			record(cx, &mut entries, name.clone(), &key, &|_| {
				Entry::CivilopediaTech(CivilopediaRecordEntry::new(
					civ3_base::vtable!(civilopedia_tech_vtable),
					CivilopediaEntry::tech,
					i,
					&name,
					&key,
				))
			});
		}
		for i in 0..buildings {
			let b = scenario::building(cx.gs, i);
			let (name, key) = (b.name.view().to_vec(), b.civilopedia.view().to_vec());
			record(cx, &mut entries, name, &key, &|cx| {
				CivilopediaRecordEntry::building(cx, i)
			});
		}
		for i in 0..goods {
			let g = scenario::resource(cx.gs, i);
			let (name, key) = (g.name.view().to_vec(), g.civilopedia_entry.view().to_vec());
			record(cx, &mut entries, name, &key, &|cx| {
				CivilopediaRecordEntry::good(cx, i)
			});
		}
		for i in 0..unit_types {
			let t = scenario::unit_type(cx.gs, i);
			if t.base_type != -1 {
				continue;
			}
			let (name, key) = (t.name.view().to_vec(), t.civilopedia_entry.view().to_vec());
			record(cx, &mut entries, name.clone(), &key, &|_| {
				Entry::CivilopediaUnit(CivilopediaRecordEntry::new(
					civ3_base::vtable!(civilopedia_unit_vtable),
					CivilopediaEntry::unit,
					i,
					&name,
					&key,
				))
			});
		}
		for i in 0..jobs {
			let j = scenario::record(&cx.gs.scenario.worker_jobs, i);
			let (name, key) = (j.name.view().to_vec(), j.civilopedia_entry.view().to_vec());
			record(cx, &mut entries, name, &key, &|cx| {
				crate::civilopedia::CivilopediaMadeEntry::worker_job(cx, i, 0)
			});
		}
		// And one more worker job's, the game's own: the colony's.
		let colony = crate::civilopedia::CivilopediaMadeEntry::worker_job(cx, jobs.max(0), 1);
		add(cx, &mut entries, colony);
		// The terrains, their names asked of the records, and those up to 17
		// that the scenario has not, the game's own.
		for i in 0..terrains {
			let ground = scenario::terrain(cx.gs, i);
			let e = if ground.civilopedia_entry.is_empty() {
				let name = ground.get_name().to_vec();
				invalid(cx, &name)
			} else {
				crate::civilopedia::CivilopediaMadeEntry::terrain(cx, i, 0)
			};
			add(cx, &mut entries, e);
		}
		for i in terrains.max(0)..0x11 {
			let e = crate::civilopedia::CivilopediaMadeEntry::terrain(cx, i, 1);
			add(cx, &mut entries, e);
		}
		for i in 0..governments {
			let g = scenario::government(cx.gs, i);
			let (name, key) = (g.name.view().to_vec(), g.civilopedia.view().to_vec());
			record(cx, &mut entries, name.clone(), &key, &|_| {
				Entry::CivilopediaGovernment(CivilopediaRecordEntry::new(
					civ3_base::vtable!(civilopedia_government_vtable),
					CivilopediaEntry::government,
					i,
					&name,
					&key,
				))
			});
		}
		// The civilizations but the barbarians, their names asked of the
		// records (Civilization::get_name_slot, slot 0xc) once each is made.
		for i in 1..civs {
			let missing = scenario::civilization(cx.gs, i).civilopedia.is_empty();
			let key = scenario::civilization(cx.gs, i).civilopedia.view().to_vec();
			let name = scenario::civilization(cx.gs, i).get_name(cx.es).to_vec();
			let e = if missing {
				invalid(cx, &name)
			} else {
				CivilopediaEntry::civilization_entry(i, &name, &key)
			};
			add(cx, &mut entries, e);
		}
		let count = entries.len() as i32;
		// In order (civilopedia_compare), each its place, and the kinds'
		// tables of them (all past 0xd in 0xd's, none of the concepts' or
		// invalid's).
		qsort(&mut entries, civilopedia_compare);
		let pedia = form_mut(cx, id);
		pedia.count = count;
		pedia.entries = Some(entries);
		for i in 0..count {
			let pedia = form_mut(cx, id);
			let e = pedia.entry_mut(i).entry_mut();
			e.place = i;
			let (kind, record) = (e.kind, e.record);
			if kind != CivilopediaEntry::concept_kind && kind != CivilopediaEntry::invalid {
				// A record past its kind's table, which the original writes
				// past it, has none.
				let table = kind.min(CivilopediaEntry::section) as usize;
				if let Some(slot) = pedia.links[table]
					.as_mut()
					.and_then(|places| places.get_mut(record as u32 as usize))
				{
					*slot = i;
				}
			}
			// Its icons' two lines (#ICON_<key> of the icons' file), none for
			// buildings or for a line of '#'; copied and cut, as the entry's
			// texts are.
			let icon = |to: &mut FixedString<0x40>, from: Option<&[u8]>| {
				match from {
					Some(from) if from.first() != Some(&b'#') => {
						CivilopediaEntry::copy_text(to, from)
					}
					_ => to.chars[0] = 0,
				}
				to.chars[0x3f] = 0;
			};
			if kind == CivilopediaEntry::great_wonder
				|| kind == CivilopediaEntry::improvement
				|| kind == CivilopediaEntry::small_wonder
			{
				let e = form_mut(cx, id).entry_mut(i).entry_mut();
				icon(&mut e.large_picture, None);
				icon(&mut e.small_picture, None);
				continue;
			}
			let key = form(cx, id).entry(i).entry().key.view().to_vec();
			cx.es.temp_str.chars[0] = 0;
			cx.es.temp_str.assign(b"ICON_");
			cx.es.temp_str.append(&key);
			let section = cx.es.temp_str.view().to_vec();
			if reader.open(cx.es, Some(&icons_at), Some(&section)) {
				let e = form_mut(cx, id).entry_mut(i).entry_mut();
				icon(&mut e.large_picture, None);
				icon(&mut e.small_picture, None);
			} else {
				let large = reader.read_line().map(<[u8]>::to_vec);
				let e = form_mut(cx, id).entry_mut(i).entry_mut();
				icon(&mut e.large_picture, large.as_deref());
				let small = reader.read_line().map(<[u8]>::to_vec);
				let e = form_mut(cx, id).entry_mut(i).entry_mut();
				icon(&mut e.small_picture, small.as_deref());
			}
		}
		// A unit type that is another's shares its entry.
		for i in 0..unit_types {
			let other = scenario::unit_type(cx.gs, i).base_type;
			if other != -1 {
				let pedia = form_mut(cx, id);
				let shared = pedia.link(CivilopediaEntry::unit, other);
				if let Some(slot) = pedia.links[CivilopediaEntry::unit as usize]
					.as_mut()
					.and_then(|places| places.get_mut(i as usize))
				{
					*slot = shared;
				}
			}
		}
		for i in 0..count {
			Entry::link_entry(cx, i);
		}
		for i in 0..count {
			CivilopediaEntry::sort_allowed(cx, i);
		}
		reader.close();
		let hit = form(cx, id).hit_surface.0;
		let (width, height) = (
			cx.gs.scenario.screen_width as u32,
			cx.gs.scenario.screen_height as u32,
		);
		cx.with_surface(crate::engine::form::SurfaceAt::Engine(hit), |calls, s| {
			s.init(calls, width, height, 8, 1, 0, 0);
		});
		cx.with_surface(crate::engine::form::SurfaceAt::Engine(hit), |calls, s| {
			s.fill(calls.es(), 0, 0, width, height, 0xff);
		});
	}
}

// What the other screens read of an entry: the original's `entry(i)`'s fields and
// slots.
impl Civilopedia {
	/// `entry(index)->get_name()`: the entry's name; none for a place that
	/// is no entry, past which the original reads.
	pub fn entry_get_name(cx: &UiCx<'_>, id: WindowId, index: i32) -> Option<Vec<u8>> {
		let pedia = form(cx, id);
		if index < 0 || index >= pedia.count {
			return None;
		}
		Some(pedia.entry(index).entry().get_name().to_vec())
	}

	/// `entry(index)->name`: the entry's name, empty for a place that is no
	/// entry, as `entry_get_name`.
	pub fn entry_name(cx: &UiCx<'_>, id: WindowId, index: i32) -> Vec<u8> {
		Civilopedia::entry_get_name(cx, id, index).unwrap_or_default()
	}

	/// `entry(entry)->draw_icon(x, y, form)`: the entry's small picture drawn
	/// on a form, in a box of 0x24 a side.
	pub fn draw_entry_icon(
		cx: &mut UiCx<'_>,
		id: WindowId,
		entry: i32,
		x: i32,
		y: i32,
		form: WindowId,
	) {
		Entry::draw_icon(cx, entry, x, y, form);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::civilopedia::CivilopediaEntry;

	fn named(name: &[u8], key: &[u8]) -> Entry {
		CivilopediaEntry::concept(name, key)
	}

	#[test]
	fn the_entries_are_ordered_as_the_original_orders_them() {
		// The German letters spelt out, raised, and a leading "THE " dropped.
		assert_eq!(sorting_name(b"Stra\xdfe \xe4\xf6\xfc"), b"Strasse aeoeue");
		let mut name = b"The Great Library".to_vec();
		drop_article(&mut name);
		assert_eq!(name, b"GREAT LIBRARY");
		let order = |a: &Entry, b: &Entry| civilopedia_compare(a, b);
		assert_eq!(order(&named(b"The Wheel", b"A"), &named(b"wheel", b"A")), 0);
		assert_eq!(
			order(&named(b"Wheel", b"KEY_A"), &named(b"wheel", b"key_b")),
			-1
		);
		assert_eq!(
			order(&named(b"Stra\xdfe", b"A"), &named(b"Strasse", b"A")),
			0
		);
		assert_eq!(order(&named(b"Archer", b"Z"), &named(b"Bowman", b"A")), -1);
		// Bytes past ASCII after it, as strcmp's unsigned ones.
		assert_eq!(order(&named(b"\xe9clair", b"A"), &named(b"Zebra", b"A")), 1);
	}

	#[test]
	fn texts_compare_as_strcmp() {
		assert_eq!(compare_text(b"abc", b"abc"), 0);
		assert_eq!(compare_text(b"abc", b"abd"), -1);
		assert_eq!(compare_text(b"ab", b"abc"), -1);
		assert_eq!(compare_text(b"\x80", b"a"), 1);
	}
}
