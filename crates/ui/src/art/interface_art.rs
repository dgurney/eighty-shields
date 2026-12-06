//! The art the interface loads at the start and after a scenario loads (the
//! cities', units', advisors' and buildings' pictures, the main screen's
//! interface's), the buildings' art records, and the font table's static.

use civ3_base::FixedString;
use civ3_base::crt::strings::{is_digit, read_decimal};
use civ3_base::literals::source::{str_none, str_pedia_icons, str_pedia_icons_missing_entry};
use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontTable;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::snippets::text_param_string;
use civ3_engine::sprites::shade_tables_make;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::art_loader::{Art, copy_art_line, copy_from};
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::interface_art::ImprovementArt;
use crate::main_screen::MainGui;
use crate::popup::error_message::error_message;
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

	civ3_base::literal!(pub interface_box_files: [[u8; 260]; 6] = [
		padded(b"art\\interface\\box right color.pcx"),
		padded(b"art\\interface\\box right alpha.pcx"),
		padded(b"art\\interface\\box left color.pcx"),
		padded(b"art\\interface\\box left alpha.pcx"),
		padded(b"art\\interface\\box trans color.pcx"),
		padded(b"art\\interface\\box trans alpha.pcx"),
	]);
	civ3_base::string!(pub str_art_global_warming = b"art\\interface\\GlobalWarming.pcx");
	civ3_base::string!(pub str_button_alpha = b"art\\interface\\ButtonAlpha.pcx");
	civ3_base::string!(pub str_city_destroyed = b"art\\Cities\\destroy.pcx");
	civ3_base::string!(pub str_console_buttons = b"art\\interface\\consoleButtons.pcx");
	civ3_base::string!(pub str_cycle_alpha = b"art\\interface\\x_cycle button alpha.pcx");
	civ3_base::string!(pub str_cycle_normal = b"art\\interface\\x_cycle button normal.pcx");
	civ3_base::string!(pub str_cycle_rollover = b"art\\interface\\x_cycle button rollover.pcx");
	civ3_base::string!(pub str_cycle_select = b"art\\interface\\x_cycle button select.pcx");
	civ3_base::string!(pub str_domestic_icons_aux = b"art\\Advisors\\domestic_icons_aux.pcx");
	civ3_base::string!(pub str_explosion_palette = b"Art\\ExplosionPalette.pcx");
	civ3_base::string!(pub str_foreign_tabs = b"art\\Advisors\\foreignTAB.pcx");
	civ3_base::string!(pub str_game_end = b"art\\interface\\gameEnd.pcx");
	civ3_base::string!(pub str_highlighted_buttons = b"art\\interface\\HighlightedButtons.pcx");
	civ3_base::string!(pub str_interface_labels = b"INTERFACE_LABELS");
	civ3_base::string!(pub str_menu_buttons = b"art\\interface\\menuButtons.pcx");
	civ3_base::string!(pub str_menu_buttons_alpha = b"art\\interface\\menuButtonsAlpha.pcx");
	civ3_base::string!(pub str_more_civs_button = b"art\\Advisors\\MoreCivs_but.pcx");
	civ3_base::string!(pub str_movement_leds = b"art\\interface\\MovementLED.pcx");
	civ3_base::string!(pub str_next_turn_alpha = b"art\\interface\\nextturn states alpha.pcx");
	civ3_base::string!(pub str_next_turn_color = b"art\\interface\\nextturn states color.pcx");
	civ3_base::string!(pub str_norm_buttons = b"art\\interface\\NormButtons.pcx");
	civ3_base::string!(pub str_planes = b"art\\units\\planes.pcx");
	civ3_base::string!(pub str_player_list_arrow_alpha = b"art\\multiplayer\\x_playerlist arrow_alpha.pcx");
	civ3_base::string!(pub str_player_list_arrows_rollover = b"art\\multiplayer\\x_playerlist arrows rollover.pcx");
	civ3_base::string!(pub str_player_list_arrows_select = b"art\\multiplayer\\x_playerlist arrows select.pcx");
	civ3_base::string!(pub str_player_list_bar = b"art\\multiplayer\\x_playerlist bar.pcx");
	civ3_base::string!(pub str_player_list_parts = b"art\\multiplayer\\x_playerlist parts.pcx");
	civ3_base::string!(pub str_rollover_buttons = b"art\\interface\\RollOverButtons.pcx");
	civ3_base::string!(pub str_small_planes = b"art\\units\\s_planes.pcx");
	civ3_base::string!(pub str_unit_actions = b"UNIT_ACTIONS");
	civ3_base::string!(pub str_units_32 = b"Art\\units\\units_32.PCX");
	civ3_base::string!(pub str_city_icons_file_text = b"art\\Cities\\city icons.pcx");
	civ3_base::string!(pub str_main_gui_labels = b"text\\labels.txt");
}

