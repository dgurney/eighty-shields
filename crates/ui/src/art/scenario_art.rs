//! The interface's art and texts that a scenario's load reads anew
//! (called from 0x0059a760).

use civ3_base::FixedString;
use civ3_base::literals::source::{str_pcx, str_pedia_icons, str_zero};
use civ3_base::text::cstr;
use civ3_engine::files::{TextReader, text_open, text_read_line};
use civ3_engine::flc::Palette;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisors_form::AdvisorsForm;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{copy_art_line, copy_from, cut_from};
use crate::diplomacy_form::{DiplomacyForm, TradableItem, TradableLabel};
use crate::main_screen::MainScreen;
use crate::state::UiCx;

pub mod source_literals {
	/// A name of a path's buffer of 260 bytes, NUL-padded.
	const fn padded(name: &[u8]) -> [u8; 260] {
		let mut out = [0u8; 260];
		let mut k = 0;
		while k < name.len() {
			out[k] = name[k];
			k += 1;
		}
		out
	}

	civ3_base::literal!(pub advisor_background_files: [[u8; 260]; 10] = [
		padded(b"art\\Advisors\\domestic.pcx"),
		padded(b"art\\Advisors\\trade.pcx"),
		padded(b"art\\Advisors\\military.pcx"),
		padded(b"art\\Advisors\\foreign.pcx"),
		padded(b"art\\Advisors\\culture.pcx"),
		padded(b"art\\Advisors\\science_ancient.pcx"),
		padded(b"art\\Advisors\\science_middle.pcx"),
		padded(b"art\\Advisors\\science_industrial_new.pcx"),
		padded(b"art\\Advisors\\science_modern.pcx"),
		padded(b"art\\Advisors\\dialogbox.pcx"),
	]);
	civ3_base::literal!(pub advisor_picture_files: [[u8; 260]; 6] = [
		padded(b"art\\SmallHeads\\popupDomestic.pcx"),
		padded(b"art\\SmallHeads\\popupTrade.pcx"),
		padded(b"art\\SmallHeads\\popupMilitary.pcx"),
		padded(b"art\\SmallHeads\\popupForeign.pcx"),
		padded(b"art\\SmallHeads\\popupCulture.pcx"),
		padded(b"art\\SmallHeads\\popupScience.pcx"),
	]);
	civ3_base::string!(pub str_advisor_exit = b"art\\Advisors\\advisor_EXIT.pcx");
	civ3_base::string!(pub str_advisor_moods = b"ADVISOR_MOODS");
	civ3_base::string!(pub str_advisor_science_industrial = b"art\\Advisors\\science_industrial.pcx");
	civ3_base::string!(pub str_advisor_tab = b"art\\smallheads\\advisor_tab.pcx");
	civ3_base::string!(pub str_advisors_section = b"ADVISORS");
	civ3_base::string!(pub str_citizen_descriptions = b"CITIZEN_DESCRIPTIONS");
	civ3_base::string!(pub str_citizen_unhappy_reasons = b"CITIZEN_UNHAPPY_REASONS");
	civ3_base::string!(pub str_foreign_mystery = b"art\\Advisors\\foreignMYSTERY.pcx");
	civ3_base::string!(pub str_unit_palettes = b"Art\\Units\\Palettes\\ntp");
	civ3_base::string!(pub str_citizen_heads_file_text = b"art\\smallHeads\\popHeads.pcx");
}

fn resolve(cx: &mut UiCx<'_>, name: &[u8]) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, true).to_vec()
}

/// Whether `path` is not the one `kept` keeps, which then keeps it.
fn changed(path: &[u8], kept: &mut FixedString<0x104>) -> bool {
	crate::art_loader::Art::changed(path, kept)
}

/// A section's `N` lines read into `output`, where the section is found.
fn read_lines<const N: usize>(
	cx: &mut UiCx<'_>,
	reader: &mut TextReader,
	file: &[u8],
	section: &[u8],
	output: &mut [FixedString<0x104>; N],
) {
	if reader.open(cx.es, Some(file), Some(section)) {
		return;
	}
	for line in output.iter_mut() {
		copy_art_line(line, &line_or_empty(reader.read_line()));
	}
}

/// The whole of the surface copied into `to`.
fn copy_whole(cx: &mut UiCx<'_>, to: civ3_engine::flc::SpriteRef, surface: &mut Surface) {
	let (w, h) = match surface.jgl_surface {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.get_width() as i32, s.get_height() as i32)
		}
		None => (0, 0),
	};
	copy_from(cx, to, surface, 0, 0, w, h, 1, 1);
}

