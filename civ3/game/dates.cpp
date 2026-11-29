// The game's dates as texts (civ3/include/civ3/game/game.h's Date): a date
// reset to the time scale's start, the time units a turn has come to, and a
// date's text, the year with its era and the month or week, or with the
// Mayan calendar the preferences' FDT asks for, its long count and its
// tzolkin and haab dates.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/state.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/game/dates.h"
#include "civ3/raw.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "platform/process.h"
#include "civ3/crt/format.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/game/clamp.h"
#include "civ3/game/state.h"
#include "civ3/text.h"

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(haab_months, haab_months, gaddr<const char>[20], { 0, str_haab_months_1.ptr(), str_haab_months_2.ptr(), str_haab_months_3.ptr(), str_haab_months_4.ptr(), str_haab_months_5.ptr(), str_haab_months_6.ptr(), str_haab_months_7.ptr(), str_haab_months_8.ptr(), str_haab_months_9.ptr(), str_haab_months_10.ptr(), str_haab_months_11.ptr(), str_haab_months_12.ptr(), str_haab_months_13.ptr(), str_haab_months_14.ptr(), str_haab_months_15.ptr(), str_haab_months_16.ptr(), str_haab_months_17.ptr(), str_haab_months_18.ptr(), str_haab_months_19.ptr() });
CIV3_GLOBAL_INIT(tzolkin_days, tzolkin_days, gaddr<const char>[21], { 0, str_tzolkin_days_1.ptr(), str_tzolkin_days_2.ptr(), str_tzolkin_days_3.ptr(), str_tzolkin_days_4.ptr(), str_tzolkin_days_5.ptr(), str_tzolkin_days_6.ptr(), str_tzolkin_days_7.ptr(), str_tzolkin_days_8.ptr(), str_tzolkin_days_9.ptr(), str_tzolkin_days_10.ptr(), str_tzolkin_days_11.ptr(), str_tzolkin_days_12.ptr(), str_tzolkin_days_13.ptr(), str_tzolkin_days_14.ptr(), str_tzolkin_days_15.ptr(), str_tzolkin_days_16.ptr(), str_tzolkin_days_17.ptr(), str_tzolkin_days_18.ptr(), str_tzolkin_days_19.ptr(), str_tzolkin_days_20.ptr() });

} // namespace
} // namespace civ3::image_strings

namespace {
namespace source_literals {

CIV3_STRING(str_date, "DATE");
CIV3_STRING(str_date_long_count, "%d.%d.%d.%d.%d");
CIV3_STRING(str_date_number_name, "%d %s");

} // namespace source_literals
} // namespace

namespace {

using civ3::Date;
CIV3_GLOBAL(date_long_count_text, date_long_count_text, ::civ3::FixedString<0x108>);
CIV3_GLOBAL(date_mayan_text, date_mayan_text, ::civ3::FixedString<0x108>);
CIV3_GLOBAL(date_tzolkin_text, date_tzolkin_text, ::civ3::FixedString<0x108>);
CIV3_GLOBAL(date_haab_text, date_haab_text, ::civ3::FixedString<0x104>);
CIV3_GLOBAL_INIT(tzolkin_day_offset, tzolkin_day_offset, int32_t, 20);
CIV3_GLOBAL_INIT(tzolkin_number_offset, tzolkin_number_offset, int32_t, 4);
CIV3_GLOBAL_INIT(haab_month_offset, haab_month_offset, int32_t, 18);
CIV3_GLOBAL_INIT(haab_day_offset, haab_day_offset, int32_t, 8);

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

// A year's days from the Mayan calendar's start: the year by the year's days
// (365.25), with `days` added, cut by ftol.
int32_t days_of(int32_t year, int32_t days, int32_t day) {
	return civ3::ftol(static_cast<double>(year) * static_cast<double>(days_per_year.get()) +
	                  static_cast<double>(days) + static_cast<double>(day));
}

// The long count of the year (none counting as 1) and of `days` more, into
// the long count's text.
void long_count(int32_t year, int32_t days) {
	const double total =
		static_cast<double>(days) + static_cast<double>(year) * static_cast<double>(days_per_year.get());
	const int32_t d = static_cast<int32_t>(static_cast<uint32_t>(civ3::ftol(total)) + static_cast<uint32_t>(long_count_start));
	const int32_t r1 = d % baktun, r2 = r1 % katun, r3 = r2 % tun;
	civ3::crt::format(date_long_count_text().ptr(), ::source_literals::str_date_long_count.ptr(), static_cast<int32_t>(static_cast<uint32_t>(d / baktun)), static_cast<int32_t>(static_cast<uint32_t>(r1 / katun)), static_cast<int32_t>(static_cast<uint32_t>(r2 / tun)), static_cast<int32_t>(static_cast<uint32_t>(r3 / uinal)), static_cast<int32_t>(static_cast<uint32_t>(r3 % uinal)));
}

} // namespace

