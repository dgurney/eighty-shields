// The game's dates as texts (civ3/include/civ3/game/game.h's Date): a date
// reset to the time scale's start, the time units a turn has come to, and a
// date's text, the year with its era and the month or week, or with the
// Mayan calendar the preferences' FDT asks for, its long count and its
// tzolkin and haab dates.

#include "civ3/crt/format.h"
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(date_format_current);
CIV3_HAND_WRITTEN(date_haab);
CIV3_HAND_WRITTEN(date_month_days);
CIV3_HAND_WRITTEN(date_tzolkin);
CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);

namespace {

using civ3::Date;
using civ3::Field;
using rc::Cpu;

namespace globals = civ3::globals;
using civ3::call;

constexpr uint32_t none = 0xFFFFFFFFu;
// The time scale's parts.
constexpr uint32_t parts = 7;
// The labels (their offsets in the text labels' table): the eras' BC and AD
// (by whether the year is not negative), the months' names, and the date's
// texts of years, months and weeks.
constexpr uint32_t label_bc = 0x12a * 4, label_month = 0xbf8, label_years = 0xc28, label_months = 0xc2c, label_weeks = 0xc30;
// The Mayan calendar's day of 13 August 3114 BC, and its long count's parts
// in days (a baktun, katun, tun and uinal).
constexpr int32_t long_count_start = 0x1159f6, haab_start = 0x1159e2;
constexpr int32_t baktun = 144000, katun = 7200, tun = 360, uinal = 20;
constexpr int32_t haab_year = 365, tzolkin_numbers = 13, tzolkin_days = 20;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(uint32_t v) { return static_cast<int32_t>(v); }
int32_t field(const Cpu& c, uint32_t g) { return Field<int32_t>(c.mem, g); }

uint32_t label(Cpu& c, uint32_t offset) {
	return civ3::call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                         {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

// A year's days from the Mayan calendar's start: the year by the year's days
// (365.25) at the x87's precision, with `days` added, cut by _ftol.
int32_t days_of(Cpu& c, int32_t year, int32_t days, int32_t day) {
	rc::fpush(c, static_cast<double>(year));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::days_per_year), '*', false);
	rc::farith(c, 0, static_cast<double>(days), '+', false);
	rc::farith(c, 0, static_cast<double>(day), '+', false);
	return static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
}

int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v <= lo ? lo : v >= hi ? hi : v; }

// The long count of the year (none counting as 1) and of `days` more, into
// the long count's text.
void long_count(Cpu& c, int32_t year, int32_t days) {
	rc::fpush(c, static_cast<double>(days));
	rc::fpush(c, static_cast<double>(year));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::days_per_year), '*', false);
	rc::farith(c, 1, c.fpu.st[c.fpu.top & 7], '+', false);
	rc::fpop(c);
	const int32_t d = i32(u32(static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c))) + u32(long_count_start));
	const int32_t r1 = d % baktun, r2 = r1 % katun, r3 = r2 % tun;
	civ3::crt::format(c, globals::date_long_count_text, globals::str_date_long_count,
		static_cast<int32_t>(u32(d / baktun)),
		static_cast<int32_t>(u32(r1 / katun)),
		static_cast<int32_t>(u32(r2 / tun)),
		static_cast<int32_t>(u32(r3 / uinal)),
		static_cast<int32_t>(u32(r3 % uinal)));
}

} // namespace

// A month's days before it, as the original's switch over the months
// leaves them: none, whatever the month.
CIV3_CDECL(date_month_days) {
	static_cast<void>(c);
	return 0;
}