/// The texts of a reader's line: an empty one where it reads none, where
/// the original faults on the null line of a file ended early.
pub(crate) fn line_or_empty(line: Option<&[u8]>) -> Vec<u8> {
	line.map_or_else(Vec::new, <[u8]>::to_vec)
}

const culture_groups: [&[u8]; 5] = [b"AMER", b"EURO", b"ROMAN", b"MIDEAST", b"ASIAN"];

/// The font table's static constructor and its exit destructor.
pub fn font_table_static_initialize(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.font_table = DrawingFontTable::default();
	at_exit(cx, ExitDestroyer::font_table_static_destroy)
}

pub fn font_table_static_destroy(cx: &mut UiCx<'_>) {
	cx.ui.font_table = DrawingFontTable::default();
}

/// (0x0054b9a0) The art that the start-up loads before the main menu: the
/// title's and popups', the explosions' shade tables made anew, the shared
/// controls' and the cursors'.
pub fn startup_load_art(cx: &mut UiCx<'_>) {
	crate::screens::front_end::title_load_art(cx);
	cx.gs.scenario.explosion_palette = None;
	let path = Art::resolve(cx, source_literals::str_explosion_palette.get());
	let mut tables = cx.gs.scenario.explosion_palette.take();
	shade_tables_make(cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
	crate::controls::control_art::controls_load_art(cx);
	crate::controls::control_art::cursors_load_art(cx);
}

/// (0x0054b9f0) The interface's art, loaded at the start and after a
/// scenario loads.
pub fn interface_load_art(cx: &mut UiCx<'_>) {
	startup_load_art(cx);
	cities_load_art(cx);
	domestic_load_aux_icon(cx);
	cities_load_icons(cx);
	movement_leds_load(cx);
	foreign_advisor_load_art(cx);
	improvement_art_load(cx, None);
	crate::map::map_renderer::load_images(cx);
	units_load_art(cx);
}

/// (0x005497d0) The cities' pictures, for each of the five culture groups:
/// Art\Cities\r<group>.pcx's three sizes by four eras and <group>WALL.pcx's
/// walls by era; and Art\Cities\destroy.pcx's three.
pub fn cities_load_art(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	cities_load_art_with(cx, &mut art);
	art.end(cx);
}

fn cities_load_art_with(cx: &mut UiCx<'_>, art: &mut Art) {
	for group in 0..5u32 {
		let mut name = b"Art\\Cities\\r".to_vec();
		name.extend_from_slice(culture_groups[group as usize]);
		name.extend_from_slice(b".pcx");
		cx.es.temp_str.assign(&name);
		let temp = cx.es.temp_str.view().to_vec();
		let path = Art::resolve(cx, &temp);
		if Art::changed(&path, &mut cx.ui.loaded_city_art) {
			art.read(cx, &path);
			let (w, h) = (art.width(cx) / 3, art.height(cx) / 4);
			for era in 0..4 {
				for size in 0..3 {
					let k = ((size as u32 * 4 + era as u32) * 5 + group) as usize;
					let sprite = cx.ui.city_sprites[k];
					art.cut(cx, sprite, size * w, era * h, w, h, 1);
				}
			}
		}
		let mut name = b"Art\\Cities\\".to_vec();
		name.extend_from_slice(culture_groups[group as usize]);
		name.extend_from_slice(b"WALL.pcx");
		cx.es.temp_str.assign(&name);
		let temp = cx.es.temp_str.view().to_vec();
		let path = Art::resolve(cx, &temp);
		if Art::changed(&path, &mut cx.ui.loaded_city_walls) {
			art.read(cx, &path);
			let h = art.height(cx) / 4;
			for era in 0..4 {
				// city_wall_sprites, the 20 after the cities' 60.
				let sprite = cx.ui.city_sprites[60 + (era as u32 * 5 + group) as usize];
				let width = art.width(cx);
				art.cut(cx, sprite, 0, era * h, width, h, 1);
			}
		}
	}
	let path = Art::resolve(cx, source_literals::str_city_destroyed.get());
	if Art::changed(&path, &mut cx.ui.loaded_city_destroyed) {
		art.read(cx, &path);
		let (h, w) = (art.height(cx), art.width(cx) / 3);
		for k in 0..3 {
			let sprite = cx.ui.destroyed_city_sprites[k];
			art.cut(cx, sprite, k as i32 * w, 0, w, h, 1);
		}
	}
}

/// (0x0054a2c0) The units' icons of Art\units\units_32.PCX, 33 pixels
/// apart, made anew where the scenario has unit types; and the six pictures
/// each of planes.pcx and s_planes.pcx.
pub fn units_load_art(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	units_load_art_with(cx, &mut art);
	art.end(cx);
}

fn units_load_art_with(cx: &mut UiCx<'_>, art: &mut Art) {
	units_free_icons(cx);
	if cx.gs.scenario.unit_type_count != 0 {
		let path = Art::resolve(cx, source_literals::str_units_32.get());
		art.read(cx, &path);
		art.transparent(cx);
		let (across, down) = (art.width(cx) / 0x21, art.height(cx) / 0x21);
		if across != 0 && down != 0 {
			let n = down * across;
			let icons: Vec<SpriteRef> = (0..n.max(0))
				.map(|_| cx.es.sprites.insert(Sprite::new()))
				.collect();
			cx.ui.unit_icons = Some(icons.clone());
			for (k, &sprite) in icons.iter().enumerate() {
				let k = k as i32;
				art.cut(
					cx,
					sprite,
					k % across * 0x21 + 1,
					k / across * 0x21 + 1,
					0x20,
					0x20,
					0,
				);
			}
		}
		art.release(cx);
	}
	for (name, small) in [
		(source_literals::str_planes.get(), false),
		(source_literals::str_small_planes.get(), true),
	] {
		let path = Art::resolve(cx, name);
		art.read(cx, &path);
		for k in 0..6 {
			let sprite = if small {
				cx.ui.small_plane_sprites[k]
			} else {
				cx.ui.plane_sprites[k]
			};
			art.cut(cx, sprite, k as i32 * 0x4e + 1, 1, 0x4d, 0x47, 1);
		}
		art.release(cx);
	}
}

/// The units' icons deleted through their vector deleting destructor
/// (flags 3: an array, freed).
pub(crate) fn units_free_icons(cx: &mut UiCx<'_>) {
	if let Some(icons) = cx.ui.unit_icons.take() {
		for &sprite in icons.iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites.remove(sprite);
		}
	}
}

