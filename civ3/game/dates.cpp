// The game's dates as texts (civ3/include/civ3/game/game.h's Date): a date
// reset to the time scale's start, the time units a turn has come to, and a
// date's text, the year with its era and the month or week, or with the
// Mayan calendar the preferences' FDT asks for, its long count and its
// tzolkin and haab dates.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/dates.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "platform/process.h"
#include "civ3/crt/format.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/bytes.h"

namespace {
namespace source_literals {

CIV3_STRING(str_date, "DATE");
CIV3_STRING(str_date_long_count, "%d.%d.%d.%d.%d");
CIV3_STRING(str_date_number_name, "%d %s");

} // namespace source_literals
} // namespace

namespace {

using civ3::Date;
using rc::Cpu;

CIV3_GLOBAL(tzolkin_day_names, tzolkin_days, civ3::gaddr<const char>[21]);
CIV3_GLOBAL(haab_months, haab_months, civ3::gaddr<const char>[20]);
CIV3_GLOBAL(date_long_count_text, date_long_count_text, char[0x108]);
CIV3_GLOBAL(date_mayan_text, date_mayan_text, char[0x108]);
CIV3_GLOBAL(date_tzolkin_text, date_tzolkin_text, char[0x108]);
CIV3_GLOBAL(date_haab_text, date_haab_text, char[0x104]);
CIV3_GLOBAL_INIT(tzolkin_day_offset, tzolkin_day_offset, int32_t, 20);
CIV3_GLOBAL_INIT(tzolkin_number_offset, tzolkin_number_offset, int32_t, 4);
CIV3_GLOBAL_INIT(haab_month_offset, haab_month_offset, int32_t, 18);
CIV3_GLOBAL_INIT(haab_day_offset, haab_day_offset, int32_t, 8);
CIV3_GLOBAL(date_calendar, date_calendar, int32_t);

// The Mayan calendar's year.
CIV3_LITERAL(days_per_year, float, 365.25f);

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

civ3::gaddr<char> label(Cpu& c, uint32_t offset) {
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::the_text_buffer(c),
		civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
}

// A year's days from the Mayan calendar's start: the year by the year's days
// (365.25), with `days` added, cut by ftol.
int32_t days_of(int32_t year, int32_t days, int32_t day) {
	return civ3::ftol(static_cast<double>(year) * static_cast<double>(days_per_year.get()) +
	                  static_cast<double>(days) + static_cast<double>(day));
}

int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v <= lo ? lo : v >= hi ? hi : v; }

// The long count of the year (none counting as 1) and of `days` more, into
// the long count's text.
void long_count(Cpu& c, int32_t year, int32_t days) {
	const double total =
		static_cast<double>(days) + static_cast<double>(year) * static_cast<double>(days_per_year.get());
	const int32_t d = i32(u32(civ3::ftol(total)) + u32(long_count_start));
	const int32_t r1 = d % baktun, r2 = r1 % katun, r3 = r2 % tun;
	civ3::crt::format(c, date_long_count_text(c).ptr(), ::source_literals::str_date_long_count.ptr(),
		static_cast<int32_t>(u32(d / baktun)),
		static_cast<int32_t>(u32(r1 / katun)),
		static_cast<int32_t>(u32(r2 / tun)),
		static_cast<int32_t>(u32(r3 / uinal)),
		static_cast<int32_t>(u32(r3 % uinal)));
}

} // namespace

// A month's days before it, as the original's switch over the months
// leaves them: none, whatever the month.
int32_t civ3::game::date_month_days(rc::Cpu&, int32_t) {
	return 0;
}

// The haab date of a year's day (`day` plus the year's days before its month
// `month`, none): its day of the month and the month's name, into its text.
// The original keeps the month's days in its argument's slot.
civ3::gaddr<char> civ3::game::date_haab(rc::Cpu& c, int32_t day, int32_t month, int32_t year) {
	int32_t month_slot_storage = month;
	const int32_t days = u32(month) - 1 <= 10 ? civ3::direct<date_month_days>(c, month - 1) : 0;
	civ3::local_view<int32_t>(month_slot_storage) = days;
	const int32_t v = days_of(year, days, day);
	const int32_t r = i32(u32(haab_day_offset(c).get()) + u32(v) + u32(haab_month_offset(c).get()) * 20 +
	                      u32(haab_start)) %
	                  haab_year;
	const int32_t m = clamp(r / 20 + 1, 1, 19);
	civ3::crt::format(c, date_haab_text(c).ptr(), ::source_literals::str_date_number_name.ptr(),
		static_cast<int32_t>(u32(r % 20)),
		civ3::crt::string_arg(c, haab_months(c)[u32(m)].get()));
	return date_haab_text(c).ptr();
}

