//! The art the interface loads at the start and after a scenario loads (the
//! cities', units', advisors' and buildings' pictures, the main screen's
//! interface's), the buildings' art records, and the font table's static.

use civ3_base::FixedString;
use civ3_base::crt::strings::read_decimal;
use civ3_base::literals::source::{STR_NONE, STR_PEDIA_ICONS, STR_PEDIA_ICONS_MISSING_ENTRY};
use civ3_base::text::cstr;
use civ3_engine::drawing::FontFamily;
use civ3_engine::files::TextReader;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::snippets::text_param_string;
use civ3_engine::sprites::load_civ3_color_tables;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::art_loader::{Art, copy_art_line, copy_from};
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::interface_art::BuildingIcon;
use crate::main_screen::GameInterface;
use crate::popup::error_message::error_message;
use crate::state::UiCx;

pub mod source_literals {
	/// A name of a path's buffer of 260 bytes, NUL-padded.
	pub(crate) const fn padded(name: &[u8]) -> [u8; 260] {
		let mut out = [0u8; 260];
		out.split_at_mut(name.len()).0.copy_from_slice(name);
		out
	}

	pub const INTERFACE_BOX_FILES: [[u8; 260]; 6] = [
		padded(b"art\\interface\\box right color.pcx"),
		padded(b"art\\interface\\box right alpha.pcx"),
		padded(b"art\\interface\\box left color.pcx"),
		padded(b"art\\interface\\box left alpha.pcx"),
		padded(b"art\\interface\\box trans color.pcx"),
		padded(b"art\\interface\\box trans alpha.pcx"),
	];
	pub const STR_ART_GLOBAL_WARMING: &[u8] = b"art\\interface\\GlobalWarming.pcx";
	pub const STR_BUTTON_ALPHA: &[u8] = b"art\\interface\\ButtonAlpha.pcx";
	pub const STR_CITY_DESTROYED: &[u8] = b"art\\Cities\\destroy.pcx";
	pub const STR_CONSOLE_BUTTONS: &[u8] = b"art\\interface\\consoleButtons.pcx";
	pub const STR_CYCLE_ALPHA: &[u8] = b"art\\interface\\x_cycle button alpha.pcx";
	pub const STR_CYCLE_NORMAL: &[u8] = b"art\\interface\\x_cycle button normal.pcx";
	pub const STR_CYCLE_ROLLOVER: &[u8] = b"art\\interface\\x_cycle button rollover.pcx";
	pub const STR_CYCLE_SELECT: &[u8] = b"art\\interface\\x_cycle button select.pcx";
	pub const STR_DOMESTIC_ICONS_AUX: &[u8] = b"art\\Advisors\\domestic_icons_aux.pcx";
	pub const STR_EXPLOSION_PALETTE: &[u8] = b"Art\\ExplosionPalette.pcx";
	pub const STR_FOREIGN_TABS: &[u8] = b"art\\Advisors\\foreignTAB.pcx";
	pub const STR_GAME_END: &[u8] = b"art\\interface\\gameEnd.pcx";
	pub const STR_HIGHLIGHTED_BUTTONS: &[u8] = b"art\\interface\\HighlightedButtons.pcx";
	pub const STR_INTERFACE_LABELS: &[u8] = b"INTERFACE_LABELS";
	pub const STR_MENU_BUTTONS: &[u8] = b"art\\interface\\menuButtons.pcx";
	pub const STR_MENU_BUTTONS_ALPHA: &[u8] = b"art\\interface\\menuButtonsAlpha.pcx";
	pub const STR_MORE_CIVS_BUTTON: &[u8] = b"art\\Advisors\\MoreCivs_but.pcx";
	pub const STR_MOVEMENT_LEDS: &[u8] = b"art\\interface\\MovementLED.pcx";
	pub const STR_NEXT_TURN_ALPHA: &[u8] = b"art\\interface\\nextturn states alpha.pcx";
	pub const STR_NEXT_TURN_COLOR: &[u8] = b"art\\interface\\nextturn states color.pcx";
	pub const STR_NORM_BUTTONS: &[u8] = b"art\\interface\\NormButtons.pcx";
	pub const STR_PLANES: &[u8] = b"art\\units\\planes.pcx";
	pub const STR_PLAYER_LIST_ARROW_ALPHA: &[u8] =
		b"art\\multiplayer\\x_playerlist arrow_alpha.pcx";
	pub const STR_PLAYER_LIST_ARROWS_ROLLOVER: &[u8] =
		b"art\\multiplayer\\x_playerlist arrows rollover.pcx";
	pub const STR_PLAYER_LIST_ARROWS_SELECT: &[u8] =
		b"art\\multiplayer\\x_playerlist arrows select.pcx";
	pub const STR_PLAYER_LIST_BAR: &[u8] = b"art\\multiplayer\\x_playerlist bar.pcx";
	pub const STR_PLAYER_LIST_PARTS: &[u8] = b"art\\multiplayer\\x_playerlist parts.pcx";
	pub const STR_ROLLOVER_BUTTONS: &[u8] = b"art\\interface\\RollOverButtons.pcx";
	pub const STR_SMALL_PLANES: &[u8] = b"art\\units\\s_planes.pcx";
	pub const STR_UNIT_ACTIONS: &[u8] = b"UNIT_ACTIONS";
	pub const STR_UNITS_32: &[u8] = b"Art\\units\\units_32.PCX";
	civ3_base::string!(pub STR_CITY_ICONS_FILE_TEXT = b"art\\Cities\\city icons.pcx");
	civ3_base::string!(pub STR_MAIN_GUI_LABELS = b"text\\labels.txt");
}