/// (0x0054ac00) The domestic advisor's treasury icon, of
/// art\Advisors\domestic_icons_aux.pcx.
pub fn domestic_load_aux_icon(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	domestic_load_aux_icon_with(cx, &mut art);
	art.end(cx);
}

fn domestic_load_aux_icon_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::str_domestic_icons_aux.get());
	if !Art::changed(&path, &mut cx.ui.loaded_domestic_aux_icon) {
		return;
	}
	art.read(cx, &path);
	let sprite = cx.ui.domestic_gold_icon;
	art.cut(cx, sprite, 0, 0, 0x13, 0x22, 1);
	art.release(cx);
}

/// (0x0054acd0) The foreign advisor's: its three tabs of foreignTAB.pcx and
/// the three states of MoreCivs_but.pcx.
pub fn foreign_advisor_load_art(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	foreign_advisor_load_art_with(cx, &mut art);
	art.end(cx);
}

fn foreign_advisor_load_art_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::str_foreign_tabs.get());
	if Art::changed(&path, &mut cx.ui.loaded_foreign_tabs) {
		art.read(cx, &path);
		art.transparent(cx);
		let (tab, trade, deals) = (
			cx.ui.foreign_tab_sprite,
			cx.ui.foreign_trade_tab_sprite,
			cx.ui.foreign_deals_sprite,
		);
		art.cut(cx, tab, 0, 0, 0xe0, 0xed, 1);
		art.cut(cx, trade, 0xe0, 0, 0xe0, 0xed, 1);
		art.cut(cx, deals, 0x1c0, 0, 0xe0, 0xed, 1);
		art.release(cx);
	}
	let path = Art::resolve(cx, source_literals::str_more_civs_button.get());
	if Art::changed(&path, &mut cx.ui.loaded_more_civs_button) {
		art.read(cx, &path);
		for k in 0..3 {
			let sprite = cx.ui.advisor_button_sprites[k];
			art.cut(cx, sprite, 2, 3 + k as i32 * 0x3c, 0x94, 0x1a, 1);
		}
		art.release(cx);
	}
}

