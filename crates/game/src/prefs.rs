//! The game's preferences in conquests.ini, [Conquests], read and written a
//! key at a time on the platform's INI files (`civ3_io::ini`). A value read
//! goes into the buffer that `prefs_line_cursor` points to, which is the global
//! text reader's line, whose `next` is reset to it; the readers return what
//! the line then holds. With `flag` set, a reader takes the default without
//! asking the file.

use civ3_base::literals::Text;
use civ3_base::literals::image_strings::ANSI_EMPTY;
use civ3_base::literals::source::STR_ZERO;
use civ3_base::text::cstr;
use civ3_engine::flc::ByteAt;
use civ3_engine::state::EngineState;
use civ3_engine::text::text_fields::{text_read_bits, text_read_field, text_read_number};
use civ3_io::ini;

use crate::game::NewGame;
use crate::image_strings::STR_PREFS_SECTION_TEXT;
use crate::map::WorldCharacteristics;
use crate::state::{Cx, GameState};

mod source_literals {
	pub const PREFS_FORMAT_KEY: &[u8] = b"Prefs Format";
}
use source_literals::PREFS_FORMAT_KEY;

/// The section of conquests.ini (the original's prefs_section, a pointer
/// to its text that nothing changes).
const PREFS_SECTION: Text = STR_PREFS_SECTION_TEXT;

fn file(gs: &GameState) -> &'static [u8] {
	cstr::view(gs.prefs_file.get())
}
fn section() -> &'static [u8] {
	PREFS_SECTION.get()
}
fn format_key() -> &'static [u8] {
	PREFS_FORMAT_KEY
}

/// strcpy's into the value buffer (`prefs_line_cursor`, in the global reader's
/// line): the bytes and the NUL. The buffer's place moves only by a byte
/// or two (the advisors' script reads), and the line is 0x200 bytes, so a
/// value of at most 0x100 bytes fits.
fn put_value(es: &mut EngineState, s: &[u8]) {
	let ByteAt(at) = es
		.prefs_line_cursor
		.expect("the start-up's statics point prefs_line_cursor into the reader's line");
	let line = es
		.text_reader
		.line
		.as_deref_mut()
		.expect("the global reader has its line from its static constructor");
	cstr::copy(&mut line[at as usize..], s);
}

/// What the value buffer holds.
fn value_buffer(es: &EngineState) -> &[u8] {
	let ByteAt(at) = es
		.prefs_line_cursor
		.expect("the start-up's statics point prefs_line_cursor into the reader's line");
	let line = es
		.text_reader
		.line
		.as_deref()
		.expect("the global reader has its line from its static constructor");
	&line[at as usize..]
}

/// GetPrivateProfileStringA's into the value buffer of its 0x100 bytes: the
/// key's value, or the default without the spaces at its end, cut to 0xff
/// bytes.
fn profile_string(gs: &GameState, es: &mut EngineState, key: &[u8], def: &[u8]) {
	if let Some(v) = ini::get(file(gs), section(), key) {
		put_value(es, &v[..v.len().min(0xff)]);
		return;
	}
	let def = cstr::view(def);
	let kept = def
		.iter()
		.rposition(|&b| b != b' ')
		.map_or(0, |last| last + 1);
	put_value(es, &def[..kept.min(0xff)]);
}

/// The reader's line, its next reset to it, as the originals leave them.
fn line(es: &mut EngineState) -> &[u8] {
	es.text_reader.next = Some(ByteAt(0));
	es.text_reader
		.line
		.as_deref()
		.expect("the global reader has its line from its static constructor")
}

/// atoi's in the C locale: white space, a sign and the digits, wrapping.
fn number(text: &[u8]) -> i32 {
	let at = |k: usize| text.get(k).copied().unwrap_or(0);
	let mut k = 0;
	let mut ch = at(k);
	while ch == b' ' || (b'\t'..=b'\r').contains(&ch) {
		k += 1;
		ch = at(k);
	}
	let sign = ch;
	if sign == b'-' || sign == b'+' {
		k += 1;
		ch = at(k);
	}
	let mut total: u32 = 0;
	while ch.is_ascii_digit() {
		total = total * 10 + u32::from(ch - b'0');
		k += 1;
		ch = at(k);
	}
	(if sign == b'-' {
		0u32.wrapping_sub(total)
	} else {
		total
	}) as i32
}

/// The 32 bits as "1" and "0", from the highest.
fn bits_of(value: u32) -> Vec<u8> {
	(0..32)
		.rev()
		.map(|i| if value >> i & 1 != 0 { b'1' } else { b'0' })
		.collect()
}

/// _itoa's decimal, as the original writes a number.
fn decimal(value: i32) -> Vec<u8> {
	value.to_string().into_bytes()
}