/// (0x00406540) The units' thirty-two palettes,
/// Art\Units\Palettes\ntp00.pcx to ntp31.pcx, of the units' art: 0, or 7
/// where one fails to read.
pub fn unit_art_load_palettes(cx: &mut UiCx<'_>) -> i32 {
	let mut surface = Surface::new(cx);
	let mut result = 0;
	for k in 0..cx.es.unit_art.palettes.len() {
		let mut path = source_literals::str_unit_palettes.get().to_vec();
		if k < 10 {
			path.extend_from_slice(str_zero.get());
		}
		path.extend_from_slice(k.to_string().as_bytes());
		path.extend_from_slice(str_pcx.get());
		cx.es.temp_str.assign(&path);
		if let Some(old) = cx.es.unit_art.palettes[k].take() {
			Palette::destruct(cx.es, old);
			cx.es.palettes.remove(old);
		}
		let palette = cx.es.palettes.insert(Palette::new());
		cx.es.unit_art.palettes[k] = Some(palette);
		let temp = cx.es.temp_str.view().to_vec();
		let file = resolve(cx, &temp);
		if surface.read_pcx(cx, &file, Some(palette), 0, 0xff, 0) != 0 {
			result = 7;
			break;
		}
	}
	surface.destruct(cx);
	result
}

/// The citizens' art (`InterfaceState::citizen_art`).
pub struct CitizenArts;

impl CitizenArts {
	/// (0x004ab900) Art\SmallHeads\popHeads.pcx: 4 eras by 4 kinds by 10
	/// moods, and the specialists.
	pub fn load_heads(cx: &mut UiCx<'_>) {
		let mut surface = Surface::new(cx);
		CitizenArts::load_heads_with(cx, &mut surface);
		surface.destruct(cx);
	}

	fn load_heads_with(cx: &mut UiCx<'_>, surface: &mut Surface) {
		const rows: [i32; 4] = [1, 0, 3, 2];
		let name = cx.ui.citizen_heads_file.get();
		let file = resolve(cx, name);
		if !changed(&file, &mut cx.ui.citizen_art.heads_file) {
			return;
		}
		surface.read_pcx(cx, &file, None, 0, 0x100, Surface::from_list);
		for era in 0..4u32 {
			for kind in 0..4u32 {
				let y = (rows[kind as usize] + 4 * era as i32) * 50 + 1;
				let mut to = era + 4 * kind;
				let mut x = 1;
				while x < 0x1f5 {
					let sprite = cx.ui.citizen_art.sprites[to as usize].0;
					cut_from(cx, sprite, surface, x, y, 0x31, 0x31, 1, 1);
					x += 50;
					to += 4 * 13;
				}
			}
		}
		for era in 0..4u32 {
			let x = 1 + 50 * era as i32;
			let mut y = 0x321;
			let mut to = 5 * 4 + era;
			let mut i = 0;
			while i < cx.gs.scenario.citizen_count - 1 {
				// A specialist past the sprites (a scenario of more
				// citizens than their 0x208 hold) is cut into none, where
				// the original writes past the art.
				for (at, sx) in [(to, x), (to + 4 * 13 * 5, x + 0xfa)] {
					if let Some(sprite) = cx.ui.citizen_art.sprites.get(at as usize) {
						let sprite = sprite.0;
						cut_from(cx, sprite, surface, sx, y, 0x31, 0x31, 1, 1);
					}
				}
				i += 1;
				y += 50;
				to += 4;
			}
		}
		surface.release_surface(cx.es);
	}

	/// (0x004abb40) The citizens' texts: both sections are read even where
	/// an open fails, as the original reads them.
	pub fn load_texts(cx: &mut UiCx<'_>) {
		let mut reader = TextReader::new();
		CitizenArts::load_texts_with(cx, &mut reader);
		reader.destruct();
	}

	fn load_texts_with(cx: &mut UiCx<'_>, reader: &mut TextReader) {
		let name = cx.ui.citizen_labels_file.get();
		let file = resolve(cx, name);
		if !changed(&file, &mut cx.ui.citizen_art.texts_file) {
			return;
		}
		reader.init(0x104);
		reader.open(
			cx.es,
			Some(&file),
			Some(source_literals::str_citizen_descriptions.get()),
		);
		for k in 0..cx.ui.citizen_art.description_templates.len() {
			let line = line_or_empty(reader.read_line());
			copy_art_line(&mut cx.ui.citizen_art.description_templates[k], &line);
		}
		reader.close();
		reader.open(
			cx.es,
			Some(&file),
			Some(source_literals::str_citizen_unhappy_reasons.get()),
		);
		for k in 0..cx.ui.citizen_art.unhappiness_reasons.len() {
			let line = line_or_empty(reader.read_line());
			copy_art_line(&mut cx.ui.citizen_art.unhappiness_reasons[k], &line);
		}
		reader.close();
	}