/// (0x0054b780) The three icons of art\Cities\city icons.pcx [what: not
/// known].
pub fn cities_load_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	cities_load_icons_with(cx, &mut art);
	art.end(cx);
}

fn cities_load_icons_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let name = cx.ui.city_icons_file.get();
	let path = Art::resolve(cx, name);
	if !Art::changed(&path, &mut cx.ui.loaded_city_icons) {
		return;
	}
	art.read(cx, &path);
	for k in 0..3 {
		let sprite = cx.ui.city_icon_sprites[k];
		art.cut(cx, sprite, 1 + k as i32 * 0x13, 1, 0x12, 0x12, 1);
	}
	art.release(cx);
}

/// (0x0054b890) The units' movement LEDs' three states, of
/// art\interface\MovementLED.pcx, cut only where it is read.
pub fn movement_leds_load(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	movement_leds_load_with(cx, &mut art);
	art.end(cx);
}

fn movement_leds_load_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::str_movement_leds.get());
	if !Art::changed(&path, &mut cx.ui.loaded_movement_leds) {
		return;
	}
	if art.read(cx, &path) == 0 {
		for k in 0..3 {
			let sprite = cx.ui.movement_led_sprites[k];
			art.cut(cx, sprite, 1 + k as i32 * 0xe, 1, 6, 6, 1);
		}
	}
	art.release(cx);
}

/// (0x0054c5c0) The improvements' art destroyed and freed.
pub fn improvement_art_free(cx: &mut UiCx<'_>) {
	if let Some(records) = cx.ui.improvement_art.take() {
		for record in records.into_iter().rev() {
			record.destruct(cx.es);
		}
	}
}

/// (0x0054bef0) The buildings' art made anew from `file` (Text\PediaIcons.txt
/// where it is none), a record per building: its #ICON_<key> entry's kind
/// (SINGLE, ERA or CULTURE), its number where the next line starts with a
/// digit, and its large then small pictures' paths, a line each (a line
/// that starts with '#' or is empty, none). An entry not found is an error
/// box (PEDIAICONS_MISSING_ENTRY, of Text\PediaIcons.txt whatever `file`
/// is) and a single record without pictures.
pub fn improvement_art_load(cx: &mut UiCx<'_>, file: Option<&[u8]>) {
	let mut reader = TextReader::new();
	// The scratch surface the original constructs (and nothing uses), where
	// its frame has it.
	let mut surface = Surface::new(cx);
	improvement_art_load_with(cx, file, &mut reader);
	surface.destruct(cx);
	reader.destruct();
}