// The preferences' functions by the key's text, as the setup's keys
// (below) have it.
fn read_number(gs: &GameState, es: &mut EngineState, key: &[u8], value: i32, flag: i32) -> i32 {
	let def = decimal(value);
	es.temp_str.assign(&def);
	if flag != 0 {
		put_value(es, &def);
	} else {
		profile_string(gs, es, key, &def);
	}
	number(line(es))
}

fn read_text(gs: &GameState, es: &mut EngineState, key: &[u8], value: &[u8], flag: i32) -> Vec<u8> {
	let mut ask = false;
	if flag == 0 {
		profile_string(gs, es, format_key(), b"0");
		ask = number(value_buffer(es)) == 2;
	}
	if ask {
		profile_string(gs, es, key, value);
	} else {
		put_value(es, cstr::view(value));
	}
	cstr::view(line(es)).to_vec()
}

fn write_number(gs: &GameState, es: &mut EngineState, key: &[u8], value: u32, bits: i32) -> u32 {
	let s = if bits != 0 {
		bits_of(value)
	} else {
		decimal(value as i32)
	};
	es.temp_str.assign(&s);
	u32::from(ini::set(file(gs), section(), key, &s))
}

fn write_text(gs: &GameState, key: &[u8], value: &[u8]) -> u32 {
	u32::from(ini::set(file(gs), section(), key, value))
}

// The new-game setup's keys (`crate::game`'s NewGame), which its reader and
// its writer both go through in this order, but for "Prefs Format": the
// reader reads it after the first three, the writer writes it before them.
// A number is read with read_int and a text or a dword of bits with
// read_string, which asks the file only where the format is 2; the value is
// then the text reader's field of what was read, up to a comma: a number by
// the reader's prefixes ("0x", "0b", "0d", otherwise atoi), bits as "0" and
// "1" from the highest, a text cut to its field.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Kind {
	Number,
	Bits,
	Text,
}

#[derive(Clone, Copy)]
enum Access {
	Number {
		load: fn(&NewGame, u32) -> u32,
		store: fn(&mut NewGame, u32, u32),
		world_default: Option<fn(&WorldCharacteristics) -> i32>,
	},
	Text {
		default_text: Text,
		load: fn(&NewGame) -> &[u8],
		store: fn(&mut NewGame, &[u8]),
	},
}

#[derive(Clone, Copy)]
struct Key {
	name: &'static [u8],
	kind: Kind,
	value: i32,
	count: u32,
	access: Access,
}

macro_rules! number_key {
	($field:ident, $name:expr, $value:expr) => {
		number_key!($field, $name, $value, Kind::Number)
	};
	($field:ident, $name:expr, $value:expr, $kind:expr) => {
		Key {
			name: $name,
			kind: $kind,
			value: $value as i32,
			count: 1,
			access: Access::Number {
				load: |setup, _| setup.$field as u32,
				store: |setup, _, bits| setup.$field = bits as _,
				world_default: None,
			},
		}
	};
}

macro_rules! array_key {
	($field:ident, $name:expr, $value:expr, $count:expr) => {
		Key {
			name: $name,
			kind: Kind::Number,
			value: $value,
			count: $count,
			access: Access::Number {
				load: |setup, i| setup.$field[i as usize] as u32,
				store: |setup, i, bits| setup.$field[i as usize] = bits as i32,
				world_default: None,
			},
		}
	};
}

macro_rules! setting_key {
	($field:ident, $world:ident, $name:expr) => {
		Key {
			name: $name,
			kind: Kind::Number,
			value: 0,
			count: 1,
			access: Access::Number {
				load: |setup, _| setup.$field as u32,
				store: |setup, _, bits| setup.$field = bits as i32,
				world_default: Some(|world| world.$world),
			},
		}
	};
}

macro_rules! bits_key {
	($field:ident, $name:expr, $value:expr) => {
		number_key!($field, $name, $value as u32, Kind::Bits)
	};
}

macro_rules! text_key {
	($field:ident, $name:expr, $value:expr) => {
		Key {
			name: $name,
			kind: Kind::Text,
			value: 0,
			count: 1,
			access: Access::Text {
				default_text: $value,
				load: |setup| setup.$field.view(),
				store: |setup, text| setup.$field.assign_padded(text),
			},
		}
	};
}

const HEAD: [Key; 3] = [
	number_key!(difficulty, b"Difficulty", 0),
	number_key!(aggression, b"Aggression", 2),
	number_key!(top_menu, b"Top Menu", 1),
];