// The tzolkin date: its number of 13 and its day's name of 20, into its text.
civ3::gaddr<char> civ3::game::date_tzolkin(rc::Cpu& c, int32_t day, int32_t month, int32_t year) {
	int32_t month_slot_storage = month;
	const int32_t days = u32(month) - 1 <= 10 ? civ3::direct<date_month_days>(c, month - 1) : 0;
	civ3::local_view<int32_t>(month_slot_storage) = days;
	const int32_t v = days_of(year, days, day);
	const int32_t d = i32(u32(v) + u32(long_count_start));
	const int32_t number = i32(u32(tzolkin_number_offset(c).get()) + u32(d) - 1) % tzolkin_numbers + 1;
	const int32_t name = clamp(i32(u32(tzolkin_day_offset(c).get()) + u32(d) - 1) % tzolkin_days + 1, 1, 20);
	civ3::crt::format(c, date_tzolkin_text(c).ptr(), ::source_literals::str_date_number_name.ptr(),
		static_cast<int32_t>(u32(number)),
		civ3::crt::string_arg(c, tzolkin_day_names(c)[u32(name)].get()));
	return date_tzolkin_text(c).ptr();
}

// The date's text (format(out, date)), appended to `out`: its year (none as
// 1) and era as text parameters, then by its unit the years', the months'
// (with the month's name) or the weeks' (the week) text into the date's own
// text. With the Mayan calendar (its FDT 1 to 4) a date of years or
// months is its long count instead, made with the tzolkin and haab dates
// (which the original makes for any FDT but none, and keeps the last).
uint32_t civ3::game::date_format(rc::Cpu& c, const civ3::gaddr<char> out, const civ3::Date d) {
	const auto year_or_1 = [&] { return d.year() == 0 ? 1 : d.year().get(); };
	const int32_t year = year_or_1();
	civ3::direct<civ3::engine::text_param_int>(c, 0, static_cast<int32_t>(year < 0 ? 0u - u32(year) : u32(year)));
	civ3::direct<civ3::engine::text_param_string>(c, 0, label(c, label_bc + (year_or_1() >= 0 ? 4 : 0)),
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t calendar = date_calendar(c).get();
	const bool mayan = calendar != 0;
	// A date of no unit appends it empty (docs/re/departures.md, "A Mayan date of no unit").
	char mayan_text[0x100] = {};
	const auto copy_text = [&](const civ3::Text<0x108>& from) {
		const size_t length = from.get().copy(mayan_text, sizeof mayan_text - 1);
		mayan_text[length] = 0;
	};
	const auto mayan_date = [&](int32_t month) {
		const int32_t days = civ3::direct<date_month_days>(c, month);
		long_count(c, year_or_1(), days);
		copy_text(date_long_count_text(c));
		const gaddr<char> tzolkin = civ3::direct<date_tzolkin>(c, 0, month, year);
		const gaddr<char> haab = civ3::direct<date_haab>(c, 0, month, year);
		civ3::crt::format(c, date_mayan_text(c).ptr(), ::civ3::source_literals::str_two_texts.ptr(), civ3::crt::string_arg(c, haab), civ3::crt::string_arg(c, tzolkin));
		copy_text(date_mayan_text(c));
	};
	uint32_t text = 0;
	switch (int32_t{d.unit()}) {
	case Date::years:
		if (mayan) mayan_date(0);
		text = label_years;
		break;
	case Date::months:
		if (mayan) mayan_date(d.month() + 1);
		civ3::direct<civ3::engine::text_param_string>(c, 1, label(c, label_month + 4 * u32(d.month())),
			static_cast<int32_t>(none), static_cast<int32_t>(none));
		text = label_months;
		break;
	case Date::weeks:
		civ3::direct<civ3::engine::text_param_int>(c, 1, d.week() + 1);
		text = label_weeks;
		break;
	default: break;
	}
	if (text) civ3::direct<civ3::engine::process_text_snippet>(c, label(c, text), d.text().ptr());
	const bool from_mayan = mayan && d.unit() != Date::weeks && calendar >= 1 && calendar <= 4;
	if (from_mayan) civ3::Bytes(c, out).strcat(mayan_text);
	else civ3::Bytes(c, out).strcat(civ3::bytes_of(d.text()));
	// The original's string copy leaves eax 0.
	return 0;
}
CIV3_ADAPTER(date_format, civ3::game::date_format);

namespace civ3::date {

// A date at the time scale's start: "DATE" and its block (0x1c to 0x6f), no
// text, the start's unit, month and week (from 0) and year. The original
// leaves eax the year.
uint32_t construct(rc::Cpu& c, Date d) {
	const civ3::biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	d.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_date.get()), true);
	d.io().set_block(c, d, date_block);
	d.text().bytes()[0] = 0;
	d.unit() = setup.base_time_unit().get();
	d.month() = setup.start_month().get() - 1;
	d.week() = setup.start_week().get() - 1;
	d.unknown_6c() = 1;
	d.year() = setup.start_year().get();
	return u32(d.year());
}

// The time units that `turn` turns come to on the time scale, a unit a turn
// past its parts; `this` is unread. The units per turn immediately follow
// the turn counts in the setup (0x009c4114 and 0x009c4130).
int32_t units_at_turn(rc::Cpu& c, Date, uint32_t turn) {
	const civ3::biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	uint32_t units = 0;
	for (uint32_t k = 0; k < parts; ++k) {
		const uint32_t n = u32(setup.turns_per_timescale_part()[k].get());
		if (turn < n) return i32(u32(setup.time_units_per_turn()[k].get()) * turn + units);
		units += u32(setup.time_units_per_turn()[k].get()) * n;
		turn -= n;
	}
	return i32(units + turn);
}