fn improvement_art_load_with(cx: &mut UiCx<'_>, file: Option<&[u8]>, reader: &mut TextReader) {
	reader.init(0x400);
	let name = file.unwrap_or(str_pedia_icons.get()).to_vec();
	improvement_art_free(cx);
	let count = cx.gs.scenario.building_count;
	if count != 0 {
		let records: Vec<ImprovementArt> = (0..count.max(0))
			.map(|_| ImprovementArt::new(cx.es))
			.collect();
		cx.ui.improvement_art = Some(records);
	}
	let mut k = 0;
	while k < cx.gs.scenario.building_count {
		let mut key = b"ICON_".to_vec();
		key.extend_from_slice(scenario::building(cx.gs, k).civilopedia.view());
		cx.es.temp_str.assign(&key);
		let entry = cx.es.temp_str.view().to_vec();
		let path = Scenario::resolve(&mut cx.rules(), &name, true).to_vec();
		if reader.open(cx.es, Some(&path), Some(&entry)) {
			let list = Scenario::resolve(&mut cx.rules(), str_pedia_icons.get(), true).to_vec();
			text_param_string(cx.es, 0, &list, -1, -1);
			text_param_string(cx.es, 1, &entry, -1, -1);
			error_message(cx, str_pedia_icons_missing_entry.get(), 1);
			ImprovementArt::init(cx, k, ImprovementArt::single, k);
			k += 1;
			continue;
		}
		let kind = line_or_empty(reader.read_line());
		match &kind[..] {
			b"SINGLE" => {
				let line = line_or_empty(reader.read_line());
				let first = init(cx, reader, ImprovementArt::single, k, line);
				names(cx, reader, k, first, 1);
				record(cx, k).unknown_08 = 0;
			}
			b"ERA" => {
				let line = line_or_empty(reader.read_line());
				let first = init(cx, reader, ImprovementArt::by_era, k, line);
				let eras = cx.gs.scenario.era_count;
				names(cx, reader, k, first, eras);
			}
			b"CULTURE" => {
				let line = line_or_empty(reader.read_line());
				let first = init(cx, reader, ImprovementArt::by_culture, k, line);
				names(cx, reader, k, first, ImprovementArt::cultures as i32);
			}
			_ => {}
		}
		k += 1;
	}
	reader.close();
}

fn record<'a>(cx: &'a mut UiCx<'_>, k: i32) -> &'a mut ImprovementArt {
	&mut cx
		.ui
		.improvement_art
		.as_mut()
		.expect("the records are made")[k as u32 as usize]
}

/// The record's set-up for its kind: the number is the line's where it
/// starts with a digit (the next line then the first picture's), else the
/// building's index.
fn init(cx: &mut UiCx<'_>, reader: &mut TextReader, kind: i32, k: i32, at: Vec<u8>) -> Vec<u8> {
	if is_digit(cstr::view(&at).first().copied().unwrap_or(0) as i8) {
		ImprovementArt::init(cx, k, kind, read_decimal(&at));
		return line_or_empty(reader.read_line());
	}
	ImprovementArt::init(cx, k, kind, k);
	at
}

/// A name kept: none ("") for a line that starts with '#' or is empty.
fn keep(at: &[u8]) -> Vec<u8> {
	match at.first() {
		None | Some(b'#') | Some(0) => str_none.get().to_vec(),
		Some(_) => cstr::view(at).to_vec(),
	}
}

/// The record's `n` large pictures' paths, the first given, then its `n`
/// small ones'.
fn names(cx: &mut UiCx<'_>, reader: &mut TextReader, k: i32, first: Vec<u8>, n: i32) {
	let mut at = first;
	for i in 0..n.max(0) {
		if i > 0 {
			at = line_or_empty(reader.read_line());
		}
		set_name(record(cx, k), true, i, keep(&at));
	}
	for i in 0..n.max(0) {
		let line = line_or_empty(reader.read_line());
		set_name(record(cx, k), false, i, keep(&line));
	}
}

/// A name at `i` of the record's large or small array, which `init` made
/// of the count the names are read by.
fn set_name(record: &mut ImprovementArt, large: bool, i: i32, name: Vec<u8>) {
	let table = if large {
		&mut record.large
	} else {
		&mut record.small
	};
	table.as_mut().expect("init made the record's names")[i as u32 as usize] = Some(name);
}

impl ImprovementArt {
	/// (0x0054bba0) Record `k`'s set-up for `kind`: its kind and number,
	/// its unknown_08 -1, and for the three kinds its arrays of names of
	/// one, of the scenario's eras and of the culture groups, null; an era's
	/// array is made only where the scenario has eras.
	pub fn init(cx: &mut UiCx<'_>, k: i32, kind: i32, number: i32) {
		let eras = cx.gs.scenario.era_count;
		let r = record(cx, k);
		r.kind = kind;
		r.number = number;
		r.unknown_08 = -1;
		let count = match kind {
			ImprovementArt::single => Some(1),
			ImprovementArt::by_era => (eras != 0).then_some(eras.max(0) as usize),
			ImprovementArt::by_culture => Some(ImprovementArt::cultures as usize),
			_ => None,
		};
		if let Some(count) = count {
			r.small = Some(vec![None; count]);
			r.large = Some(vec![None; count]);
		}
	}