// A month's days before it, as the original's switch over the months
// leaves them: none, whatever the month.
int32_t civ3::game::date_month_days(int32_t) {
	return 0;
}

// The haab date of a year's day (`day` plus the year's days before its month
// `month`, none): its day of the month and the month's name, into its text.
// The original keeps the month's days in its argument's slot.
civ3::gaddr<char> civ3::game::date_haab(int32_t day, int32_t month, int32_t year) {
	int32_t month_slot_storage = month;
	const int32_t days = static_cast<uint32_t>(month) - 1 <= 10 ? date_month_days(month - 1) : 0;
	civ3::local_view<int32_t>(month_slot_storage) = days;
	const int32_t v = days_of(year, days, day);
	const int32_t r = static_cast<int32_t>(static_cast<uint32_t>(haab_day_offset().get()) + static_cast<uint32_t>(v) + static_cast<uint32_t>(haab_month_offset().get()) * 20 +
	                      static_cast<uint32_t>(haab_start)) %
	                  haab_year;
	const int32_t m = civ3::clamp_int(r / 20 + 1, 1, 19);
	civ3::crt::format(date_haab_text().ptr(), ::source_literals::str_date_number_name.ptr(), static_cast<int32_t>(static_cast<uint32_t>(r % 20)), civ3::crt::string_arg(civ3::image_strings::haab_months()[m].get()));
	return date_haab_text().ptr();
}

// The tzolkin date: its number of 13 and its day's name of 20, into its text.
civ3::gaddr<char> civ3::game::date_tzolkin(int32_t day, int32_t month, int32_t year) {
	int32_t month_slot_storage = month;
	const int32_t days = static_cast<uint32_t>(month) - 1 <= 10 ? date_month_days(month - 1) : 0;
	civ3::local_view<int32_t>(month_slot_storage) = days;
	const int32_t v = days_of(year, days, day);
	const int32_t d = static_cast<int32_t>(static_cast<uint32_t>(v) + static_cast<uint32_t>(long_count_start));
	const int32_t number = static_cast<int32_t>(static_cast<uint32_t>(tzolkin_number_offset().get()) + static_cast<uint32_t>(d) - 1) % tzolkin_numbers + 1;
	const int32_t name = civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(tzolkin_day_offset().get()) + static_cast<uint32_t>(d) - 1) % tzolkin_days + 1, 1, 20);
	civ3::crt::format(date_tzolkin_text().ptr(), ::source_literals::str_date_number_name.ptr(), static_cast<int32_t>(static_cast<uint32_t>(number)), civ3::crt::string_arg(civ3::image_strings::tzolkin_days()[name].get()));
	return date_tzolkin_text().ptr();
}