// The date at `turn` of a scale of weeks (0x005df080): the time scale's
// weeks then, from the start's week, as weeks (from 0) of years of 52 from
// the start's year. Returns the week, from 1.
uint32_t set_turn_weeks(rc::Cpu& c, Date d, uint32_t turn) {
	const civ3::biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const int32_t weeks = i32(u32(units_at_turn(c, d, turn)) + u32(setup.start_week().get()) - 1);
	d.year() = i32(u32(setup.start_year().get()) + u32(weeks / 52));
	d.week() = weeks % 52;
	return u32(weeks % 52 + 1);
}

} // namespace civ3::date

// The text of the game's date into `out` (format_current(out)): a date of
// the frame's, at the start, brought to the game's turn by its unit, then
// formatted and destructed. The date stays at the original's place in the
// frame, which its calls take.
uint32_t civ3::game::date_format_current(rc::Cpu& c, gaddr<char> out) {
	const civ3::biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	constexpr uint32_t depth = 0x7c;
	civ3::storage_t<Date> d_storage{};
	const Date d = civ3::local_view<Date>(d_storage);
	const int32_t turn = civ3::the_game(c).turn();
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, d.as<civ3::DataIO>());
	d.io().vtable() = CIV3_VTABLE(date_vtable);
	d.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_date.get()), true);
	d.io().set_block_at(c, depth, d, civ3::date_block);
	const int32_t month = setup.start_month().get(), year = setup.start_year().get();
	d.unit() = setup.base_time_unit().get();
	d.text().bytes()[0] = 0;
	d.month() = month - 1;
	d.week() = setup.start_week().get() - 1;
	d.year() = year;
	d.unknown_6c() = 1;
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
	civ3::direct_at<civ3::game::date_format>(c, depth, out, d);
	return (civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, d.as<civ3::DataIO>()), 0u);
}

// The game's date appended to temp_str.
uint32_t civ3::game::date_append_text(rc::Cpu& c) { return civ3::direct<date_format_current>(c, civ3::temp_str(c).ptr()); }
CIV3_ADAPTER(date_append_text, civ3::game::date_append_text);

// The DATE record's block (0x1c to 0x6f) set, and its size, write and read;
// and its slot after DataIO's, a read in place that copies a fixed 0x50
// bytes of the record's (the block is 0x54) without its size, and returns
// the record's size with the header.
uint32_t civ3::game::date_record_size(rc::Cpu& c, Date d) {
	d.io().set_block(c, d, civ3::date_block);
	return civ3::direct<civ3::engine::dataio_record_size>(c, d.io());
}

uint32_t civ3::game::date_write(rc::Cpu& c, Date d, gaddr<void> bytes) {
	return write_saved_record(c, d.io(), d, civ3::date_block, civ3::Bytes(c, bytes));
}

uint32_t civ3::game::date_read(rc::Cpu& c, Date d, gaddr<void> bytes) {
	return read_saved_record(c, d.io(), d, civ3::date_block, civ3::Bytes(c, bytes));
}

uint32_t civ3::game::date_copy_record(rc::Cpu& c, Date d, gaddr<const void> record) {
	constexpr uint32_t copied = 0x50;
	const civ3::DataIO io = d.io();
	const civ3::Bytes bytes = Bytes(c, record);
	if (io.size() <= 0 || !io.block_begin().get()) return 0;
	if (io.fourcc() != bytes.at<uint32_t>(0).get()) {
		platform::process::debug_output(c, civ3::host_text(c, ::civ3::source_literals::str_fourcc_mismatch.ptr()));
		civ3::direct<civ3::engine::dataio_fail>(c, io, 0, civ3::DataIO::out_of_sync);
		return 0;
	}
	copy_saved(c, d, date_block, (bytes + DataIO::header).ptr(), copied);
	return bytes.at<uint32_t>(4).get() + civ3::DataIO::header;
}

CIV3_ADAPTER(date_construct, civ3::date::construct);
CIV3_ADAPTER(date_units_at_turn, civ3::date::units_at_turn);
CIV3_ADAPTER(date_set_turn_weeks, civ3::date::set_turn_weeks);
CIV3_ADAPTER(date_month_days, civ3::game::date_month_days);
CIV3_ADAPTER(date_haab, civ3::game::date_haab);
CIV3_ADAPTER(date_tzolkin, civ3::game::date_tzolkin);
CIV3_ADAPTER(date_format_current, civ3::game::date_format_current);
CIV3_ADAPTER(date_record_size, civ3::game::date_record_size);
CIV3_ADAPTER(date_write, civ3::game::date_write);
CIV3_ADAPTER(date_read, civ3::game::date_read);
CIV3_ADAPTER(date_copy_record, civ3::game::date_copy_record);
