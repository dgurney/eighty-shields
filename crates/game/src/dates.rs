//! The game's dates as texts (`game`'s GameDate): a date reset to the time
//! scale's start, the time units a turn has come to, and a date's text, the
//! year with its era and the month or week, or with the Mayan calendar the
//! preferences' FDT asks for, its haab and tzolkin dates.

use civ3_base::crt::{Arg, sprintf};
use civ3_base::literals::{Text, source};
use civ3_base::raw::load;
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_base::{FixedString, original_offset, record_code};

use crate::city::City;
use crate::engine::dataio::{BlockOwner, DataIOBase, Error, copy_saved};
use crate::engine::saved_fields::{read_saved_record_in, write_saved_record_in};
use crate::game::{DATE_BLOCK, DateAt, Game, GameDate, clamp_int};
use crate::image_strings::*;
use crate::state::{Cx, GameState, labels};

mod source_literals {
	pub const STR_DATE: &[u8] = b"DATE";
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

/// A text parameter's gender or plural left as the label has it.
const NONE: i32 = -1;
// The labels (their offsets in the text labels' table): the eras' BC and AD
// (by whether the year is not negative), the months' names, and the date's
// texts of years, months and weeks.
const LABEL_BC: u32 = 0x12a * 4;
const LABEL_MONTH: u32 = 0xbf8;
const LABEL_YEARS: u32 = 0xc28;
const LABEL_MONTHS: u32 = 0xc2c;
const LABEL_WEEKS: u32 = 0xc30;
// The Mayan calendar's day of 13 August 3114 BC.
const LONG_COUNT_START: i32 = 0x1159f6;
const HAAB_START: i32 = 0x1159e2;
const HAAB_YEAR: i32 = 365;
const TZOLKIN_NUMBERS: i32 = 13;
const TZOLKIN_DAY_COUNT: i32 = 20;

/// A year's days from the Mayan calendar's start: the year by the year's
/// days (365.25), cut by ftol. The original adds the days of the months
/// before the date's, but its table of them leaves none.
fn days_of(year: i32) -> i32 {
	ftol(f64::from(year) * f64::from(source_literals::DAYS_PER_YEAR))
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
	pub fn date(self, gs: &mut GameState) -> &mut GameDate {
		match self {
			DateAt::Game => &mut gs.game.date,
			DateAt::PlagueStart => &mut gs.game.plague.start,
			DateAt::PlagueChecked => &mut gs.game.plague.checked,
			DateAt::Founded(city) => &mut gs.cities[city].founded,
		}
	}
}

impl GameDate {
	/// A date at `place`, as `new` makes it for the place's owner and offset.
	pub fn at(gs: &GameState, place: crate::engine::dataio::BlockBound) -> Self {
		GameDate::new(gs, place.owner, place.offset)
	}

	/// A date at the time scale's start (its constructor): its DataIO, then
	/// `reset_to_start` for the object `owner` that holds it at `at`.
	pub fn new(gs: &GameState, owner: BlockOwner, at: u32) -> Self {
		let mut d = GameDate {
			io: DataIOBase::new(),
			..GameDate::default()
		};
		d.io.vtable = civ3_base::vtable!(GAME_DATE_VTABLE);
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
			self.io.fail(Error::PastEnd);
			return 0;
		}
		let fourcc: u32 = load(record, 0);
		if self.io.fourcc != fourcc {
			civ3_core::process::debug_output(source::STR_FOURCC_MISMATCH);
			// As DataIO's read, which reports a system error here.
			self.io.fail(Error::System);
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
		self.date_marker = 1;
		self.year = setup.start_year;
	}

