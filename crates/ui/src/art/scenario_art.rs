//! The interface's art and texts that a scenario's load reads anew
//! (called from 0x0059a760).

use civ3_base::FixedString;
use civ3_base::literals::source::{STR_PCX, STR_PEDIA_ICONS, STR_ZERO};
use civ3_base::text::cstr;
use civ3_engine::files::{TextReader, text_open, text_read_line};
use civ3_engine::flc::{Civ3Palette, Sprite};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::state::scenario;

use crate::advisors_form::AdvisorWindow;
use crate::art::interface_art::line_or_empty;
use crate::art_loader::{Art, copy_art_line, copy_from, cut_from};
use crate::diplomacy_form::{DiplomacyWindow, NegotiableItem, NegotiableLabel};
use crate::main_screen::Console;
use crate::state::UiCx;

pub mod source_literals {
	use crate::art::interface_art::source_literals::padded;

	pub const ADVISOR_BACKGROUND_FILES: [[u8; 260]; 10] = [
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
	];
	pub const ADVISOR_PICTURE_FILES: [[u8; 260]; 6] = [
		padded(b"art\\SmallHeads\\popupDomestic.pcx"),
		padded(b"art\\SmallHeads\\popupTrade.pcx"),
		padded(b"art\\SmallHeads\\popupMilitary.pcx"),
		padded(b"art\\SmallHeads\\popupForeign.pcx"),
		padded(b"art\\SmallHeads\\popupCulture.pcx"),
		padded(b"art\\SmallHeads\\popupScience.pcx"),
	];
	pub const STR_ADVISOR_EXIT: &[u8] = b"art\\Advisors\\advisor_EXIT.pcx";
	pub const STR_ADVISOR_MOODS: &[u8] = b"ADVISOR_MOODS";
	pub const STR_ADVISOR_SCIENCE_INDUSTRIAL: &[u8] = b"art\\Advisors\\science_industrial.pcx";
	pub const STR_ADVISOR_TAB: &[u8] = b"art\\smallheads\\advisor_tab.pcx";
	pub const STR_ADVISORS_SECTION: &[u8] = b"ADVISORS";
	pub const STR_CITIZEN_DESCRIPTIONS: &[u8] = b"CITIZEN_DESCRIPTIONS";
	pub const STR_CITIZEN_UNHAPPY_REASONS: &[u8] = b"CITIZEN_UNHAPPY_REASONS";
	pub const STR_FOREIGN_MYSTERY: &[u8] = b"art\\Advisors\\foreignMYSTERY.pcx";
	pub const STR_UNIT_PALETTES: &[u8] = b"Art\\Units\\Palettes\\ntp";
	civ3_base::string!(pub STR_CITIZEN_HEADS_FILE_TEXT = b"art\\smallHeads\\popHeads.pcx");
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
fn copy_whole(cx: &mut UiCx<'_>, to: civ3_engine::flc::SpriteRef, surface: &mut Buffer) {
	let (w, h) = match surface.jgl_buffer {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.width() as i32, s.height() as i32)
		}
		None => (0, 0),
	};
	copy_from(cx, to, surface, 0, 0, w, h, 1, 1);
}