/// The texts of a reader's line: an empty one where it reads none, where
/// the original faults on the null line of a file ended early.
pub(crate) fn line_or_empty(line: Option<&[u8]>) -> Vec<u8> {
	line.map_or_else(Vec::new, <[u8]>::to_vec)
}

const CULTURE_GROUPS: [&[u8]; 5] = [b"AMER", b"EURO", b"ROMAN", b"MIDEAST", b"ASIAN"];

/// The font table's static constructor and its exit destructor.
pub fn font_table_static_initialize(cx: &mut UiCx<'_>) {
	cx.ui.font_table = FontFamily::default();
	at_exit(cx, ExitDestroyer::FontTableStaticDestroy);
}

pub fn font_table_static_destroy(cx: &mut UiCx<'_>) {
	cx.ui.font_table = FontFamily::default();
}

fn load_color_tables(cx: &mut UiCx<'_>) {
	cx.gs.scenario.explosion_palette = None;
	let path = Art::resolve(cx, source_literals::STR_EXPLOSION_PALETTE);
	let mut tables = cx.gs.scenario.explosion_palette.take();
	load_civ3_color_tables(cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
}

/// (0x0054b9a0) The art that the start-up loads before the main menu: the
/// title's and popups', the explosions' shade tables made anew, the shared
/// controls' and the cursors'.
pub fn load_necessary_sprites(cx: &mut UiCx<'_>) {
	crate::screens::front_end::load_interface(cx);
	load_color_tables(cx);
	crate::controls::control_art::load_icons(cx);
	crate::controls::control_art::load_cursors(cx);
}

/// (0x0054b9f0) The interface's art, loaded at the start and after a
/// scenario loads.
pub fn load_misc_sprites(cx: &mut UiCx<'_>) {
	load_necessary_sprites(cx);
	load_city_art(cx);
	load_advisor_icons(cx);
	load_espionage_icons(cx);
	load_movement_icons(cx);
	load_foreign_art(cx);
	load_dependent_sprites(cx);
}

fn load_dependent_sprites(cx: &mut UiCx<'_>) {
	load_building_icons(cx, None);
	crate::map::map_renderer::load_sprites(cx);
	load_unit_icons(cx);
}

/// (0x005497d0) The cities' pictures, for each of the five culture groups:
/// Art\Cities\r<group>.pcx's three sizes by four eras and <group>WALL.pcx's
/// walls by era; and Art\Cities\destroy.pcx's three.
pub fn load_city_art(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_city_art_with(cx, &mut art);
	art.end(cx);
}

fn load_city_art_with(cx: &mut UiCx<'_>, art: &mut Art) {
	for (group, culture) in (0u32..).zip(CULTURE_GROUPS) {
		let mut name = b"Art\\Cities\\r".to_vec();
		name.extend_from_slice(culture);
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
		name.extend_from_slice(culture);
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
	let path = Art::resolve(cx, source_literals::STR_CITY_DESTROYED);
	if Art::changed(&path, &mut cx.ui.loaded_city_destroyed) {
		art.read(cx, &path);
		let (h, w) = (art.height(cx), art.width(cx) / 3);
		for (k, sprite) in (0..).zip(cx.ui.destroyed_city_sprites) {
			art.cut(cx, sprite, k * w, 0, w, h, 1);
		}
	}
}

/// (0x0054a2c0) The units' icons of Art\units\units_32.PCX, 33 pixels
/// apart, made anew where the scenario has unit types; and the six pictures
/// each of planes.pcx and s_planes.pcx.
pub fn load_unit_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_unit_icons_with(cx, &mut art);
	art.end(cx);
}

fn load_unit_icons_with(cx: &mut UiCx<'_>, art: &mut Art) {
	unload_unit_icons(cx);
	if cx.gs.scenario.unit_type_count != 0 {
		let path = Art::resolve(cx, source_literals::STR_UNITS_32);
		art.read(cx, &path);
		art.transparent(cx);
		let (across, down) = (art.width(cx) / 0x21, art.height(cx) / 0x21);
		if across != 0 && down != 0 {
			let n = down * across;
			let icons: Vec<SpriteRef> = (0..n.max(0))
				.map(|_| cx.es.sprites.insert(Sprite::new()))
				.collect();
			cx.ui.unit_icons = Some(icons.clone());
			if civ3_window::display::phone_device().is_some() {
				crate::phone::Phone::load_unit_icons(cx);
			}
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
	for (name, sprites) in [
		(source_literals::STR_PLANES, cx.ui.plane_sprites),
		(source_literals::STR_SMALL_PLANES, cx.ui.small_plane_sprites),
	] {
		let path = Art::resolve(cx, name);
		art.read(cx, &path);
		for (k, sprite) in (0..).zip(sprites) {
			art.cut(cx, sprite, k * 0x4e + 1, 1, 0x4d, 0x47, 1);
		}
		art.release(cx);
	}
}

/// The units' icons deleted through their vector deleting destructor
/// (flags 3: an array, freed).
pub(crate) fn unload_unit_icons(cx: &mut UiCx<'_>) {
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
pub fn load_advisor_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_advisor_icons_with(cx, &mut art);
	art.end(cx);
}

fn load_advisor_icons_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::STR_DOMESTIC_ICONS_AUX);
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
pub fn load_foreign_art(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_foreign_art_with(cx, &mut art);
	art.end(cx);
}

fn load_foreign_art_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::STR_FOREIGN_TABS);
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
	let path = Art::resolve(cx, source_literals::STR_MORE_CIVS_BUTTON);
	if Art::changed(&path, &mut cx.ui.loaded_more_civs_button) {
		art.read(cx, &path);
		for (k, sprite) in (0..).zip(cx.ui.advisor_button_sprites) {
			art.cut(cx, sprite, 2, 3 + k * 0x3c, 0x94, 0x1a, 1);
		}
		art.release(cx);
	}
}