const KEYS: [Key; 47] = [
	array_key!(factions, b"Faction", -1, 31),
	number_key!(cities_to_eliminate, b"num cities to eliminate", 1),
	number_key!(one_city_culture, b"one city culture to win", 20000),
	number_key!(all_cities_culture, b"all cities culture to win", 100000),
	number_key!(domination_terrain, b"domination pct terrain", 66),
	number_key!(domination_population, b"domination % pop", 66),
	number_key!(points_wonders, b"building wonders", 10),
	number_key!(points_kills, b"killing units", 10),
	number_key!(points_advances, b"researching advances", 5),
	number_key!(points_cities, b"capture cities", 100),
	number_key!(points_locations, b"holding vp locations", 25),
	number_key!(points_princess, b"capturing princess", 1000),
	number_key!(victory_point_limit, b"Victory Point Limit", 50000),
	number_key!(turn_limit, b"Turn Limit", 540),
	bits_key!(preferences, b"Preferences", 0x0198a7fe),
	bits_key!(rules, b"Rules", 0x000481df),
	number_key!(main_volume, b"Main Volume", 127),
	number_key!(sound_volume, b"Sound Volume", 127),
	number_key!(music_volume, b"Music Volume", 127),
	bits_key!(clean_map, b"CleanMap", 0x0001ae80),
	bits_key!(governor, b"Governor", 0),
	bits_key!(governor_never, b"Gov Prod Never", 0x00000018),
	bits_key!(governor_often, b"Gov Prod Often", 0),
	text_key!(leader_name, b"CustomLeaderName", ANSI_EMPTY),
	text_key!(leader_title, b"CustomLeaderTitle", ANSI_EMPTY),
	text_key!(formal_name, b"CustomFormalName", ANSI_EMPTY),
	text_key!(noun, b"CustomNoun", ANSI_EMPTY),
	text_key!(adjective, b"CustomAdjective", ANSI_EMPTY),
	number_key!(gender, b"CustomGender", 0),
	setting_key!(aridity, aridity, b"WorldAridity"),
	setting_key!(
		barbarian_activity,
		chosen_barbarian_activity,
		b"BarbarianActivity"
	),
	setting_key!(landmass, landmass, b"WorldLandmass"),
	setting_key!(ocean_coverage, ocean_coverage, b"WorldOceanCoverage"),
	setting_key!(temperature, temperature, b"WorldTemperature"),
	setting_key!(age, age, b"WorldAge"),
	setting_key!(world_size, world_size, b"WorldSize"),
	number_key!(seed, b"WorldSeed", 0),
	// A plain strncpy of 10 bytes: a name that long keeps no NUL, and the
	// writer's value then runs on into the bytes after it, the padding
	// before final_aridity, which nothing writes, so it ends after the ten.
	Key {
		name: b"WorldSeedName",
		kind: Kind::Text,
		value: 0,
		count: 1,
		access: Access::Text {
			default_text: STR_ZERO,
			load: |setup| setup.seed_name.view(),
			store: |setup, text| setup.seed_name.assign_n(text, 10),
		},
	},
	setting_key!(final_aridity, final_aridity, b"ActualWorldAridity"),
	setting_key!(
		final_barbarian_activity,
		barbarian_activity,
		b"ActualBarbarianActivity"
	),
	setting_key!(final_landmass, final_landmass, b"ActualWorldLandmass"),
	setting_key!(
		final_ocean_coverage,
		final_ocean_coverage,
		b"ActualWorldOceanCoverage"
	),
	setting_key!(
		final_temperature,
		final_temperature,
		b"ActualWorldTemperature"
	),
	setting_key!(final_age, final_age, b"ActualWorldAge"),
	// The size as chosen, as the map has no other.
	setting_key!(final_world_size, world_size, b"ActualWorldSize"),
	array_key!(final_civs, b"ActualCiv", -1, 31),
	number_key!(seafaring, b"Seafaring", 0),
];

fn key_name(k: &Key, i: u32) -> Vec<u8> {
	let mut name = k.name.to_vec();
	if k.count > 1 {
		name.extend_from_slice(&decimal(i as i32));
	}
	name
}

fn read_key(gs: &mut GameState, es: &mut EngineState, k: &Key, reset: i32) {
	for i in 0..k.count {
		let key = key_name(k, i);
		match (k.kind, k.access) {
			(
				Kind::Number,
				Access::Number {
					store,
					world_default,
					..
				},
			) => {
				let def = match world_default {
					Some(world_default) => world_default(&gs.scenario.map.world),
					None => k.value,
				};
				read_number(gs, es, &key, def, reset);
				let v = text_read_number(es);
				store(&mut gs.new_game, i, v);
			}
			(Kind::Bits, Access::Number { store, .. }) => {
				// The default's text is the game's temporary string.
				es.temp_str.assign(&bits_of(k.value as u32));
				let def = es.temp_str.view().to_vec();
				read_text(gs, es, &key, &def, reset);
				let v = text_read_bits(es);
				store(&mut gs.new_game, i, v);
			}
			(
				Kind::Text,
				Access::Text {
					default_text,
					store,
					..
				},
			) => {
				read_text(gs, es, &key, default_text.get(), reset);
				let field = text_read_field(es).map(<[u8]>::to_vec).unwrap_or_default();
				store(&mut gs.new_game, cstr::view(&field));
			}
			_ => unreachable!("each key's access is of its kind"),
		}
	}
}