	/// (0x004abc80) Both.
	pub fn load(cx: &mut UiCx<'_>) {
		CitizenArts::load_texts(cx);
		CitizenArts::load_heads(cx);
	}
}

impl MainScreen {
	/// The leaders' pictures: 12 a civilization (3 moods by 4 eras), the
	/// foreign advisor's mystery where its PediaIcons entry is missing.
	pub fn load_leaders(cx: &mut UiCx<'_>, id: WindowId) {
		let _ = id;
		let mut surface = Surface::new(cx);
		let count = cx.gs.scenario.civilization_count;
		for i in 0..count {
			let mut to = 12 * i as u32;
			let icons = resolve(cx, str_pedia_icons.get());
			let key = scenario::civilization(cx.gs, i).civilopedia.view().to_vec();
			if text_open(cx.es, Some(&icons), Some(&key)) {
				let mystery = resolve(cx, source_literals::str_foreign_mystery.get());
				surface.read_pcx(cx, &mystery, None, 0, 0x100, Surface::own_palette_mode);
				for _ in 0..12 {
					let sprite = cx.ui.leader_pictures[to as usize];
					copy_from(cx, sprite, &mut surface, 0, 0, 0x72, 0x72, 1, 1);
					to += 1;
				}
			} else {
				text_read_line(cx.es);
				let name = line_or_empty(text_read_line(cx.es));
				let sheet = resolve(cx, &name);
				surface.read_pcx(cx, &sheet, None, 0, 0x100, Surface::from_list);
				let mut x = 0;
				while x < 4 * 0x73 {
					let mut y = 0;
					while y < 3 * 0x73 {
						let sprite = cx.ui.leader_pictures[to as usize];
						cut_from(cx, sprite, &surface, x, y, 0x72, 0x72, 1, 1);
						to += 1;
						y += 0x73;
					}
					x += 0x73;
				}
			}
		}
		surface.destruct(cx);
	}
}

impl AdvisorsForm {
	/// The advisors' tabs' names and moods, of the labels.
	pub fn load_texts(cx: &mut UiCx<'_>, id: WindowId) {
		let mut reader = TextReader::new();
		AdvisorsForm::load_texts_with(cx, id, &mut reader);
		reader.destruct();
	}

	fn load_texts_with(cx: &mut UiCx<'_>, id: WindowId, reader: &mut TextReader) {
		let name = cx.es.labels_file.get();
		let file = resolve(cx, name);
		if !changed(
			&file,
			&mut cx.ui.windows.part_mut::<AdvisorsForm>(id).loaded_labels,
		) {
			return;
		}
		reader.init(0x104);
		let mut tabs = cx.ui.windows.part::<AdvisorsForm>(id).tab_names;
		read_lines(
			cx,
			reader,
			&file,
			source_literals::str_advisors_section.get(),
			&mut tabs,
		);
		cx.ui.windows.part_mut::<AdvisorsForm>(id).tab_names = tabs;
		let mut moods = cx.ui.windows.part::<AdvisorsForm>(id).mood_names;
		read_lines(
			cx,
			reader,
			&file,
			source_literals::str_advisor_moods.get(),
			&mut moods,
		);
		cx.ui.windows.part_mut::<AdvisorsForm>(id).mood_names = moods;
		reader.close();
	}