	/// The time units that `turn` turns come to on the time scale, a unit a
	/// turn past its parts; `self` is unread. The units per turn
	/// immediately follow the turn counts in the setup (0x009c4114 and
	/// 0x009c4130).
	pub fn elapsed_time(&mut self, gs: &GameState, mut turn: u32) -> i32 {
		let setup = &gs.scenario.game_setup;
		let mut units: u32 = 0;
		for (&n, &per_turn) in setup
			.turns_per_timescale_part
			.iter()
			.zip(&setup.time_units_per_turn)
		{
			let (n, per_turn) = (n as u32, per_turn as u32);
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
	pub fn week_at_turn(&mut self, gs: &GameState, turn: u32) -> u32 {
		let setup = &gs.scenario.game_setup;
		let (start_week, start_year) = (setup.start_week, setup.start_year);
		let weeks = self
			.elapsed_time(gs, turn)
			.wrapping_add(start_week)
			.wrapping_sub(1);
		self.year = start_year.wrapping_add(weeks / 52);
		self.week = weeks % 52;
		(weeks % 52 + 1) as u32
	}
}

/// The date's text (format(out, date)), appended to `out`: its year (none
/// as 1) and era as text parameters, then by its unit the years', the
/// months' (with the month's name) or the weeks' (the week) text into the
/// date's own text. With the Mayan calendar (its FDT 1 to 4) a date of
/// years or months is its haab and tzolkin dates instead (which the
/// original makes for any FDT but none). A label that the labels' table does not hold (check_ptr's
/// null) leaves the text parameter, or the date's text, as it was, as the
/// calls given null return 3.
pub fn say_date(cx: &mut Cx<'_>, out: &mut [u8], date: &mut GameDate) {
	let label = |cx: &Cx<'_>, offset: u32| labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec);
	let year = if date.year == 0 { 1 } else { date.year };
	civ3_engine::graphics::snippets::text_param_int(cx.es, 0, year.wrapping_abs());
	if let Some(era) = label(cx, LABEL_BC + if year >= 0 { 4 } else { 0 }) {
		civ3_engine::graphics::snippets::text_param_string(cx.es, 0, &era, NONE, NONE);
	}
	let calendar = cx.gs.calendar_preference;
	let mayan = calendar != 0;
	// The haab and tzolkin dates in the original's buffer, empty for a date
	// of another unit. The original formats the long count into the buffer
	// first, which they overwrite.
	let mut mayan_text = [0u8; 0x100];
	if mayan && matches!(date.unit, GameDate::YEARS | GameDate::MONTHS) {
		let both: FixedString<0x108> = formatted(
			source::STR_TWO_TEXTS,
			&[
				Arg::from(mayan_haab(year).view()),
				Arg::from(mayan_tzolkin(year).view()),
			],
		);
		let view = both.view().len().min(mayan_text.len() - 1);
		mayan_text[..view].copy_from_slice(&both.view()[..view]);
	}
	let text = match date.unit {
		GameDate::YEARS => Some(LABEL_YEARS),
		GameDate::MONTHS => {
			if let Some(month) = label(cx, LABEL_MONTH + 4 * date.month as u32) {
				civ3_engine::graphics::snippets::text_param_string(cx.es, 1, &month, NONE, NONE);
			}
			Some(LABEL_MONTHS)
		}
		GameDate::WEEKS => {
			civ3_engine::graphics::snippets::text_param_int(cx.es, 1, date.week + 1);
			Some(LABEL_WEEKS)
		}
		_ => None,
	};
	if let Some(input) = text.and_then(|text| label(cx, text)) {
		cx.ui
			.process_text_snippet(cx.gs, cx.es, &input, date.text.data_mut());
	}
	let from_mayan = mayan && date.unit != GameDate::WEEKS && (1..=4).contains(&calendar);
	if from_mayan {
		cstr::append(out, &mayan_text);
	} else {
		cstr::append(out, date.text.view());
	}
	// The original's string copy leaves eax 0.
}

/// The game's date appended to the engine's temporary string.
pub fn append_current_date(cx: &mut Cx<'_>) {
	let mut out = *cx.es.temp_str;
	say_current_date(cx, out.data_mut());
	*cx.es.temp_str = out;
}

/// The haab date of the year's first day: its day of the month and the
/// month's name, its text (date_haab_text, which only the date's format
/// reads).
pub fn mayan_haab(year: i32) -> FixedString<0x104> {
	let v = days_of(year);
	let r = HAAB_DAY_OFFSET
		.wrapping_add(v)
		.wrapping_add(HAAB_MONTH_OFFSET.wrapping_mul(20))
		.wrapping_add(HAAB_START)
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

/// The tzolkin date of the year's first day: its number of 13 and its
/// day's name of 20, its text (date_tzolkin_text, which only the date's
/// format reads).
pub fn mayan_tzolkin(year: i32) -> FixedString<0x108> {
	let d = days_of(year).wrapping_add(LONG_COUNT_START);
	let number = TZOLKIN_NUMBER_OFFSET.wrapping_add(d).wrapping_sub(1) % TZOLKIN_NUMBERS + 1;
	let name = clamp_int(
		TZOLKIN_DAY_OFFSET.wrapping_add(d).wrapping_sub(1) % TZOLKIN_DAY_COUNT + 1,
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
pub fn current_date(gs: &GameState) -> GameDate {
	let mut date = GameDate::new(gs, BlockOwner::Frame, 0);
	let turn = gs.game.turn;
	let setup = &gs.scenario.game_setup;
	let (month, year) = (setup.start_month, setup.start_year);
	match date.unit {
		GameDate::YEARS => {
			date.year = date.elapsed_time(gs, turn as u32).wrapping_add(year);
		}
		GameDate::MONTHS => {
			let i = date
				.elapsed_time(gs, turn as u32)
				.wrapping_add(month)
				.wrapping_sub(1);
			date.month = i % 12;
			date.year = (i / 12).wrapping_add(year);
		}
		GameDate::WEEKS => {
			date.week_at_turn(gs, turn as u32);
		}
		_ => {}
	}
	date
}

/// The text of the game's date into `out` (format_current(out)): the
/// current date, formatted.
pub fn say_current_date(cx: &mut Cx<'_>, out: &mut [u8]) {
	let mut d = current_date(cx.gs);
	say_date(cx, out, &mut d);
}