// The haab date of a year's day (`day` plus the year's days before its month
// `month`, none): its day of the month and the month's name, into its text.
// The original keeps the month's days in its argument's slot.
CIV3_CDECL(date_haab) {
	const int32_t day = i32(A(0)), month = i32(A(1)), year = i32(A(2));
	const uint32_t days = u32(month - 1) <= 10 ? civ3::call(c, civ3_date_month_days, {u32(month - 1)}) : 0;
	rc::wr32(c.mem, c.esp + 8, days);
	const int32_t v = days_of(c, year, i32(days), day);
	const int32_t r = i32(u32(field(c, globals::haab_day_offset)) + u32(v) + u32(field(c, globals::haab_month_offset)) * 20 +
	                      u32(haab_start)) %
	                  haab_year;
	const int32_t m = clamp(r / 20 + 1, 1, 19);
	civ3::crt::format(c, globals::date_haab_text, globals::str_date_number_name,
		static_cast<int32_t>(u32(r % 20)),
		civ3::crt::string_arg(c, rc::rd32(c.mem, globals::haab_months + 4 * u32(m))));
	return globals::date_haab_text;
}

// The tzolkin date: its number of 13 and its day's name of 20, into its text.
CIV3_CDECL(date_tzolkin) {
	const int32_t day = i32(A(0)), month = i32(A(1)), year = i32(A(2));
	const uint32_t days = u32(month - 1) <= 10 ? civ3::call(c, civ3_date_month_days, {u32(month - 1)}) : 0;
	rc::wr32(c.mem, c.esp + 8, days);
	const int32_t v = days_of(c, year, i32(days), day);
	const int32_t d = i32(u32(v) + u32(long_count_start));
	const int32_t number = i32(u32(field(c, globals::tzolkin_number_offset)) + u32(d) - 1) % tzolkin_numbers + 1;
	const int32_t name = clamp(i32(u32(field(c, globals::tzolkin_day_offset)) + u32(d) - 1) % tzolkin_days + 1, 1, 20);
	civ3::crt::format(c, globals::date_tzolkin_text, globals::str_date_number_name,
		static_cast<int32_t>(u32(number)),
		civ3::crt::string_arg(c, rc::rd32(c.mem, globals::tzolkin_days + 4 * u32(name))));
	return globals::date_tzolkin_text;
}

// The date's text (format(out, date)), appended to `out`: its year (none as
// 1) and era as text parameters, then by its unit the years', the months'
// (with the month's name) or the weeks' (the week) text into the date's own
// at 0x1c. With the Mayan calendar (its FDT 1 to 4) a date of years or
// months is its long count instead, made with the tzolkin and haab dates
// (which the original makes for any FDT but none, and keeps the last).
CIV3_CDECL(date_format) {
	const uint32_t out = A(0);
	const Date d(c, A(1));
	const auto year_or_1 = [&] { return d.year() == 0 ? 1 : d.year().get(); };
	const int32_t year = year_or_1();
	call(c, civ3_text_param_int, {0, year < 0 ? 0u - u32(year) : u32(year)});
	call(c, civ3_text_param_string, {0, label(c, label_bc + (year_or_1() >= 0 ? 4 : 0)), none, none});
	const int32_t calendar = field(c, globals::date_calendar);
	const bool mayan = calendar != 0;
	// A date of no unit appends it empty (docs/re/departures.md, "A Mayan date of no unit").
	char mayan_text[0x100] = {};
	const auto copy_text = [&](uint32_t from) { std::strncpy(mayan_text, civ3::ptr(c, from), sizeof mayan_text - 1); }; // raw: a host buffer
	const auto mayan_date = [&](int32_t month) {
		const int32_t days = i32(call(c, civ3_date_month_days, {u32(month)}));
		long_count(c, year_or_1(), days);
		copy_text(globals::date_long_count_text);
		const uint32_t tzolkin = call(c, civ3_date_tzolkin, {0, u32(month), u32(year)});
		const uint32_t haab = call(c, civ3_date_haab, {0, u32(month), u32(year)});
		civ3::crt::format(c, globals::date_mayan_text, globals::str_two_texts, civ3::crt::string_arg(c, haab), civ3::crt::string_arg(c, tzolkin));
		copy_text(globals::date_mayan_text);
	};
	uint32_t text = 0;
	switch (int32_t{d.unit()}) {
	case Date::years:
		if (mayan) mayan_date(0);
		text = label_years;
		break;
	case Date::months:
		if (mayan) mayan_date(d.month() + 1);
		call(c, civ3_text_param_string, {1, label(c, label_month + 4 * u32(d.month())), none, none});
		text = label_months;
		break;
	case Date::weeks:
		call(c, civ3_text_param_int, {1, u32(d.week() + 1)});
		text = label_weeks;
		break;
	default: break;
	}
	if (text) call(c, civ3_process_text_snippet, {label(c, text), d.addr + 0x1c});
	const bool from_mayan = mayan && d.unit() != Date::weeks && calendar >= 1 && calendar <= 4;
	civ3::guest_strcat(c, out, from_mayan ? mayan_text : civ3::ptr(c, d.addr + 0x1c));
	// The original's string copy leaves eax 0.
	return 0;
}

