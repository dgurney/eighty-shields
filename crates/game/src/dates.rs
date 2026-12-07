//! The game's dates as texts (`game`'s Date): a date reset to the time
//! scale's start, the time units a turn has come to, and a date's text, the
//! year with its era and the month or week, or with the Mayan calendar the
//! preferences' FDT asks for, its long count and its tzolkin and haab dates.

use civ3_base::crt::{Arg, sprintf};
use civ3_base::literals::{Text, source};
use civ3_base::raw::load;
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_base::{FixedString, original_offset, record_code};

use crate::city::City;
use crate::engine::dataio::{BlockOwner, DataIOBase, Error, copy_saved};
use crate::engine::saved_fields::{read_saved_record_in, write_saved_record_in};
use crate::game::{DATE_BLOCK, Date, DateAt, Game, clamp_int};
use crate::image_strings::*;
use crate::state::{Cx, GameState, labels};

mod source_literals {
	pub const STR_DATE: &[u8] = b"DATE";
	pub const STR_DATE_LONG_COUNT: &[u8] = b"%d.%d.%d.%d.%d";
	pub const STR_DATE_NUMBER_NAME: &[u8] = b"%d %s";
	// The Mayan calendar's year.
	pub const DAYS_PER_YEAR: f32 = 365.25;
}

/// The haab months' and the tzolkin days' names, from 1 (the original's
/// tables of their addresses, `HAAB_MONTHS` and `TZOLKIN_DAYS`, whose first
/// entries are null).
const HAAB_MONTHS: [Option<Text>; 20] = [
	None,
	Some(STR_HAAB_MONTHS_1),
	Some(STR_HAAB_MONTHS_2),
	Some(STR_HAAB_MONTHS_3),
	Some(STR_HAAB_MONTHS_4),
	Some(STR_HAAB_MONTHS_5),
	Some(STR_HAAB_MONTHS_6),
	Some(STR_HAAB_MONTHS_7),
	Some(STR_HAAB_MONTHS_8),
	Some(STR_HAAB_MONTHS_9),
	Some(STR_HAAB_MONTHS_10),
	Some(STR_HAAB_MONTHS_11),
	Some(STR_HAAB_MONTHS_12),
	Some(STR_HAAB_MONTHS_13),
	Some(STR_HAAB_MONTHS_14),
	Some(STR_HAAB_MONTHS_15),
	Some(STR_HAAB_MONTHS_16),
	Some(STR_HAAB_MONTHS_17),
	Some(STR_HAAB_MONTHS_18),
	Some(STR_HAAB_MONTHS_19),
];
const TZOLKIN_DAYS: [Option<Text>; 21] = [
	None,
	Some(STR_TZOLKIN_DAYS_1),
	Some(STR_TZOLKIN_DAYS_2),
	Some(STR_TZOLKIN_DAYS_3),
	Some(STR_TZOLKIN_DAYS_4),
	Some(STR_TZOLKIN_DAYS_5),
	Some(STR_TZOLKIN_DAYS_6),
	Some(STR_TZOLKIN_DAYS_7),
	Some(STR_TZOLKIN_DAYS_8),
	Some(STR_TZOLKIN_DAYS_9),
	Some(STR_TZOLKIN_DAYS_10),
	Some(STR_TZOLKIN_DAYS_11),
	Some(STR_TZOLKIN_DAYS_12),
	Some(STR_TZOLKIN_DAYS_13),
	Some(STR_TZOLKIN_DAYS_14),
	Some(STR_TZOLKIN_DAYS_15),
	Some(STR_TZOLKIN_DAYS_16),
	Some(STR_TZOLKIN_DAYS_17),
	Some(STR_TZOLKIN_DAYS_18),
	Some(STR_TZOLKIN_DAYS_19),
	Some(STR_TZOLKIN_DAYS_20),
];

// The calendars' offsets, writable globals of the original that nothing
// writes: tzolkin_day_offset, tzolkin_number_offset, haab_month_offset and
// haab_day_offset.
const TZOLKIN_DAY_OFFSET: i32 = 20;
const TZOLKIN_NUMBER_OFFSET: i32 = 4;
const HAAB_MONTH_OFFSET: i32 = 18;
const HAAB_DAY_OFFSET: i32 = 8;