	/// (0x0054bcc0) The path of record `k`'s picture for `player`, its
	/// large one with `large`: the empty text where it has none. A player's
	/// era or culture group past the record's names (a culture group past
	/// the editor's five) has none, where the original reads past the
	/// array.
	pub fn path(cx: &mut UiCx<'_>, k: i32, player: i32, large: bool) -> Vec<u8> {
		let at_least_0 = |v: i32| if v < 1 { 0u32 } else { v as u32 };
		let kind = record(cx, k).kind;
		let index = match kind {
			ImprovementArt::single => 0,
			ImprovementArt::by_era => at_least_0(cx.gs.players[player as u32 as usize].era),
			ImprovementArt::by_culture => {
				let race = cx.gs.players[player as u32 as usize].race;
				at_least_0(scenario::civilization(cx.gs, race).culture_group)
			}
			_ => return str_none.get().to_vec(),
		};
		let r = record(cx, k);
		let table = if large { &r.large } else { &r.small };
		table
			.as_ref()
			.and_then(|t| t.get(index as usize))
			.and_then(|name| name.clone())
			.unwrap_or_else(|| str_none.get().to_vec())
	}

	/// (0x0054bde0) Record `k`'s icon for `player`: the picture its path
	/// names, the large one of 128 by 128 or the small one of 32 by 32, cut
	/// into its sprite, which it returns. The surface it is read into is a
	/// surface of the original's frame, destroyed as it returns.
	pub fn load_icon(cx: &mut UiCx<'_>, k: i32, player: i32, large: bool) -> SpriteRef {
		let mut surface = Surface::new(cx);
		let path = ImprovementArt::path(cx, k, player, large);
		let file = Scenario::resolve(&mut cx.rules(), &path, true).to_vec();
		surface.read_pcx(cx, &file, None, 0, 0x100, Surface::own_palette_mode);
		let size = if large { 0x80 } else { 0x20 };
		let sprite = record(cx, k).sprite.0;
		copy_from(cx, sprite, &mut surface, 0, 0, size, size, 1, 1);
		surface.destruct(cx);
		sprite
	}
}