/// (0x0054b780) The spy, capital, and embassy from `art\Cities\city icons.pcx`.
pub fn load_espionage_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_espionage_icons_with(cx, &mut art);
	art.end(cx);
}

fn load_espionage_icons_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let name = cx.ui.espionage_icons_file.get();
	let path = Art::resolve(cx, name);
	if !Art::changed(&path, &mut cx.ui.loaded_espionage_icons) {
		return;
	}
	art.read(cx, &path);
	for (k, sprite) in (0..).zip(cx.ui.espionage_icons) {
		art.cut(cx, sprite, 1 + k * 0x13, 1, 0x12, 0x12, 1);
	}
	art.release(cx);
}

/// (0x0054b890) The units' movement LEDs' three states, of
/// art\interface\MovementLED.pcx, cut only where it is read.
pub fn load_movement_icons(cx: &mut UiCx<'_>) {
	let mut art = Art::new(cx);
	load_movement_icons_with(cx, &mut art);
	art.end(cx);
}

fn load_movement_icons_with(cx: &mut UiCx<'_>, art: &mut Art) {
	let path = Art::resolve(cx, source_literals::STR_MOVEMENT_LEDS);
	if !Art::changed(&path, &mut cx.ui.loaded_movement_leds) {
		return;
	}
	if art.read(cx, &path) == 0 {
		for (k, sprite) in (0..).zip(cx.ui.movement_led_sprites) {
			art.cut(cx, sprite, 1 + k * 0xe, 1, 6, 6, 1);
		}
	}
	art.release(cx);
}