fn write_key(gs: &GameState, es: &mut EngineState, k: &Key) {
	for i in 0..k.count {
		let key = key_name(k, i);
		match k.access {
			Access::Text { load, .. } => {
				let text = load(&gs.new_game).to_vec();
				write_text(gs, &key, &text);
			}
			Access::Number { load, .. } => {
				let v = load(&gs.new_game, i);
				write_number(gs, es, &key, v, i32::from(k.kind == Kind::Bits));
			}
		}
	}
}

/// The key's number, by atoi of the line: the default, as _itoa writes it
/// into the game's temporary string, where the file has no value.
pub fn read_int(cx: &mut Cx<'_>, key: &[u8], value: i32, flag: i32) -> i32 {
	read_number(cx.gs, cx.es, key, value, flag)
}

/// The line, which holds the key's text, or the default: the file is asked
/// only where its "Prefs Format" is 2.
pub fn read_string(cx: &mut Cx<'_>, key: &[u8], value: &[u8], flag: i32) -> Vec<u8> {
	read_text(cx.gs, cx.es, key, value, flag)
}

/// The number in decimal, or with `bits` its 32 bits as "1" and "0" from the
/// highest, through the game's temporary string. 1, or 0 where the file
/// cannot be written.
pub fn write_int(cx: &mut Cx<'_>, key: &[u8], value: u32, bits: i32) -> u32 {
	write_number(cx.gs, cx.es, key, value, bits)
}

pub fn write_string(gs: &mut GameState, key: &[u8], value: &[u8]) -> u32 {
	write_text(gs, key, cstr::view(value))
}

/// read_int, then write_int of what it read.
pub fn read_and_write_int(cx: &mut Cx<'_>, key: &[u8], value: i32) -> i32 {
	let v = read_int(cx, key, value, 0);
	write_int(cx, key, v as u32, 0);
	v
}

/// New code with no original address: read_int and write_int's number in the
/// file, but through none of the game's buffers (the value buffer, the text
/// reader's line, and the temporary string), for remaster settings that leave
/// the game's memory as they find it.
pub fn peek_int(gs: &mut GameState, key: &[u8], value: i32) -> i32 {
	match ini::get(file(gs), section(), key) {
		Some(v) => number(&v[..v.len().min(0xff)]),
		None => value,
	}
}

pub fn put_int(gs: &mut GameState, key: &[u8], value: i32) -> bool {
	ini::set(file(gs), section(), key, &decimal(value))
}

/// The new-game setup (`crate::game`'s NewGame) read key by key, each the
/// default with `reset` (but the file's format, which the reader always asks
/// the file for); the game's preferences then get the setup's bits too. The
/// keys are a table that the writer goes through too.
pub fn read_setup(cx: &mut Cx<'_>, reset: i32) {
	for k in &HEAD {
		read_key(cx.gs, cx.es, k, reset);
	}
	// The file's format, whatever `reset`: the top menu of a file of
	// format 1 is one more.
	if read_number(cx.gs, cx.es, format_key(), 2, 0) == 1 {
		cx.gs.new_game.top_menu += 1;
	}
	for k in &KEYS {
		read_key(cx.gs, cx.es, k, reset);
	}
	cx.gs.game.preferences |= cx.gs.new_game.preferences;
}

/// The setup written, its preferences first set to the game's, and "Prefs
/// Format" 2 before its keys.
pub fn write_setup(cx: &mut Cx<'_>) {
	cx.gs.new_game.preferences = cx.gs.game.preferences;
	write_number(cx.gs, cx.es, format_key(), 2, 0);
	for k in &HEAD {
		write_key(cx.gs, cx.es, k);
	}
	for k in &KEYS {
		// The ordinary game's custom names and gender belong to the
		// civilization we keep when an expanded scenario uses different IDs.
		if cx.gs.expanded_civs.is_some()
			&& (matches!(k.name, b"Faction" | b"ActualCiv") || k.name.starts_with(b"Custom"))
		{
			continue;
		}
		write_key(cx.gs, cx.es, k);
	}
}