/// (0x00406540) The units' thirty-two palettes,
/// Art\Units\Palettes\ntp00.pcx to ntp31.pcx, of the units' art: 0, or 7
/// where one fails to read.
pub fn unit_art_load_palettes(cx: &mut UiCx<'_>) -> i32 {
	let mut surface = Buffer::new(cx);
	let mut result = 0;
	for k in 0..cx.es.unit_art.palettes.len() {
		let mut path = source_literals::STR_UNIT_PALETTES.to_vec();
		if k < 10 {
			path.extend_from_slice(STR_ZERO.get());
		}
		path.extend_from_slice(k.to_string().as_bytes());
		path.extend_from_slice(STR_PCX);
		cx.es.temp_str.assign(&path);
		if let Some(old) = cx.es.unit_art.palettes[k].take() {
			Civ3Palette::destruct(cx.es, old);
			cx.es.palettes.remove(old);
		}
		let palette = cx.es.palettes.insert(Civ3Palette::new());
		cx.es.unit_art.palettes[k] = Some(palette);
		let temp = cx.es.temp_str.view().to_vec();
		let file = Art::resolve(cx, &temp);
		if surface.load_pcx(cx, &file, Some(palette), 0, 0xff, 0) != 0 {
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
	pub fn load_citizen_icons(cx: &mut UiCx<'_>) {
		let mut surface = Buffer::new(cx);
		CitizenArts::load_citizen_icons_with(cx, &mut surface);
		surface.destruct(cx);
	}

	fn load_citizen_icons_with(cx: &mut UiCx<'_>, surface: &mut Buffer) {
		const ROWS: [i32; 4] = [1, 0, 3, 2];
		let name = cx.ui.citizen_heads_file.get();
		let file = Art::resolve(cx, name);
		if !Art::changed(&file, &mut cx.ui.citizen_art.heads_file) {
			return;
		}
		surface.load_pcx(cx, &file, None, 0, 0x100, Buffer::FROM_LIST);
		for era in 0..4u32 {
			for (kind, row) in (0u32..).zip(ROWS) {
				let y = (row + 4 * era as i32) * 50 + 1;
				let first = (era + 4 * kind) as usize;
				for (x, to) in (1..0x1f5).step_by(50).zip((first..).step_by(4 * 13)) {
					let sprite = cx.ui.citizen_art.sprites[to].0;
					cut_from(cx, sprite, surface, x, y, 0x31, 0x31, 1, 1);
				}
			}
		}
		for era in 0..4u32 {
			let x = 1 + 50 * era as i32;
			for i in 0..cx.gs.scenario.citizen_count - 1 {
				let y = 0x321 + 50 * i;
				let to = 5 * 4 + era + 4 * i as u32;
				// A specialist past the sprites (a scenario of more
				// citizens than their 0x208 hold) is cut into none, where
				// the original writes past the art.
				for (at, sx) in [(to, x), (to + 4 * 13 * 5, x + 0xfa)] {
					if let Some(sprite) = cx.ui.citizen_art.sprites.get(at as usize) {
						let sprite = sprite.0;
						cut_from(cx, sprite, surface, sx, y, 0x31, 0x31, 1, 1);
					}
				}
			}
		}
		surface.close(cx.es);
	}

	/// (0x004abb40) The citizens' texts: both sections are read even where
	/// an open fails, as the original reads them.
	pub fn load_labels(cx: &mut UiCx<'_>) {
		let mut reader = TextReader::new();
		CitizenArts::load_labels_with(cx, &mut reader);
		reader.destruct();
	}

	fn load_labels_with(cx: &mut UiCx<'_>, reader: &mut TextReader) {
		let name = cx.ui.citizen_labels_file.get();
		let file = Art::resolve(cx, name);
		if !Art::changed(&file, &mut cx.ui.citizen_art.texts_file) {
			return;
		}
		reader.init(0x104);
		reader.open(
			cx.es,
			Some(&file),
			Some(source_literals::STR_CITIZEN_DESCRIPTIONS),
		);
		for template in &mut cx.ui.citizen_art.description_templates {
			copy_art_line(template, &line_or_empty(reader.read_line()));
		}
		reader.close();
		reader.open(
			cx.es,
			Some(&file),
			Some(source_literals::STR_CITIZEN_UNHAPPY_REASONS),
		);
		for reason in &mut cx.ui.citizen_art.unhappiness_reasons {
			copy_art_line(reason, &line_or_empty(reader.read_line()));
		}
		reader.close();
	}

	/// (0x004abc80) Both.
	pub fn load_resources(cx: &mut UiCx<'_>) {
		CitizenArts::load_labels(cx);
		CitizenArts::load_citizen_icons(cx);
	}
}

impl Console {
	/// The leaders' pictures: 12 a civilization (3 moods by 4 eras), the
	/// foreign advisor's mystery where its PediaIcons entry is missing.
	pub fn load_leaders(cx: &mut UiCx<'_>) {
		let mut surface = Buffer::new(cx);
		let count = cx.gs.scenario.civilization_count;
		while cx.ui.leader_pictures.len() < 12 * count as usize {
			cx.ui
				.leader_pictures
				.push(cx.es.sprites.insert(Sprite::new()));
		}
		for i in 0..count {
			let first = (12 * i as u32) as usize;
			let icons = Art::resolve(cx, STR_PEDIA_ICONS);
			let key = scenario::civilization(cx.gs, i).civilopedia.view().to_vec();
			let sheet = if text_open(cx.es, Some(&icons), Some(&key)) {
				cx.gs.extra_icon(&key, 1).map(<[u8]>::to_vec)
			} else {
				text_read_line(cx.es);
				Some(line_or_empty(text_read_line(cx.es)))
			};
			let Some(name) = sheet else {
				let mystery = Art::resolve(cx, source_literals::STR_FOREIGN_MYSTERY);
				surface.load_pcx(cx, &mystery, None, 0, 0x100, Buffer::OWN_PALETTE_MODE);
				for to in first..first + 12 {
					let sprite = cx.ui.leader_pictures[to];
					copy_from(cx, sprite, &mut surface, 0, 0, 0x72, 0x72, 1, 1);
				}
				continue;
			};
			let sheet = Art::resolve(cx, &name);
			surface.load_pcx(cx, &sheet, None, 0, 0x100, Buffer::FROM_LIST);
			// Four columns of three, each 0x73 pixels apart.
			let cells =
				(0..4).flat_map(|column| (0..3).map(move |row| (column * 0x73, row * 0x73)));
			for (to, (x, y)) in (first..).zip(cells) {
				let sprite = cx.ui.leader_pictures[to];
				cut_from(cx, sprite, &surface, x, y, 0x72, 0x72, 1, 1);
			}
		}
		surface.destruct(cx);
	}
}

impl AdvisorWindow {
	/// The advisors' tabs' names and moods, of the labels.
	pub fn load_texts(cx: &mut UiCx<'_>, id: WindowId) {
		let mut reader = TextReader::new();
		AdvisorWindow::load_texts_with(cx, id, &mut reader);
		reader.destruct();
	}

	fn load_texts_with(cx: &mut UiCx<'_>, id: WindowId, reader: &mut TextReader) {
		let name = cx.es.labels_file.get();
		let file = Art::resolve(cx, name);
		if !Art::changed(
			&file,
			&mut cx.ui.windows.part_mut::<AdvisorWindow>(id).loaded_labels,
		) {
			return;
		}
		reader.init(0x104);
		let mut tabs = cx.ui.windows.part::<AdvisorWindow>(id).tab_names;
		read_lines(
			cx,
			reader,
			&file,
			source_literals::STR_ADVISORS_SECTION,
			&mut tabs,
		);
		cx.ui.windows.part_mut::<AdvisorWindow>(id).tab_names = tabs;
		let mut moods = cx.ui.windows.part::<AdvisorWindow>(id).mood_names;
		read_lines(
			cx,
			reader,
			&file,
			source_literals::STR_ADVISOR_MOODS,
			&mut moods,
		);
		cx.ui.windows.part_mut::<AdvisorWindow>(id).mood_names = moods;
		reader.close();
	}

	/// The advisors' backgrounds, tabs, pictures and close button, each
	/// read where its path changed, then their texts.
	pub fn load(cx: &mut UiCx<'_>, id: WindowId) {
		let mut surface = Buffer::new(cx);
		fn form<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut AdvisorWindow {
			cx.ui.windows.part_mut::<AdvisorWindow>(id)
		}
		// The paths that the advisors keep of what they read last.
		#[derive(Clone, Copy)]
		enum Kept {
			Background(usize),
			Picture(usize),
			Tabs,
			Close,
		}
		fn kept(f: &mut AdvisorWindow, which: Kept) -> &mut FixedString<0x104> {
			match which {
				Kept::Background(k) => &mut f.loaded_backgrounds[k],
				Kept::Picture(k) => &mut f.loaded_pictures[k],
				Kept::Tabs => &mut f.loaded_tabs,
				Kept::Close => &mut f.loaded_close,
			}
		}
		// A file read where its path changed: whether it read.
		let read = |cx: &mut UiCx<'_>,
		            surface: &mut Buffer,
		            file: &[u8],
		            which: Kept,
		            mode: u32,
		            name: &[u8]|
		 -> bool {
			if !Art::changed(file, kept(form(cx, id), which)) {
				return false;
			}
			surface.load_pcx(cx, name, None, 0, 0x100, mode) == 0
		};
		for (k, background) in source_literals::ADVISOR_BACKGROUND_FILES.iter().enumerate() {
			let file = Art::resolve(cx, cstr::view(background));
			if read(cx, &mut surface, &file, Kept::Background(k), 1, &file) {
				let sprite = form(cx, id).background_sprites[k].0;
				copy_whole(cx, sprite, &mut surface);
			}
		}
		if cx.gs.save_minor < 10 {
			// The original reads by the literal's name rather than the
			// resolved path.
			let name = source_literals::STR_ADVISOR_SCIENCE_INDUSTRIAL;
			let file = Art::resolve(cx, name);
			if read(cx, &mut surface, &file, Kept::Background(7), 1, name) {
				let sprite = form(cx, id).background_sprites[7].0;
				copy_whole(cx, sprite, &mut surface);
			}
		}
		let tabs = Art::resolve(cx, source_literals::STR_ADVISOR_TAB);
		if read(cx, &mut surface, &tabs, Kept::Tabs, 2, &tabs) {
			for row in 0..6usize {
				for column in 0..3usize {
					let sprite = form(cx, id).tab_sprites[row][column].0;
					let (x, y) = (0x38 * column as i32, 0x38 * row as i32);
					cut_from(cx, sprite, &surface, x, y, 0x38, 0x38, 1, 1);
				}
			}
		}
		for (k, picture) in source_literals::ADVISOR_PICTURE_FILES.iter().enumerate() {
			let file = Art::resolve(cx, cstr::view(picture));
			if !read(cx, &mut surface, &file, Kept::Picture(k), 2, &file) {
				continue;
			}
			// Four rows of four, each 0x96 pixels apart.
			let cells = (0..4)
				.flat_map(|row| (0..4).map(move |column| (1 + column * 0x96, 0x29 + row * 0x96)));
			for (to, (x, y)) in (16 * k..).zip(cells) {
				let sprite = form(cx, id).advisor_pictures[to].0;
				cut_from(cx, sprite, &surface, x, y, 0x95, 0x6d, 1, 1);
			}
		}
		let exit = Art::resolve(cx, source_literals::STR_ADVISOR_EXIT);
		if read(cx, &mut surface, &exit, Kept::Close, 2, &exit) {
			for k in 0..3 {
				let sprite = form(cx, id).close_pictures[k as usize].0;
				cut_from(cx, sprite, &surface, 1 + 0x1a * k, 1, 0x1a, 0x1e, 1, 1);
			}
		}
		AdvisorWindow::load_texts(cx, id);
		surface.destruct(cx);
	}

	/// Its art, and each of its screens'.
	pub fn load_all(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorWindow::load(cx, id);
		for k in 0..8 {
			if let Some(screen) = cx.ui.windows.part::<AdvisorWindow>(id).screens[k] {
				crate::dispatch::on_advisor_reload(cx, screen);
			}
		}
	}
}

impl DiplomacyWindow {
	/// Its art, then its resources' and technologies' tables made anew,
	/// each item with its generated name, then its form reset. A table of a
	/// count of 0 is freed and left none, where the original keeps its
	/// freed pointer.
	pub fn load_tables(cx: &mut UiCx<'_>, id: WindowId) {
		DiplomacyWindow::load_art(cx, id);
		let resources = cx.gs.scenario.resource_count;
		let techs = cx.gs.scenario.tech_count;
		for (table, count) in [
			(DiplomacyWindow::STRATEGIC_RESOURCES, resources),
			(DiplomacyWindow::LUXURIES, resources),
			(DiplomacyWindow::TECHNOLOGIES, techs),
		] {
			let items = (count != 0).then(|| {
				(0..count.max(0))
					.map(|_| NegotiableItem {
						label: NegotiableLabel::Generated,
						..NegotiableItem::default()
					})
					.collect()
			});
			cx.ui.windows.part_mut::<DiplomacyWindow>(id).items[table as usize] = items;
		}
		DiplomacyWindow::reset_form(cx, id);
	}
}

#[test]
fn player_text_is_visible_in_every_unit_palette() {
	use civ3_engine::state::EngineState;
	use civ3_game::player::Leader;
	use civ3_game::state::GameState;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let _files = crate::testing::files(install.into(), civ3_io::vfs::GAME_FOLDER, None);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(crate::state::InterfaceState::new(&mut es));
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).expect("the graphics object");
	cx.es.color_key = 0x8000_7c1f;
	assert_eq!(unit_art_load_palettes(&mut cx), 0);
	for scheme in 0..cx.es.unit_art.palettes.len() {
		cx.gs.players[1].colour = scheme as i32;
		let palette = cx.es.unit_art.palettes[scheme].unwrap();
		let handle = cx.es.palettes[palette].jgl_palette.unwrap();
		let palette = &mut cx.es.jgl_state.palettes[handle];
		civ3_jgl::palette::update_tables(palette);
		let pixel = |index: usize| 0x8000_0000 | u32::from(palette.rgb555_table()[index]);
		let (color, text, dark, contrast) = (pixel(0x42), pixel(0x43), pixel(0x44), pixel(0x45));
		assert_eq!(Leader::color(&mut cx.rules(), 1), color, "palette {scheme}");
		assert_eq!(
			Leader::text_color(&mut cx.rules(), 1),
			text,
			"palette {scheme}"
		);
		assert_eq!(
			Leader::text_dark_color(&mut cx.rules(), 1),
			dark,
			"palette {scheme}"
		);
		let visible = Leader::text_contrast_color(&mut cx.rules(), 1);
		assert_ne!(visible, cx.es.color_key, "palette {scheme}");
		assert_eq!(
			visible,
			if contrast == cx.es.color_key {
				dark
			} else {
				contrast
			},
			"palette {scheme}"
		);
		if scheme == 23 {
			assert_eq!(contrast, cx.es.color_key);
			assert_ne!(visible, color);
		}
	}
}