	/// The advisors' backgrounds, tabs, pictures and close button, each
	/// read where its path changed, then their texts.
	pub fn load(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Surface::new(cx);
		fn form<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut AdvisorsForm {
			cx.ui.windows.part_mut::<AdvisorsForm>(id)
		}
		// The paths that the advisors keep of what they read last.
		#[derive(Clone, Copy)]
		enum Kept {
			Background(usize),
			Picture(usize),
			Tabs,
			Close,
		}
		fn kept(f: &mut AdvisorsForm, which: Kept) -> &mut FixedString<0x104> {
			match which {
				Kept::Background(k) => &mut f.loaded_backgrounds[k],
				Kept::Picture(k) => &mut f.loaded_pictures[k],
				Kept::Tabs => &mut f.loaded_tabs,
				Kept::Close => &mut f.loaded_close,
			}
		}
		// A file read where its path changed: whether it read.
		let read = |cx: &mut UiCx<'_>,
		            surface: &mut Surface,
		            file: &[u8],
		            which: Kept,
		            mode: u32,
		            name: &[u8]|
		 -> bool {
			if !changed(file, kept(form(cx, id), which)) {
				return false;
			}
			surface.read_pcx(cx, name, None, 0, 0x100, mode) == 0
		};
		let backgrounds = *source_literals::advisor_background_files.get();
		for k in 0..10usize {
			let file = resolve(cx, cstr::view(&backgrounds[k]));
			if read(cx, &mut surface, &file, Kept::Background(k), 1, &file) {
				let sprite = form(cx, id).background_sprites[k].0;
				copy_whole(cx, sprite, &mut surface);
			}
		}
		if cx.gs.save_minor < 10 {
			// The original reads by the literal's name rather than the
			// resolved path.
			let name = source_literals::str_advisor_science_industrial.get();
			let file = resolve(cx, name);
			if read(cx, &mut surface, &file, Kept::Background(7), 1, name) {
				let sprite = form(cx, id).background_sprites[7].0;
				copy_whole(cx, sprite, &mut surface);
			}
		}
		let tabs = resolve(cx, source_literals::str_advisor_tab.get());
		if read(cx, &mut surface, &tabs, Kept::Tabs, 2, &tabs) {
			for row in 0..6usize {
				for column in 0..3usize {
					let sprite = form(cx, id).tab_sprites[row][column].0;
					let (x, y) = (0x38 * column as i32, 0x38 * row as i32);
					cut_from(cx, sprite, &surface, x, y, 0x38, 0x38, 1, 1);
				}
			}
		}
		let pictures = *source_literals::advisor_picture_files.get();
		for k in 0..6usize {
			let file = resolve(cx, cstr::view(&pictures[k]));
			if !read(cx, &mut surface, &file, Kept::Picture(k), 2, &file) {
				continue;
			}
			let mut to = 16 * k;
			let mut y = 0x29;
			while y < 0x29 + 4 * 0x96 {
				let mut x = 1;
				while x < 1 + 4 * 0x96 {
					let sprite = form(cx, id).advisor_pictures[to].0;
					cut_from(cx, sprite, &surface, x, y, 0x95, 0x6d, 1, 1);
					to += 1;
					x += 0x96;
				}
				y += 0x96;
			}
		}
		let exit = resolve(cx, source_literals::str_advisor_exit.get());
		if read(cx, &mut surface, &exit, Kept::Close, 2, &exit) {
			for k in 0..3usize {
				let sprite = form(cx, id).close_pictures[k].0;
				cut_from(
					cx,
					sprite,
					&surface,
					1 + 0x1a * k as i32,
					1,
					0x1a,
					0x1e,
					1,
					1,
				);
			}
		}
		AdvisorsForm::load_texts(cx, id);
		surface.destruct(cx);
	}

	/// Its art, and each of its screens'.
	pub fn load_all(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorsForm::load(cx, id);
		for k in 0..8 {
			if let Some(screen) = cx.ui.windows.part::<AdvisorsForm>(id).screens[k] {
				crate::dispatch::load_art(cx, screen);
			}
		}
	}
}

impl DiplomacyForm {
	/// Its art, then its resources' and technologies' tables made anew,
	/// each item with its generated name, then its form reset. A table of a
	/// count of 0 is freed and left none, where the original keeps its
	/// freed pointer.
	pub fn load_tables(cx: &mut UiCx<'_>, id: WindowId) {
		DiplomacyForm::load_art(cx, id);
		let resources = cx.gs.scenario.resource_count;
		let techs = cx.gs.scenario.tech_count;
		for (table, count) in [
			(DiplomacyForm::strategic_resources, resources),
			(DiplomacyForm::luxuries, resources),
			(DiplomacyForm::technologies, techs),
		] {
			let items = &mut cx.ui.windows.part_mut::<DiplomacyForm>(id).items[table as usize];
			*items = None;
			if count != 0 {
				*items = Some(
					(0..count.max(0))
						.map(|_| TradableItem {
							label: TradableLabel::Generated,
							..TradableItem::default()
						})
						.collect(),
				);
			}
		}
		DiplomacyForm::reset_form(cx, id);
	}
}