const NONE: u32 = 0xffff_ffff;
// The time scale's parts.
const PARTS: u32 = 7;
// The labels (their offsets in the text labels' table): the eras' BC and AD
// (by whether the year is not negative), the months' names, and the date's
// texts of years, months and weeks.
const LABEL_BC: u32 = 0x12a * 4;
const LABEL_MONTH: u32 = 0xbf8;
const LABEL_YEARS: u32 = 0xc28;
const LABEL_MONTHS: u32 = 0xc2c;
const LABEL_WEEKS: u32 = 0xc30;
// The Mayan calendar's day of 13 August 3114 BC, and its long count's parts
// in days (a baktun, katun, tun and uinal).
const LONG_COUNT_START: i32 = 0x1159f6;
const HAAB_START: i32 = 0x1159e2;
const BAKTUN: i32 = 144000;
const KATUN: i32 = 7200;
const TUN: i32 = 360;
const UINAL: i32 = 20;
const HAAB_YEAR: i32 = 365;
const TZOLKIN_NUMBERS: i32 = 13;
const TZOLKIN_DAY_COUNT: i32 = 20;

/// A year's days from the Mayan calendar's start: the year by the year's
/// days (365.25), with `days` added, cut by ftol.
fn days_of(year: i32, days: i32, day: i32) -> i32 {
	ftol(
		f64::from(year) * f64::from(source_literals::DAYS_PER_YEAR)
			+ f64::from(days)
			+ f64::from(day),
	)
}

/// The long count of the year and of `days` more (date_long_count_text,
/// which only the date's format reads, so its text is returned).
fn long_count(year: i32, days: i32) -> FixedString<0x108> {
	let total = f64::from(days) + f64::from(year) * f64::from(source_literals::DAYS_PER_YEAR);
	let d = (ftol(total) as u32).wrapping_add(LONG_COUNT_START as u32) as i32;
	let r1 = d % BAKTUN;
	let r2 = r1 % KATUN;
	let r3 = r2 % TUN;
	formatted(
		source_literals::STR_DATE_LONG_COUNT,
		&[
			Arg::from(d / BAKTUN),
			Arg::from(r1 / KATUN),
			Arg::from(r2 / TUN),
			Arg::from(r3 / UINAL),
			Arg::from(r3 % UINAL),
		],
	)
}