// The date's text (format(out, date)), appended to `out`: its year (none as
// 1) and era as text parameters, then by its unit the years', the months'
// (with the month's name) or the weeks' (the week) text into the date's own
// text. With the Mayan calendar (its FDT 1 to 4) a date of years or
// months is its long count instead, made with the tzolkin and haab dates
// (which the original makes for any FDT but none, and keeps the last).
uint32_t civ3::game::date_format(const civ3::gaddr<char> out, const civ3::Date d) {
	const auto year_or_1 = [&] { return d.year() == 0 ? 1 : d.year().get(); };
	const int32_t year = year_or_1();
	civ3::engine::text_param_int(0, static_cast<int32_t>(year < 0 ? 0u - static_cast<uint32_t>(year) : static_cast<uint32_t>(year)));
	civ3::engine::text_param_string(0, civ3::labels::get(label_bc + (year_or_1() >= 0 ? 4 : 0)), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t calendar = civ3::date_calendar().get();
	const bool mayan = calendar != 0;
	// Zero-initialize so a date with no unit appends an empty string rather than unset stack bytes.
	char mayan_text[0x100] = {};
	const auto copy_text = [&](civ3::FixedString<0x108>& from) {
		const size_t length = from.view().copy(mayan_text, sizeof mayan_text - 1);
		mayan_text[length] = 0;
	};
	const auto mayan_date = [&](int32_t month) {
		const int32_t days = date_month_days(month);
		long_count(year_or_1(), days);
		copy_text(date_long_count_text());
		const gaddr<char> tzolkin = date_tzolkin(0, month, year);
		const gaddr<char> haab = date_haab(0, month, year);
		civ3::crt::format(date_mayan_text().ptr(), ::civ3::source_literals::str_two_texts.ptr(), civ3::crt::string_arg(haab), civ3::crt::string_arg(tzolkin));
		copy_text(date_mayan_text());
	};
	uint32_t text = 0;
	switch (int32_t{d.unit()}) {
	case Date::years:
		if (mayan) mayan_date(0);
		text = label_years;
		break;
	case Date::months:
		if (mayan) mayan_date(d.month() + 1);
		civ3::engine::text_param_string(1, civ3::labels::get(label_month + 4 * static_cast<uint32_t>(d.month())), static_cast<int32_t>(none), static_cast<int32_t>(none));
		text = label_months;
		break;
	case Date::weeks:
		civ3::engine::text_param_int(1, d.week() + 1);
		text = label_weeks;
		break;
	default: break;
	}
	if (text) civ3::engine::process_text_snippet(civ3::labels::get(text), d.text().ptr());
	const bool from_mayan = mayan && d.unit() != Date::weeks && calendar >= 1 && calendar <= 4;
	if (from_mayan) civ3::cstr::append(civ3::chars(out), mayan_text);
	else civ3::cstr::append(civ3::chars(out), d.text());
	// The original's string copy leaves eax 0.
	return 0;
}
namespace civ3::date {

// A date at the time scale's start: "DATE" and its block (0x1c to 0x6f), no
// text, the start's unit, month and week (from 0) and year. The original
// leaves eax the year.
uint32_t construct(Date d) {
	const civ3::biq::GameSetup setup = civ3::the_scenario().game_setup();
	d.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_date.get()), true);
	d.io().set_block(d, date_block);
	d.text()[0] = 0;
	d.unit() = setup.base_time_unit().get();
	d.month() = setup.start_month().get() - 1;
	d.week() = setup.start_week().get() - 1;
	d.unknown_6c() = 1;
	d.year() = setup.start_year().get();
	return static_cast<uint32_t>(d.year());
}

// The time units that `turn` turns come to on the time scale, a unit a turn
// past its parts; `this` is unread. The units per turn immediately follow
// the turn counts in the setup (0x009c4114 and 0x009c4130).
int32_t units_at_turn(Date, uint32_t turn) {
	const civ3::biq::GameSetup setup = civ3::the_scenario().game_setup();
	uint32_t units = 0;
	for (uint32_t k = 0; k < parts; ++k) {
		const uint32_t n = static_cast<uint32_t>(setup.turns_per_timescale_part()[k].get());
		if (turn < n) return static_cast<int32_t>(static_cast<uint32_t>(setup.time_units_per_turn()[k].get()) * turn + units);
		units += static_cast<uint32_t>(setup.time_units_per_turn()[k].get()) * n;
		turn -= n;
	}
	return static_cast<int32_t>(units + turn);
}