impl MainGui {
	/// (0x00556670) The main screen's interface's art: Text\labels.txt's
	/// #INTERFACE_LABELS and #UNIT_ACTIONS, and the pictures of
	/// art\interface and art\multiplayer it cuts into its sprites, each read
	/// only where the scenario resolves it to another path than the one it
	/// read last.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut art = Art::new(cx);
		let mut reader = TextReader::new();
		MainGui::load_art_with(cx, id, &mut art, &mut reader);
		reader.destruct();
		art.end(cx);
	}

	fn load_art_with(cx: &mut UiCx<'_>, id: WindowId, art: &mut Art, reader: &mut TextReader) {
		let labels = Art::resolve(cx, source_literals::str_main_gui_labels.get());
		if Art::changed(
			&labels,
			&mut cx.ui.windows.part_mut::<MainGui>(id).loaded_labels,
		) {
			for label in cx.ui.windows.part_mut::<MainGui>(id).labels.iter_mut() {
				label.data_mut()[0] = 0;
			}
			reader.init(0x104);
			if !reader.open(
				cx.es,
				Some(&labels),
				Some(source_literals::str_interface_labels.get()),
			) {
				for k in 0..26 {
					let line = line_or_empty(reader.read_line());
					copy_art_line(&mut cx.ui.windows.part_mut::<MainGui>(id).labels[k], &line);
				}
			}
			if !reader.open(
				cx.es,
				Some(&labels),
				Some(source_literals::str_unit_actions.get()),
			) {
				for k in 0..59 {
					let line = line_or_empty(reader.read_line());
					copy_art_line(
						&mut cx.ui.windows.part_mut::<MainGui>(id).unit_actions[k],
						&line,
					);
				}
			}
			reader.close();
		}
		fn gui_of<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainGui {
			cx.ui.windows.part_mut::<MainGui>(id)
		}
		let image =
			|cx: &mut UiCx<'_>, k: u32| -> SpriteRef { gui_of(cx, id).images[k as usize].0 };
		// A picture read where its path changed.
		let load = |cx: &mut UiCx<'_>,
		            art: &mut Art,
		            name: &[u8],
		            loaded: fn(&mut MainGui) -> &mut FixedString<0x104>|
		 -> bool {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, loaded(gui_of(cx, id))) {
				return false;
			}
			art.read(cx, &path);
			true
		};
		if load(cx, art, source_literals::str_menu_buttons.get(), |g| {
			&mut g.loaded_menu_buttons[0]
		}) {
			for row in 0..3u32 {
				let y = 1 + row as i32 * 0x3c;
				let s = image(cx, MainGui::menu_first_images + row);
				art.cut(cx, s, 1, y, 0x24, 0x1e, 0);
				let s = image(cx, MainGui::menu_second_images + row);
				art.cut(cx, s, 0x25, y, 0x24, 0x1e, 0);
				let s = image(cx, MainGui::menu_third_images + row);
				art.cut(cx, s, 0x4a, y, 0x22, 0x1e, 0);
			}
			art.release(cx);
		}
		if load(
			cx,
			art,
			source_literals::str_menu_buttons_alpha.get(),
			|g| &mut g.loaded_menu_buttons[1],
		) {
			let s = image(cx, MainGui::menu_alpha_images);
			art.cut(cx, s, 1, 1, 0x24, 0x1e, 0);
			let s = image(cx, MainGui::menu_alpha_images + 1);
			art.cut(cx, s, 0x25, 1, 0x24, 0x1e, 0);
			let s = image(cx, MainGui::menu_alpha_images + 2);
			art.cut(cx, s, 0x4a, 1, 0x22, 0x1e, 0);
			art.release(cx);
		}
		let boxes = *source_literals::interface_box_files.get();
		for k in 0..6u32 {
			let path = Art::resolve(cx, cstr::view(&boxes[k as usize]));
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_boxes[k as usize]) {
				continue;
			}
			art.read(cx, &path);
			let (h, w) = (art.height(cx), art.width(cx));
			let s = image(cx, MainGui::box_images + k);
			art.cut(cx, s, 0, 0, w, h, 0);
			art.release(cx);
		}
		for (name, which, first) in [
			(
				source_literals::str_next_turn_color.get(),
				0usize,
				MainGui::next_turn_images,
			),
			(
				source_literals::str_next_turn_alpha.get(),
				1,
				MainGui::next_turn_alpha_images,
			),
		] {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_next_turn[which]) {
				continue;
			}
			art.read(cx, &path);
			let (w, h) = (art.width(cx) / 3, art.height(cx));
			for k in 0..3u32 {
				let s = image(cx, first + k);
				art.cut(cx, s, k as i32 * w, 0, w, h, 0);
			}
			art.release(cx);
		}
		for (name, which, first) in [
			(
				source_literals::str_norm_buttons.get(),
				0usize,
				MainGui::command_images,
			),
			(
				source_literals::str_rollover_buttons.get(),
				2,
				MainGui::command_images + MainGui::command_row,
			),
			(
				source_literals::str_highlighted_buttons.get(),
				3,
				MainGui::command_images + 2 * MainGui::command_row,
			),
		] {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_buttons[which]) {
				continue;
			}
			art.read(cx, &path);
			let (w, h) = (art.width(cx) / 8, art.height(cx) / 10);
			for k in 0..MainGui::command_row {
				let s = image(cx, first + k);
				art.cut(cx, s, (k % 8) as i32 * w, (k / 8) as i32 * h, w, h, 0);
			}
			art.release(cx);
		}
		if load(cx, art, source_literals::str_button_alpha.get(), |g| {
			&mut g.loaded_buttons[1]
		}) {
			let (w, h) = (art.width(cx) / 8, art.height(cx) / 10);
			let s = image(cx, MainGui::alpha_image);
			art.cut(cx, s, 0, 0, w, h, 0);
			art.release(cx);
		}
		if load(
			cx,
			art,
			source_literals::str_art_global_warming.get(),
			|g| &mut g.loaded_global_warming,
		) {
			for k in 0..3u32 {
				let s = image(cx, MainGui::global_warming_images + k);
				art.cut(cx, s, 1 + k as i32 * 0x25, 1, 0x24, 0x24, 1);
			}
			art.release(cx);
		}
		let path = Art::resolve(cx, source_literals::str_game_end.get());
		art.read(cx, &path);
		let s = gui_of(cx, id).game_end_image.0;
		art.cut(cx, s, 0, 0, 0xff, 0x2e, 1);
		let path = Art::resolve(cx, source_literals::str_console_buttons.get());
		art.read(cx, &path);
		for k in 0..3u32 {
			let s = image(cx, MainGui::console_images + k);
			art.cut(cx, s, 1 + k as i32 * 0x10, 1, 0xf, 0xf, 1);
		}
		let cycle_files = [
			source_literals::str_cycle_normal.get(),
			source_literals::str_cycle_rollover.get(),
			source_literals::str_cycle_select.get(),
			source_literals::str_cycle_alpha.get(),
		];
		for k in 0..4u32 {
			let path = Art::resolve(cx, cycle_files[k as usize]);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_cycle_buttons[k as usize]) {
				continue;
			}
			art.read(cx, &path);
			let part = |cx: &mut UiCx<'_>, n: u32| image(cx, MainGui::cycle_images + 4 * n + k);
			let s = part(cx, 0);
			art.cut(cx, s, 0x3a, 0x1d, 0xe, 0x1c, 1);
			let s = part(cx, 1);
			art.cut(cx, s, 0x3a, 0, 0xe, 0x1c, 1);
			for row in 0..3u32 {
				let y = row as i32 * 0x1c;
				let s = part(cx, 2 + 2 * row);
				art.cut(cx, s, 0, y, 0x1c, 0x1c, 1);
				let s = part(cx, 3 + 2 * row);
				art.cut(cx, s, 0x1d, y, 0x1c, 0x1c, 1);
			}
			art.release(cx);
		}
		let list = |cx: &mut UiCx<'_>, k: u32| image(cx, MainGui::player_list_images + k);
		if load(cx, art, source_literals::str_player_list_parts.get(), |g| {
			&mut g.loaded_player_list_parts
		}) {
			let s = list(cx, 0);
			art.cut(cx, s, 1, 1, 0x1d1, 0x18, 1);
			let s = list(cx, 1);
			art.cut(cx, s, 0x56, 0x2d, 0x1b, 0xc, 1);
			let s = list(cx, 2);
			art.cut(cx, s, 0xcd, 0x2d, 0x12, 0x10, 1);
			let s = gui_of(cx, id).player_list_divider.0;
			art.cut(cx, s, 0x9b, 0x2d, 1, 0x10, 1);
			let s = list(cx, 6);
			art.cut(cx, s, 1, 0x32, 0x28, 0x1e, 1);
			let s = list(cx, 3);
			art.cut(cx, s, 0x2b, 0x32, 0x28, 0x1e, 1);
			art.release(cx);
		}
		if load(cx, art, source_literals::str_player_list_bar.get(), |g| {
			&mut g.loaded_player_list_bar
		}) {
			let s = list(cx, 11);
			art.cut(cx, s, 0, 1, 0x111, 0x18, 1);
			art.release(cx);
		}
		for (name, which, left, right, flag) in [
			(
				source_literals::str_player_list_arrow_alpha.get(),
				0usize,
				10u32,
				9u32,
				0u32,
			),
			(
				source_literals::str_player_list_arrows_rollover.get(),
				1,
				7,
				4,
				1,
			),
			(
				source_literals::str_player_list_arrows_select.get(),
				2,
				8,
				5,
				1,
			),
		] {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_player_list_arrows[which]) {
				continue;
			}
			art.read(cx, &path);
			let s = list(cx, left);
			art.cut(cx, s, 1, 0x32, 0x28, 0x1e, flag);
			let s = list(cx, right);
			art.cut(cx, s, 0x2b, 0x32, 0x28, 0x1e, flag);
			art.release(cx);
		}
	}
}