/// sprintf into a buffer of the original's.
fn formatted<const N: usize>(format: &[u8], args: &[Arg<'_>]) -> FixedString<N> {
	FixedString::from_text(&sprintf(format, args))
}

impl DateAt {
	/// Where the date's record's block is: the object that holds the date
	/// and the date's offset in it.
	pub fn place(self) -> (BlockOwner, u32) {
		let game = BlockOwner::Global(civ3_base::symbols::globals::GAME);
		match self {
			DateAt::Game => (game, original_offset!(Game, "date")),
			DateAt::PlagueStart => (game, original_offset!(Game, "plague.start")),
			DateAt::PlagueChecked => (game, original_offset!(Game, "plague.checked")),
			DateAt::Founded(city) => (BlockOwner::object(city), original_offset!(City, "founded")),
		}
	}

	/// The date itself.
	pub fn date(self, gs: &mut GameState) -> &mut Date {
		match self {
			DateAt::Game => &mut gs.game.date,
			DateAt::PlagueStart => &mut gs.game.plague.start,
			DateAt::PlagueChecked => &mut gs.game.plague.checked,
			DateAt::Founded(city) => &mut gs.cities[city].founded,
		}
	}
}

impl Date {
	/// A date at `place`, as `new` makes it for the place's owner and offset.
	pub fn at(gs: &GameState, place: crate::engine::dataio::BlockBound) -> Self {
		Date::new(gs, place.owner, place.offset)
	}

	/// A date at the time scale's start (its constructor): its DataIO, then
	/// `reset_to_start` for the object `owner` that holds it at `at`.
	pub fn new(gs: &GameState, owner: BlockOwner, at: u32) -> Self {
		let mut d = Date {
			io: DataIOBase::new(),
			..Date::default()
		};
		d.io.vtable = civ3_base::vtable!(DATE_VTABLE);
		d.reset_to_start(gs, owner, at);
		d
	}

	// The DATE record's slots take the date by its place, whose holder its
	// block's bounds name: its block (0x1c to 0x6f) set, and its size,
	// write and read.
	pub fn write(gs: &mut GameState, date: DateAt, bytes: &mut [u8]) -> u32 {
		let (owner, at) = date.place();
		let d = date.date(gs);
		let mut io = d.io;
		let n = write_saved_record_in(&mut io, owner, at, &*d, &DATE_BLOCK, bytes);
		d.io = io;
		n
	}

	pub fn read(gs: &mut GameState, date: DateAt, bytes: &[u8]) -> u32 {
		let (owner, at) = date.place();
		let d = date.date(gs);
		let mut io = d.io;
		let n = read_saved_record_in(&mut io, owner, at, d, &DATE_BLOCK, bytes);
		d.io = io;
		n
	}

	pub fn record_size(gs: &mut GameState, date: DateAt) -> u32 {
		let (owner, at) = date.place();
		let d = date.date(gs);
		d.io.set_block_in(owner, at, &DATE_BLOCK);
		d.io.block_record_size()
	}

	/// Its slot after DataIO's: a read in place that copies a fixed 0x50
	/// bytes of the record's (the block is 0x54) without its size, and
	/// returns the record's size with the header.
	pub fn read_old_record(&mut self, record: &[u8]) -> u32 {
		const COPIED: u32 = 0x50;
		if self.io.size <= 0 || self.io.block_begin.is_none() {
			return 0;
		}
		// A record that the bytes the reader has cut short fails as past
		// their end, where the original reads it past the file's view.
		if record.len() < DataIOBase::HEADER as usize {
			self.io.fail(1, 0);
			return 0;
		}
		let fourcc: u32 = load(record, 0);
		if self.io.fourcc != fourcc {
			civ3_core::process::debug_output(source::STR_FOURCC_MISMATCH);
			self.io.fail(0, Error::OutOfSync as u32);
			return 0;
		}
		let size: i32 = load(record, 4);
		let Some(payload) = self.io.payload(record, COPIED) else {
			return 0;
		};
		copy_saved(self, &DATE_BLOCK, payload, COPIED);
		(size as u32).wrapping_add(DataIOBase::HEADER as u32)
	}

	/// The date at the time scale's start: "DATE" and its block (0x1c to
	/// 0x6f) in the object `owner` at `at`, no text, the start's unit, month
	/// and week (from 0) and year. Its constructor's own part, which the
	/// original repeats on live dates.
	pub fn reset_to_start(&mut self, gs: &GameState, owner: BlockOwner, at: u32) {
		let setup = &gs.scenario.game_setup;
		self.io.fourcc = record_code(source_literals::STR_DATE, true);
		self.io.set_block_in(owner, at, &DATE_BLOCK);
		self.text[0] = 0;
		self.unit = setup.base_time_unit;
		self.month = setup.start_month - 1;
		self.week = setup.start_week - 1;
		self.unknown_6c = 1;
		self.year = setup.start_year;
	}

	/// The time units that `turn` turns come to on the time scale, a unit a
	/// turn past its parts; `self` is unread. The units per turn
	/// immediately follow the turn counts in the setup (0x009c4114 and
	/// 0x009c4130).
	pub fn units_at_turn(&mut self, gs: &GameState, turn: u32) -> i32 {
		let setup = &gs.scenario.game_setup;
		let mut turn = turn;
		let mut units: u32 = 0;
		for k in 0..PARTS as usize {
			let n = setup.turns_per_timescale_part[k] as u32;
			let per_turn = setup.time_units_per_turn[k] as u32;
			if turn < n {
				return (per_turn * turn + units) as i32;
			}
			units += per_turn * n;
			turn -= n;
		}
		(units + turn) as i32
	}

	/// The date at `turn` of a scale of weeks (0x005df080): the time scale's
	/// weeks then, from the start's week, as weeks (from 0) of years of 52
	/// from the start's year. Returns the week, from 1.
	pub fn set_turn_weeks(&mut self, gs: &GameState, turn: u32) -> u32 {
		let setup = &gs.scenario.game_setup;
		let (start_week, start_year) = (setup.start_week, setup.start_year);
		let weeks = ((self.units_at_turn(gs, turn) as u32)
			.wrapping_add(start_week as u32)
			.wrapping_sub(1)) as i32;
		self.year = (start_year as u32).wrapping_add((weeks / 52) as u32) as i32;
		self.week = weeks % 52;
		(weeks % 52 + 1) as u32
	}
}

/// The date's text (format(out, date)), appended to `out`: its year (none
/// as 1) and era as text parameters, then by its unit the years', the
/// months' (with the month's name) or the weeks' (the week) text into the
/// date's own text. With the Mayan calendar (its FDT 1 to 4) a date of
/// years or months is its long count instead, made with the tzolkin and
/// haab dates (which the original makes for any FDT but none, and keeps
/// the last). A label that the labels' table does not hold (check_ptr's
/// null) leaves the text parameter, or the date's text, as it was, as the
/// calls given null return 3.
pub fn date_format(cx: &mut Cx<'_>, out: &mut [u8], d: &mut Date) -> u32 {
	let label = |cx: &Cx<'_>, offset: u32| labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec);
	let year_or_1 = |d: &Date| if d.year == 0 { 1 } else { d.year };
	let year = year_or_1(d);
	let magnitude = if year < 0 {
		0u32.wrapping_sub(year as u32)
	} else {
		year as u32
	};
	civ3_engine::graphics::snippets::text_param_int(cx.es, 0, magnitude as i32);
	if let Some(era) = label(cx, LABEL_BC + if year_or_1(d) >= 0 { 4 } else { 0 }) {
		civ3_engine::graphics::snippets::text_param_string(
			cx.es,
			0,
			&era,
			NONE as i32,
			NONE as i32,
		);
	}
	let calendar = cx.gs.date_calendar;
	let mayan = calendar != 0;
	// Zeroed, so a date with no unit appends an empty string rather than
	// unset stack bytes.
	let mut mayan_text = [0u8; 0x100];
	let copy_text = |to: &mut [u8; 0x100], from: &[u8]| {
		let n = from.len().min(to.len() - 1);
		to[..n].copy_from_slice(&from[..n]);
		to[n] = 0;
	};
	let mayan_date = |month: i32, mayan_text: &mut [u8; 0x100]| {
		let days = date_month_days(month);
		copy_text(mayan_text, long_count(year_or_1(d), days).view());
		let tzolkin = date_tzolkin(0, month, year);
		let haab = date_haab(0, month, year);
		let both: FixedString<0x108> = formatted(
			source::STR_TWO_TEXTS,
			&[Arg::from(haab.view()), Arg::from(tzolkin.view())],
		);
		copy_text(mayan_text, both.view());
	};
	let mut text = 0;
	match d.unit {
		Date::YEARS => {
			if mayan {
				mayan_date(0, &mut mayan_text);
			}
			text = LABEL_YEARS;
		}
		Date::MONTHS => {
			if mayan {
				mayan_date(d.month + 1, &mut mayan_text);
			}
			if let Some(month) = label(cx, LABEL_MONTH + 4 * d.month as u32) {
				civ3_engine::graphics::snippets::text_param_string(
					cx.es,
					1,
					&month,
					NONE as i32,
					NONE as i32,
				);
			}
			text = LABEL_MONTHS;
		}
		Date::WEEKS => {
			civ3_engine::graphics::snippets::text_param_int(cx.es, 1, d.week + 1);
			text = LABEL_WEEKS;
		}
		_ => {}
	}
	if text != 0 {
		if let Some(input) = label(cx, text) {
			cx.ui
				.process_text_snippet(cx.gs, cx.es, &input, d.text.data_mut());
		}
	}
	let from_mayan = mayan && d.unit != Date::WEEKS && (1..=4).contains(&calendar);
	if from_mayan {
		cstr::append(out, &mayan_text);
	} else {
		cstr::append(out, d.text.view());
	}
	// The original's string copy leaves eax 0.
	0
}

/// The game's date appended to the engine's temporary string.
pub fn date_append_text(cx: &mut Cx<'_>) -> u32 {
	let mut out = *cx.es.temp_str;
	let r = date_format_current(cx, out.data_mut());
	*cx.es.temp_str = out;
	r
}

/// A month's days before it, as the original's switch over the months
/// leaves them: none, whatever the month.
pub fn date_month_days(month: i32) -> i32 {
	let _ = month;
	0
}

/// The haab date of a year's day (`day` plus the year's days before its
/// month `month`, none): its day of the month and the month's name, its
/// text (date_haab_text, which only the date's format reads).
pub fn date_haab(day: i32, month: i32, year: i32) -> FixedString<0x104> {
	let days = if (month as u32).wrapping_sub(1) <= 10 {
		date_month_days(month - 1)
	} else {
		0
	};
	let v = days_of(year, days, day);
	let r = ((HAAB_DAY_OFFSET as u32)
		.wrapping_add(v as u32)
		.wrapping_add((HAAB_MONTH_OFFSET as u32).wrapping_mul(20))
		.wrapping_add(HAAB_START as u32) as i32)
		% HAAB_YEAR;
	let m = clamp_int(r / 20 + 1, 1, 19);
	formatted(
		source_literals::STR_DATE_NUMBER_NAME,
		&[
			Arg::from(r % 20),
			Arg::Text(HAAB_MONTHS[m as usize].map(|t| t.get())),
		],
	)
}

/// The tzolkin date: its number of 13 and its day's name of 20, its text
/// (date_tzolkin_text, which only the date's format reads).
pub fn date_tzolkin(day: i32, month: i32, year: i32) -> FixedString<0x108> {
	let days = if (month as u32).wrapping_sub(1) <= 10 {
		date_month_days(month - 1)
	} else {
		0
	};
	let v = days_of(year, days, day);
	let d = (v as u32).wrapping_add(LONG_COUNT_START as u32);
	let number = ((TZOLKIN_NUMBER_OFFSET as u32)
		.wrapping_add(d)
		.wrapping_sub(1) as i32)
		% TZOLKIN_NUMBERS
		+ 1;
	let name = clamp_int(
		((TZOLKIN_DAY_OFFSET as u32).wrapping_add(d).wrapping_sub(1) as i32) % TZOLKIN_DAY_COUNT
			+ 1,
		1,
		20,
	);
	formatted(
		source_literals::STR_DATE_NUMBER_NAME,
		&[
			Arg::from(number),
			Arg::Text(TZOLKIN_DAYS[name as usize].map(|t| t.get())),
		],
	)
}

/// The game's date at its turn: a date of the frame's, at the start,
/// brought to the game's turn by its unit.
pub fn current_date(gs: &GameState) -> Date {
	let mut d = Date::new(gs, BlockOwner::Frame, 0);
	let turn = gs.game.turn;
	let setup = &gs.scenario.game_setup;
	let (month, year) = (setup.start_month, setup.start_year);
	match d.unit {
		Date::YEARS => {
			d.year = (d.units_at_turn(gs, turn as u32) as u32).wrapping_add(year as u32) as i32;
		}
		Date::MONTHS => {
			let i = (d.units_at_turn(gs, turn as u32) as u32)
				.wrapping_add(month as u32)
				.wrapping_sub(1) as i32;
			d.month = i % 12;
			d.year = ((i / 12) as u32).wrapping_add(year as u32) as i32;
		}
		Date::WEEKS => {
			d.set_turn_weeks(gs, turn as u32);
		}
		_ => {}
	}
	d
}

/// The text of the game's date into `out` (format_current(out)): the
/// current date, formatted.
pub fn date_format_current(cx: &mut Cx<'_>, out: &mut [u8]) -> u32 {
	let mut d = current_date(cx.gs);
	date_format(cx, out, &mut d);
	0
}