// The date at `turn` of a scale of weeks (0x005df080): the time scale's
// weeks then, from the start's week, as weeks (from 0) of years of 52 from
// the start's year. Returns the week, from 1.
uint32_t set_turn_weeks(Date d, uint32_t turn) {
	const civ3::biq::GameSetup setup = civ3::the_scenario().game_setup();
	const int32_t weeks = static_cast<int32_t>(static_cast<uint32_t>(units_at_turn(d, turn)) + static_cast<uint32_t>(setup.start_week().get()) - 1);
	d.year() = static_cast<int32_t>(static_cast<uint32_t>(setup.start_year().get()) + static_cast<uint32_t>(weeks / 52));
	d.week() = weeks % 52;
	return static_cast<uint32_t>(weeks % 52 + 1);
}

} // namespace civ3::date

// The text of the game's date into `out` (format_current(out)): a date of
// the frame's, at the start, brought to the game's turn by its unit, then
// formatted and destructed. The date stays at the original's place in the
// frame, which its calls take.
uint32_t civ3::game::date_format_current(gaddr<char> out) {
	const civ3::biq::GameSetup setup = civ3::the_scenario().game_setup();
	civ3::storage_t<Date> d_storage{};
	const Date d = civ3::local_view<Date>(d_storage);
	const int32_t turn = civ3::the_game().turn();
	civ3::engine::dataio_construct(d.as<civ3::DataIO>());
	d.io().vtable() = CIV3_VTABLE(date_vtable);
	d.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_date.get()), true);
	d.io().set_block(d, civ3::date_block);
	const int32_t month = setup.start_month().get(), year = setup.start_year().get();
	d.unit() = setup.base_time_unit().get();
	d.text()[0] = 0;
	d.month() = month - 1;
	d.week() = setup.start_week().get() - 1;
	d.year() = year;
	d.unknown_6c() = 1;
	switch (int32_t{d.unit()}) {
	case Date::years: d.year() = static_cast<int32_t>(static_cast<uint32_t>(civ3::date::units_at_turn(d, static_cast<uint32_t>(turn))) + static_cast<uint32_t>(year)); break;
	case Date::months: {
		const int32_t i = static_cast<int32_t>(static_cast<uint32_t>(civ3::date::units_at_turn(d, static_cast<uint32_t>(turn))) + static_cast<uint32_t>(month) - 1);
		d.month() = i % 12;
		d.year() = static_cast<int32_t>(static_cast<uint32_t>(i / 12) + static_cast<uint32_t>(year));
		break;
	}
	case Date::weeks: civ3::date::set_turn_weeks(d, static_cast<uint32_t>(turn)); break;
	default: break;
	}
	civ3::game::date_format(out, d);
	return (civ3::engine::dataio_destruct(d.as<civ3::DataIO>()), 0u);
}

// The game's date appended to temp_str.
uint32_t civ3::game::date_append_text() { return date_format_current(civ3::temp_str().ptr()); }
// The DATE record's block (0x1c to 0x6f) set, and its size, write and read;
// and its slot after DataIO's, a read in place that copies a fixed 0x50
// bytes of the record's (the block is 0x54) without its size, and returns
// the record's size with the header.
uint32_t civ3::game::date_record_size(Date d) {
	d.io().set_block(d, civ3::date_block);
	return civ3::engine::dataio_record_size(d.io());
}

uint32_t civ3::game::date_write(Date d, gaddr<void> bytes) {
	return write_saved_record(d.io(), d, civ3::date_block, civ3::raw_bytes(bytes));
}

uint32_t civ3::game::date_read(Date d, gaddr<void> bytes) {
	return read_saved_record(d.io(), d, civ3::date_block, civ3::raw_bytes(bytes));
}

uint32_t civ3::game::date_copy_record(Date d, gaddr<const void> record) {
	constexpr uint32_t copied = 0x50;
	const civ3::DataIO io = d.io();
	if (io.size() <= 0 || !io.block_begin().get()) return 0;
	const civ3::RecordHeader header = civ3::load<civ3::RecordHeader>(civ3::raw_bytes(record));
	if (io.fourcc() != header.fourcc) {
		platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_fourcc_mismatch.ptr()));
		civ3::engine::dataio_fail(io, 0, civ3::DataIO::out_of_sync);
		return 0;
	}
	copy_saved(d, date_block, civ3::raw_bytes(record) + DataIO::header, copied);
	return static_cast<uint32_t>(header.size) + civ3::DataIO::header;
}