namespace civ3::date {

// A date at the time scale's start: "DATE" and its block (0x1c to 0x6f), no
// text, the start's unit, month and week (from 0) and year. The original
// leaves eax the year.
uint32_t construct(rc::Cpu& c, Date d) {
	d.io().fourcc() = call_import(c, imports::mmioStringToFOURCCA, {globals::str_date, DataIO::mmio_toupper});
	call_method(c, civ3_dataio_set_block, d.addr, {d.addr + Date::block_first, d.addr + Date::block_last, 4});
	rc::wr8(c.mem, d.addr + 0x1c, 0);
	d.unit() = field(c, globals::game_setup_time_unit);
	d.month() = field(c, globals::game_setup_start_month) - 1;
	d.week() = field(c, globals::game_setup_start_week) - 1;
	rc::wr32(c.mem, d.addr + 0x6c, 1);
	d.year() = field(c, globals::game_setup_start_year);
	return u32(d.year());
}

// The time units that `turn` turns come to on the time scale, a unit a turn
// past its parts; `this` is unread. The original reads the parts' units in
// its loop from their turns' address and after it from their own.
int32_t units_at_turn(rc::Cpu& c, Date, uint32_t turn) {
	uint32_t units = 0;
	for (uint32_t k = 0; k < parts; ++k) {
		const uint32_t n = u32(field(c, globals::game_setup_turns_per_timescale_part + 4 * k));
		if (turn < n) return i32(u32(field(c, globals::game_setup_time_units + 4 * k)) * turn + units);
		units += u32(field(c, globals::game_setup_turns_per_timescale_part + 0x1c + 4 * k)) * n;
		turn -= n;
	}
	return i32(units + turn);
}

// The date at `turn` of a scale of weeks (0x005df080): the time scale's
// weeks then, from the start's week, as weeks (from 0) of years of 52 from
// the start's year. Returns the week, from 1.
uint32_t set_turn_weeks(rc::Cpu& c, Date d, uint32_t turn) {
	const int32_t weeks = i32(u32(units_at_turn(c, d, turn)) + u32(field(c, globals::game_setup_start_week)) - 1);
	d.year() = i32(u32(field(c, globals::game_setup_start_year)) + u32(weeks / 52));
	d.week() = weeks % 52;
	return u32(weeks % 52 + 1);
}

} // namespace civ3::date