/// (0x0054c5c0) The improvements' art destroyed and freed.
pub fn unload_building_icons(cx: &mut UiCx<'_>) {
	if let Some(records) = cx.ui.building_icons.take() {
		for record in records.into_iter().rev() {
			record.destruct(cx.es);
		}
	}
}

/// (0x0054bef0) The buildings' art made anew from `file` (Text\PediaIcons.txt
/// where it is none), a record per building: its #ICON_<key> entry's kind
/// (SINGLE, ERA or CULTURE), its sprite row where the next line starts with a
/// digit, and its large then small pictures' paths, a line each (a line
/// that starts with '#' or is empty, none). An entry not found is an error
/// box (PEDIAICONS_MISSING_ENTRY, of Text\PediaIcons.txt whatever `file`
/// is) and a single record without pictures.
pub fn load_building_icons(cx: &mut UiCx<'_>, file: Option<&[u8]>) {
	let mut reader = TextReader::new();
	// The scratch surface the original constructs (and nothing uses), where
	// its frame has it.
	let mut surface = Buffer::new(cx);
	load_building_icons_with(cx, file, &mut reader);
	surface.destruct(cx);
	reader.destruct();
}

fn load_building_icons_with(cx: &mut UiCx<'_>, file: Option<&[u8]>, reader: &mut TextReader) {
	reader.init(0x400);
	let name = file.unwrap_or(STR_PEDIA_ICONS).to_vec();
	unload_building_icons(cx);
	let count = cx.gs.scenario.building_count;
	if count != 0 {
		let records: Vec<BuildingIcon> = (0..count.max(0))
			.map(|_| BuildingIcon::new(cx.es))
			.collect();
		cx.ui.building_icons = Some(records);
	}
	for k in 0..cx.gs.scenario.building_count {
		let mut key = b"ICON_".to_vec();
		key.extend_from_slice(scenario::building(cx.gs, k).civilopedia.view());
		cx.es.temp_str.assign(&key);
		let entry = cx.es.temp_str.view().to_vec();
		let path = Scenario::resolve(&mut cx.rules(), &name, true).to_vec();
		if reader.open(cx.es, Some(&path), Some(&entry)) {
			let list = Scenario::resolve(&mut cx.rules(), STR_PEDIA_ICONS, true).to_vec();
			text_param_string(cx.es, 0, &list, -1, -1);
			text_param_string(cx.es, 1, &entry, -1, -1);
			error_message(cx, STR_PEDIA_ICONS_MISSING_ENTRY, 1);
			BuildingIcon::init(cx, k, BuildingIcon::SINGLE, k);
		} else {
			read_record(cx, reader, k);
		}
	}
	reader.close();
}

/// Record `k`'s entry of the file, after its #ICON_ line: its kind's line,
/// then its sprite row and file names.
fn read_record(cx: &mut UiCx<'_>, reader: &mut TextReader, k: i32) {
	let kind = match &line_or_empty(reader.read_line())[..] {
		b"SINGLE" => BuildingIcon::SINGLE,
		b"ERA" => BuildingIcon::BY_ERA,
		b"CULTURE" => BuildingIcon::BY_CULTURE,
		_ => return,
	};
	let line = line_or_empty(reader.read_line());
	let first = init(cx, reader, kind, k, line);
	let count = match kind {
		BuildingIcon::SINGLE => 1,
		BuildingIcon::BY_ERA => cx.gs.scenario.era_count,
		_ => BuildingIcon::CULTURES as i32,
	};
	names(cx, reader, k, first, count);
	if kind == BuildingIcon::SINGLE {
		record(cx, k).fixed_picture_index = 0;
	}
}

fn record<'a>(cx: &'a mut UiCx<'_>, k: i32) -> &'a mut BuildingIcon {
	&mut cx.ui.building_icons.as_mut().expect("the records are made")[k as u32 as usize]
}

/// A digit at the beginning of the line selects a sprite row. Without the
/// optional row the same line gives the first picture's path.
fn init(cx: &mut UiCx<'_>, reader: &mut TextReader, kind: i32, k: i32, at: Vec<u8>) -> Vec<u8> {
	if cstr::view(&at).first().is_some_and(u8::is_ascii_digit) {
		BuildingIcon::init(cx, k, kind, read_decimal(&at));
		return line_or_empty(reader.read_line());
	}
	BuildingIcon::init(cx, k, kind, k);
	at
}

/// A name kept: none ("") for a line that starts with '#' or is empty.
fn keep(at: &[u8]) -> Vec<u8> {
	match at.first() {
		None | Some(b'#' | 0) => STR_NONE.to_vec(),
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
fn set_name(record: &mut BuildingIcon, large: bool, i: i32, name: Vec<u8>) {
	let table = if large {
		&mut record.large
	} else {
		&mut record.small
	};
	table.as_mut().expect("init made the record's names")[i as u32 as usize] = Some(name);
}

impl BuildingIcon {
	/// (0x0054bba0) Record `k`'s set-up for `kind`: its kind and sprite row,
	/// its fixed_picture_index -1, and for the three kinds its arrays of names of
	/// one, of the scenario's eras and of the culture groups, null; an era's
	/// array is made only where the scenario has eras.
	pub fn init(cx: &mut UiCx<'_>, k: i32, kind: i32, sprite_index: i32) {
		let eras = cx.gs.scenario.era_count;
		let player_record = record(cx, k);
		player_record.kind = kind;
		player_record.sprite_index = sprite_index;
		player_record.fixed_picture_index = -1;
		let count = match kind {
			BuildingIcon::SINGLE => Some(1),
			BuildingIcon::BY_ERA => (eras != 0).then_some(eras.max(0) as usize),
			BuildingIcon::BY_CULTURE => Some(BuildingIcon::CULTURES as usize),
			_ => None,
		};
		if let Some(count) = count {
			player_record.small = Some(vec![None; count]);
			player_record.large = Some(vec![None; count]);
		}
	}

	/// (0x0054bcc0) The path of record `k`'s picture for `player`, its
	/// large one with `large`: the empty text where it has none. A player's
	/// era or culture group past the record's names (a culture group past
	/// the editor's five) has none, where the original reads past the
	/// array.
	pub fn file_name(cx: &UiCx<'_>, k: i32, player: i32, large: bool) -> Vec<u8> {
		let player_record =
			&cx.ui.building_icons.as_ref().expect("the records are made")[k as u32 as usize];
		let index = match player_record.kind {
			BuildingIcon::SINGLE => 0,
			BuildingIcon::BY_ERA => cx.gs.players[player as u32 as usize].era.max(0),
			BuildingIcon::BY_CULTURE => {
				let race = cx.gs.players[player as u32 as usize].race;
				scenario::civilization(cx.gs, race).culture_group.max(0)
			}
			_ => return STR_NONE.to_vec(),
		};
		let table = if large {
			&player_record.large
		} else {
			&player_record.small
		};
		table
			.as_ref()
			.and_then(|t| t.get(index as usize))
			.and_then(Clone::clone)
			.unwrap_or_else(|| STR_NONE.to_vec())
	}

	/// (0x0054bde0) Record `k`'s icon for `player`: the picture its path
	/// names, the large one of 128 by 128 or the small one of 32 by 32, cut
	/// into its sprite, which it returns. The surface it is read into is a
	/// surface of the original's frame, destroyed as it returns.
	pub fn get_sprite(cx: &mut UiCx<'_>, k: i32, player: i32, large: bool) -> SpriteRef {
		let mut surface = Buffer::new(cx);
		let path = BuildingIcon::file_name(cx, k, player, large);
		let file = Scenario::resolve(&mut cx.rules(), &path, true).to_vec();
		surface.load_pcx(cx, &file, None, 0, 0x100, Buffer::OWN_PALETTE_MODE);
		let size = if large { 0x80 } else { 0x20 };
		let sprite = record(cx, k).sprite.0;
		copy_from(cx, sprite, &mut surface, 0, 0, size, size, 1, 1);
		surface.destruct(cx);
		sprite
	}
}

impl GameInterface {
	/// (0x00556670) The main screen's interface's art: Text\labels.txt's
	/// #INTERFACE_LABELS and #UNIT_ACTIONS, and the pictures of
	/// art\interface and art\multiplayer it cuts into its sprites, each read
	/// only where the scenario resolves it to another path than the one it
	/// read last.
	pub fn load_resources(cx: &mut UiCx<'_>, id: WindowId) {
		let mut art = Art::new(cx);
		let mut reader = TextReader::new();
		GameInterface::load_resources_with(cx, id, &mut art, &mut reader);
		reader.destruct();
		art.end(cx);
	}

	fn load_resources_with(
		cx: &mut UiCx<'_>,
		id: WindowId,
		art: &mut Art,
		reader: &mut TextReader,
	) {
		let labels = Art::resolve(cx, source_literals::STR_MAIN_GUI_LABELS.get());
		if Art::changed(
			&labels,
			&mut cx.ui.windows.part_mut::<GameInterface>(id).loaded_labels,
		) {
			for label in &mut cx.ui.windows.part_mut::<GameInterface>(id).labels {
				label.data_mut()[0] = 0;
			}
			reader.init(0x104);
			if !reader.open(
				cx.es,
				Some(&labels),
				Some(source_literals::STR_INTERFACE_LABELS),
			) {
				for label in &mut cx.ui.windows.part_mut::<GameInterface>(id).labels[..26] {
					copy_art_line(label, &line_or_empty(reader.read_line()));
				}
			}
			if !reader.open(
				cx.es,
				Some(&labels),
				Some(source_literals::STR_UNIT_ACTIONS),
			) {
				for action in &mut cx.ui.windows.part_mut::<GameInterface>(id).unit_actions[..59] {
					copy_art_line(action, &line_or_empty(reader.read_line()));
				}
			}
			reader.close();
		}
		fn gui_of<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GameInterface {
			cx.ui.windows.part_mut::<GameInterface>(id)
		}
		let image =
			|cx: &mut UiCx<'_>, k: u32| -> SpriteRef { gui_of(cx, id).images[k as usize].0 };
		// A picture read where its path changed.
		let load = |cx: &mut UiCx<'_>,
		            art: &mut Art,
		            name: &[u8],
		            loaded: fn(&mut GameInterface) -> &mut FixedString<0x104>|
		 -> bool {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, loaded(gui_of(cx, id))) {
				return false;
			}
			art.read(cx, &path);
			true
		};
		if load(cx, art, source_literals::STR_MENU_BUTTONS, |g| {
			&mut g.loaded_menu_buttons[0]
		}) {
			for row in 0..3u32 {
				let y = 1 + row as i32 * 0x3c;
				let s = image(cx, GameInterface::MENU_FIRST_IMAGES + row);
				art.cut(cx, s, 1, y, 0x24, 0x1e, 0);
				let s = image(cx, GameInterface::MENU_SECOND_IMAGES + row);
				art.cut(cx, s, 0x25, y, 0x24, 0x1e, 0);
				let s = image(cx, GameInterface::MENU_THIRD_IMAGES + row);
				art.cut(cx, s, 0x4a, y, 0x22, 0x1e, 0);
			}
			art.release(cx);
		}
		if load(cx, art, source_literals::STR_MENU_BUTTONS_ALPHA, |g| {
			&mut g.loaded_menu_buttons[1]
		}) {
			let s = image(cx, GameInterface::MENU_ALPHA_IMAGES);
			art.cut(cx, s, 1, 1, 0x24, 0x1e, 0);
			let s = image(cx, GameInterface::MENU_ALPHA_IMAGES + 1);
			art.cut(cx, s, 0x25, 1, 0x24, 0x1e, 0);
			let s = image(cx, GameInterface::MENU_ALPHA_IMAGES + 2);
			art.cut(cx, s, 0x4a, 1, 0x22, 0x1e, 0);
			art.release(cx);
		}
		for (k, file) in (0u32..).zip(&source_literals::INTERFACE_BOX_FILES) {
			let path = Art::resolve(cx, cstr::view(file));
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_boxes[k as usize]) {
				continue;
			}
			art.read(cx, &path);
			let (h, w) = (art.height(cx), art.width(cx));
			let s = image(cx, GameInterface::BOX_IMAGES + k);
			art.cut(cx, s, 0, 0, w, h, 0);
			art.release(cx);
		}
		for (name, which, first) in [
			(
				source_literals::STR_NEXT_TURN_COLOR,
				0usize,
				GameInterface::NEXT_TURN_IMAGES,
			),
			(
				source_literals::STR_NEXT_TURN_ALPHA,
				1,
				GameInterface::NEXT_TURN_ALPHA_IMAGES,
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
				source_literals::STR_NORM_BUTTONS,
				0usize,
				GameInterface::COMMAND_IMAGES,
			),
			(
				source_literals::STR_ROLLOVER_BUTTONS,
				2,
				GameInterface::COMMAND_IMAGES + GameInterface::COMMAND_ROW,
			),
			(
				source_literals::STR_HIGHLIGHTED_BUTTONS,
				3,
				GameInterface::COMMAND_IMAGES + 2 * GameInterface::COMMAND_ROW,
			),
		] {
			let path = Art::resolve(cx, name);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_buttons[which]) {
				continue;
			}
			art.read(cx, &path);
			let (w, h) = (art.width(cx) / 8, art.height(cx) / 10);
			for k in 0..GameInterface::COMMAND_ROW {
				let s = image(cx, first + k);
				art.cut(cx, s, (k % 8) as i32 * w, (k / 8) as i32 * h, w, h, 0);
			}
			art.release(cx);
		}
		if load(cx, art, source_literals::STR_BUTTON_ALPHA, |g| {
			&mut g.loaded_buttons[1]
		}) {
			let (w, h) = (art.width(cx) / 8, art.height(cx) / 10);
			let s = image(cx, GameInterface::ALPHA_IMAGE);
			art.cut(cx, s, 0, 0, w, h, 0);
			art.release(cx);
		}
		if load(cx, art, source_literals::STR_ART_GLOBAL_WARMING, |g| {
			&mut g.loaded_global_warming
		}) {
			for k in 0..3u32 {
				let s = image(cx, GameInterface::GLOBAL_WARMING_IMAGES + k);
				art.cut(cx, s, 1 + k as i32 * 0x25, 1, 0x24, 0x24, 1);
			}
			art.release(cx);
		}
		let path = Art::resolve(cx, source_literals::STR_GAME_END);
		art.read(cx, &path);
		let s = gui_of(cx, id).game_end_image.0;
		art.cut(cx, s, 0, 0, 0xff, 0x2e, 1);
		let path = Art::resolve(cx, source_literals::STR_CONSOLE_BUTTONS);
		art.read(cx, &path);
		for k in 0..3u32 {
			let s = image(cx, GameInterface::CONSOLE_IMAGES + k);
			art.cut(cx, s, 1 + k as i32 * 0x10, 1, 0xf, 0xf, 1);
		}
		let cycle_files = [
			source_literals::STR_CYCLE_NORMAL,
			source_literals::STR_CYCLE_ROLLOVER,
			source_literals::STR_CYCLE_SELECT,
			source_literals::STR_CYCLE_ALPHA,
		];
		for (k, file) in (0u32..).zip(cycle_files) {
			let path = Art::resolve(cx, file);
			if !Art::changed(&path, &mut gui_of(cx, id).loaded_cycle_buttons[k as usize]) {
				continue;
			}
			art.read(cx, &path);
			let part =
				|cx: &mut UiCx<'_>, n: u32| image(cx, GameInterface::CYCLE_IMAGES + 4 * n + k);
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
		let list = |cx: &mut UiCx<'_>, k: u32| image(cx, GameInterface::PLAYER_LIST_IMAGES + k);
		if load(cx, art, source_literals::STR_PLAYER_LIST_PARTS, |g| {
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
		if load(cx, art, source_literals::STR_PLAYER_LIST_BAR, |g| {
			&mut g.loaded_player_list_bar
		}) {
			let s = list(cx, 11);
			art.cut(cx, s, 0, 1, 0x111, 0x18, 1);
			art.release(cx);
		}
		for (name, which, left, right, flag) in [
			(
				source_literals::STR_PLAYER_LIST_ARROW_ALPHA,
				0usize,
				10u32,
				9u32,
				0u32,
			),
			(source_literals::STR_PLAYER_LIST_ARROWS_ROLLOVER, 1, 7, 4, 1),
			(source_literals::STR_PLAYER_LIST_ARROWS_SELECT, 2, 8, 5, 1),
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