// The text of the game's date into `out` (format_current(out)): a date of
// the frame's, at the start, brought to the game's turn by its unit, then
// formatted and destructed. The date stays at the original's place in the
// frame, which its calls take.
CIV3_CDECL(date_format_current) {
	constexpr uint32_t depth = 0x7c;
	const uint32_t out = A(0);
	const Date d(c, c.esp - 0x7c);
	const int32_t turn = civ3::the_game(c).turn();
	civ3::method_at(c, depth, civ3_dataio_construct, d.addr);
	d.io().vtable() = globals::date_vtable;
	d.io().fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {globals::str_date, civ3::DataIO::mmio_toupper});
	civ3::method_at(c, depth, civ3_dataio_set_block, d.addr, {d.addr + Date::block_first, d.addr + Date::block_last, 4});
	const int32_t month = field(c, globals::game_setup_start_month), year = field(c, globals::game_setup_start_year);
	d.unit() = field(c, globals::game_setup_time_unit);
	rc::wr8(c.mem, d.addr + 0x1c, 0);
	d.month() = month - 1;
	d.week() = field(c, globals::game_setup_start_week) - 1;
	d.year() = year;
	rc::wr32(c.mem, d.addr + 0x6c, 1);
	switch (int32_t{d.unit()}) {
	case Date::years: d.year() = i32(u32(civ3::direct_at<civ3::date::units_at_turn>(c, depth, d, u32(turn))) + u32(year)); break;
	case Date::months: {
		const int32_t i = i32(u32(civ3::direct_at<civ3::date::units_at_turn>(c, depth, d, u32(turn))) + u32(month) - 1);
		d.month() = i % 12;
		d.year() = i32(u32(i / 12) + u32(year));
		break;
	}
	case Date::weeks: civ3::direct_at<civ3::date::set_turn_weeks>(c, depth, d, u32(turn)); break;
	default: break;
	}
	civ3::call_at(c, depth, civ3_date_format, {out, d.addr});
	return civ3::method_at(c, depth, civ3_dataio_destruct, d.addr);
}

// The game's date appended to temp_str.
CIV3_CDECL(date_append_text) { return civ3::call(c, civ3_date_format_current, {globals::temp_str}); }

// The DATE record's block (0x1c to 0x6f) set, and its size, write and read;
// and its slot after DataIO's, a read in place that copies a fixed 0x50
// bytes of the record's (the block is 0x54) without its size, and returns
// the record's size with the header.
namespace {
void date_block(rc::Cpu& c, uint32_t self) {
	civ3::call_method(c, civ3_dataio_set_block, self, {self + civ3::Date::block_first, self + civ3::Date::block_last, 4});
}
} // namespace

CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_fail);
CIV3_THISCALL(date_record_size, 0) {
	date_block(c, c.ecx);
	return civ3::call_method(c, civ3_dataio_record_size, c.ecx);
}

CIV3_THISCALL(date_write, 1) {
	const uint32_t self = c.ecx, bytes = A(0);
	date_block(c, self);
	return civ3::call_method(c, civ3_dataio_write, self, {bytes});
}

CIV3_THISCALL(date_read, 1) {
	const uint32_t self = c.ecx, bytes = A(0);
	date_block(c, self);
	return civ3::call_method(c, civ3_dataio_read, self, {bytes});
}

CIV3_THISCALL(date_copy_record, 1) {
	constexpr uint32_t copied = 0x50;
	const civ3::DataIO io(c, c.ecx);
	const uint32_t record = A(0);
	if (io.size() <= 0 || !io.block_begin().get()) return 0;
	if (io.fourcc() != rc::rd32(c.mem, record)) {
		civ3::call_import(c, civ3::imports::OutputDebugStringA, {globals::str_fourcc_mismatch});
		civ3::call_method(c, civ3_dataio_fail, io.addr, {0, civ3::DataIO::out_of_sync});
		return 0;
	}
	uint32_t eax = 0, n = copied / 4, src = record + civ3::DataIO::header, dst = io.addr + civ3::Date::block_first;
	rc::rep_movs<uint32_t>(c, c.mem, eax, n, src, dst);
	return rc::rd32(c.mem, record + 4) + civ3::DataIO::header;
}

CIV3_ADAPTER(date_construct, civ3::date::construct);
CIV3_ADAPTER(date_units_at_turn, civ3::date::units_at_turn);
CIV3_ADAPTER(date_set_turn_weeks, civ3::date::set_turn_weeks);
