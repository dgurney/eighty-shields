// The C runtime's time functions (MSVC 6, multithreaded): the conversion of
// a file's time to a time_t that _findfirst and _findnext give, the time
// zone it goes through (__tzset, from the TZ variable or Windows' time zone)
// and the daylight-saving test, and GOG's clock and time, which only its
// GameSpy code calls, with GOG's _strlwr.
//
// The time zone stays in the runtime's globals in guest memory, where the
// original keeps it, set once per process by the first conversion. These
// leave below the stack only what later code reads of the originals' frames
// (tools/recomp/data/kept.json), and call at the originals' depths, with the
// originals' ebx, esi, edi and ebp, which the callees save in their frames.
// __loctotime_t hands _isindst a struct tm on its stack of which it sets
// only some fields, and _isindst reads two it does not set on the days the
// clocks change, so what earlier calls left there decides the result.

#include "civ3/override.h"
#include "civ3/view.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(atol);
CIV3_HAND_WRITTEN(_mbsnbicoll);
CIV3_HAND_WRITTEN(__wtomb_environ);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(strcmp);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(__loctotime_t);
CIV3_HAND_WRITTEN(__tzset);
CIV3_HAND_WRITTEN(_tzset_lk);
CIV3_HAND_WRITTEN(_isindst);
CIV3_HAND_WRITTEN(_isindst_lk);
CIV3_HAND_WRITTEN(cvtdate);
CIV3_HAND_WRITTEN(_getenv_lk);
#ifdef CIV3_RELEASE_GOG
CIV3_HAND_WRITTEN(_allmul);
CIV3_HAND_WRITTEN(_aulldiv);
#endif

namespace {

int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The locks: _TIME_LOCK guards the time zone, _ENV_LOCK the environment.
constexpr uint32_t time_lock = 0xB, env_lock = 0xC;

// SYSTEMTIME's words.
constexpr uint32_t st_year = 0, st_month = 2, st_day_of_week = 4, st_day = 6, st_hour = 8, st_minute = 0xA,
                   st_second = 0xC, st_milliseconds = 0xE, systemtime_size = 0x10;
// TIME_ZONE_INFORMATION: the biases in minutes (UTC = local + bias), the
// names (32 wide characters each) and the dates of the changes.
constexpr uint32_t tz_bias = 0, tz_standard_name = 4, tz_standard_date = 0x44, tz_standard_bias = 0x54,
                   tz_daylight_name = 0x58, tz_daylight_date = 0x98, tz_daylight_bias = 0xA8;
// GetTimeZoneInformation's results.
constexpr uint32_t time_zone_id_invalid = 0xFFFFFFFFu, time_zone_id_daylight = 2;
// The struct tm fields _isindst reads.
constexpr uint32_t tm_sec = 0, tm_min = 4, tm_hour = 8, tm_mon = 0x10, tm_year = 0x14, tm_yday = 0x1C;
// A transition date of _isindst's cache: the tm_year it is for, its day of
// the year and the milliseconds into that day.
constexpr uint32_t tr_year = 0, tr_yday = 4, tr_ms = 8;
// cvtdate's arguments: which change (the start of daylight time or its
// end) and how its date is given (a day of a week of the month, as
// "the last Sunday", or a day of the month).
constexpr uint32_t start_of_dst = 1, end_of_dst = 0, use_rule = 1, use_day = 0;
// WideCharToMultiByte's flags: WC_COMPOSITECHECK | WC_SEPCHARS.
constexpr uint32_t wc_flags = 0x220;
// The days from 1900-01-01 to 1970-01-01 (365 * 70 + 17) in seconds, as
// the 32-bit addend the original folds it into.
constexpr uint32_t minus_epoch_seconds = 0x7C558180u;
constexpr uint32_t ms_per_day = 86400000;

// The days of the year before each month's last day, so that entry m - 1
// plus the day of month m is the day of the year from 0 (-1 at January's
// start): for leap years and others.
uint32_t lpdays(const rc::Cpu& c, uint32_t i) { return rc::rd32(c.mem, civ3::globals::_lpdays + 4 * i); }
uint32_t days(const rc::Cpu& c, uint32_t i) { return rc::rd32(c.mem, civ3::globals::_days + 4 * i); }

// The year's table: tm_year counts from 1900, so a leap year (up to 2099)
// has the low two bits clear.
uint32_t year_days(const rc::Cpu& c, uint32_t year, uint32_t i) {
	return year & 3 ? days(c, i) : lpdays(c, i);
}

uint32_t tzinfo(uint32_t field) { return civ3::globals::tzinfo + field; }
uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

uint32_t call_import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args) {
	return civ3::call_indirect_at(c, depth, rd(c, slot), args);
}

uint32_t tz_name(const rc::Cpu& c, int i) {
	return rc::rd32(c.mem, civ3::globals::_tzname + 4 * static_cast<uint32_t>(i));
}

} // namespace

// A FILETIME (UTC) as a time_t, through the local time Windows makes of it,
// which __loctotime_t takes back to UTC by the C runtime's time zone. -1
// for a time of 0, one Windows cannot convert or a year outside 1970-2038.
// The FILETIME and SYSTEMTIME stay where the original's frame has them.
CIV3_CDECL(__timet_from_ft) {
	const uint32_t ft = A(0), local = c.esp - 0xc, st = c.esp - 0x1c;
	if (!rd(c, ft) && !rd(c, ft + 4)) return 0xFFFFFFFFu;
	if (!call_import_at(c, 0x1c, civ3::imports::FileTimeToLocalFileTime, {ft, local})) return 0xFFFFFFFFu;
	if (!call_import_at(c, 0x1c, civ3::imports::FileTimeToSystemTime, {local, st})) return 0xFFFFFFFFu;
	const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, st + field); };
	return civ3::call_at(c, 0x1c, civ3___loctotime_t,
	                     {word(st_year), word(st_month), word(st_day), word(st_hour), word(st_minute),
	                      word(st_second), 0xFFFFFFFFu});
}

// A local date and time as a time_t: the seconds since 1970 by the
// proleptic count of the original (every fourth year a leap year), plus the
// zone's _timezone, plus _dstbias for daylight time (dstflag 1, or -1 with
// _isindst saying so where the zone has daylight time). -1 for a year
// outside 1970-2038; nothing else is checked, and a time past 2038-01-19
// wraps. The year's argument slot ends up holding the standard-time result.
CIV3_CDECL(__loctotime_t) {
	const uint32_t yr = A(0), month = A(1), day = A(2), hour = A(3), minute = A(4), second = A(5),
	               dstflag = A(6);
	const uint32_t year = yr - 1900; // tm_year
	if (s32(year) < 70 || s32(year) > 138) return 0xFFFFFFFFu;
	// Later code reads the top byte of what the original saves of edi
	// (Steam's), or where it calls _isindst, of that call's return address,
	// which takes its place.
	civ3::leave(c, -0x34, c.edi);
	uint32_t yday = days(c, month - 1) + day;
	if (!(year & 3) && s32(month) > 2) ++yday;
	// The callees save ebp, the original's frame pointer, and ebx, which
	// holds the year, and for __tzset esi and edi, the day of the year and
	// the month.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), ebx(c, &rc::Cpu::ebx, year);
	{
		const civ3::Holding esi(c, &rc::Cpu::esi, yday), edi(c, &rc::Cpu::edi, month);
		civ3::call_at(c, 0x34, civ3___tzset);
	}

	// The struct tm stays where the original's frame has it, with only these
	// fields set: _isindst also reads tm_min and tm_sec, which keep what the
	// stack held.
	const uint32_t tb = c.esp - 0x28;
	wr(c, tb + tm_yday, yday);
	wr(c, tb + tm_year, year);
	wr(c, tb + tm_hour, hour);
	wr(c, tb + tm_mon, month - 1);
	const uint32_t elapsed_days = year * 365 + yday + static_cast<uint32_t>(s32(year - 1) >> 2);
	const uint32_t standard = ((elapsed_days * 24 + hour) * 60 + minute) * 60 + rd(c, civ3::globals::_timezone) +
	                          second + minus_epoch_seconds;
	wr(c, c.esp + 4, standard);
	if (dstflag == 1) return standard + rd(c, civ3::globals::_dstbias);
	if (dstflag == 0xFFFFFFFFu && rd(c, civ3::globals::_daylight) &&
	    civ3::call_at(c, 0x2c, civ3__isindst, {tb}, civ3::entries::__loctotime_t + 0xaa))
		return standard + rd(c, civ3::globals::_dstbias);
	return standard;
}

// Sets the time zone up on the first call only, under the time lock.
// Returns eax as it finds it then, else what _unlock leaves.
CIV3_CDECL(__tzset) {
	if (rd(c, civ3::globals::tz_first_time)) return c.eax;
	civ3::call(c, civ3__lock, {time_lock});
	// _tzset_lk's local that WideCharToMultiByte may leave unset holds ecx:
	// what the original's `pop ecx` takes off the stack after the lock.
	civ3::pop_ecx(c);
	if (!rd(c, civ3::globals::tz_first_time)) {
		civ3::call(c, civ3__tzset_lk);
		wr(c, civ3::globals::tz_first_time, rd(c, civ3::globals::tz_first_time) + 1);
	}
	return civ3::call(c, civ3__unlock, {time_lock});
}

// The time zone, from the TZ variable if it is set and not empty, else from
// Windows (tzapiused). TZ is "SSS[+|-]hh[:mm[:ss]][DDD]": the standard
// name's three characters, the offset (UTC = local + offset), and a
// daylight name whose presence alone turns daylight time on, with the US
// rules (_isindst) and the _dstbias the runtime already had; the same TZ as
// last time changes nothing. From Windows, _timezone is the bias plus the
// standard bias where the zone has a standard date, and daylight time is on
// where it has a daylight date and a daylight bias, by its dates; the names
// are converted from UTF-16 by the runtime's code page, or empty where they
// cannot be exactly. Either way the cached transition dates are dropped.
// Returns the daylight name's buffer, -1 if Windows does not know the zone,
// or what _unlock leaves where TZ changes nothing.
CIV3_CDECL(_tzset_lk) {
	// Where WideCharToMultiByte says whether it used the default character:
	// a local that the original reserves with `push ecx`, so that it holds
	// ecx where the call does not set it.
	const uint32_t used_default = c.esp - 8;
	wr(c, used_default, c.ecx);
	// The callees save ebp, the original's frame pointer, and ebx, esi and
	// edi, which hold 0, TZ and the lock's number.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), ebx(c, &rc::Cpu::ebx, 0), esi(c, &rc::Cpu::esi, c.esi),
	                    edi(c, &rc::Cpu::edi, env_lock);
	uint32_t& tz = c.esi;
	civ3::call_at(c, 0x18, civ3__lock, {env_lock});
	wr(c, civ3::globals::dstend + tr_year, 0xFFFFFFFFu);
	wr(c, civ3::globals::dststart + tr_year, 0xFFFFFFFFu);
	wr(c, civ3::globals::tzapiused, 0);
	tz = civ3::call_at(c, 0x18, civ3__getenv_lk, {civ3::globals::str_TZ});
	const auto unlock = [&](uint32_t depth) { return civ3::call_at(c, depth, civ3__unlock, {env_lock}); };

	if (!tz) {
		unlock(0x18);
		if (call_import_at(c, 0x18, civ3::imports::GetTimeZoneInformation, {civ3::globals::tzinfo}) ==
		    time_zone_id_invalid)
			return time_zone_id_invalid;
		const uint32_t standard_bias = rd(c, tzinfo(tz_standard_bias));
		uint32_t timezone = rd(c, tzinfo(tz_bias)) * 60;
		wr(c, civ3::globals::_timezone, timezone);
		wr(c, civ3::globals::tzapiused, 1);
		if (rc::rd16(c.mem, tzinfo(tz_standard_date + st_month))) {
			timezone += standard_bias * 60;
			wr(c, civ3::globals::_timezone, timezone);
		}
		const uint32_t daylight_bias = rd(c, tzinfo(tz_daylight_bias));
		if (rc::rd16(c.mem, tzinfo(tz_daylight_date + st_month)) && daylight_bias) {
			wr(c, civ3::globals::_daylight, 1);
			wr(c, civ3::globals::_dstbias, (daylight_bias - standard_bias) * 60);
		} else {
			wr(c, civ3::globals::_daylight, 0);
			wr(c, civ3::globals::_dstbias, 0);
		}
		// Each name into its 64-byte buffer: cut at 63 bytes, or empty if
		// the conversion fails or needs the default character.
		for (int i = 0; i < 2; ++i) {
			const uint32_t name = tzinfo(i ? tz_daylight_name : tz_standard_name);
			const uint32_t ok = call_import_at(
				c, 0x18, civ3::imports::WideCharToMultiByte,
				{rd(c, civ3::globals::__lc_codepage), wc_flags, name, 0xFFFFFFFFu, tz_name(c, i), 0x3F, 0, used_default});
			rc::wr8(c.mem, ok && !rd(c, used_default) ? tz_name(c, i) + 0x3F : tz_name(c, i), 0);
		}
		return tz_name(c, 1);
	}

	if (!rc::rd8(c.mem, tz)) return unlock(0x18);
	if (const uint32_t last = rd(c, civ3::globals::lastTZ); last && !civ3::call_at(c, 0x18, civ3_strcmp, {tz, last}))
		return unlock(0x18);
	// free, strlen and malloc leave their arguments on the stack until the
	// add esp after them.
	civ3::call_at(c, 0x18, civ3_free, {rd(c, civ3::globals::lastTZ)});
	const uint32_t size = civ3::call_at(c, 0x1c, civ3_strlen, {tz}) + 1;
	const uint32_t copy = civ3::call_at(c, 0x20, civ3_malloc, {size});
	wr(c, civ3::globals::lastTZ, copy);
	if (!copy) return unlock(0x18);
	civ3::call_at(c, 0x18, civ3_strcpy, {copy, tz});
	unlock(0x20);
	civ3::call_at(c, 0x24, civ3_strncpy, {tz_name(c, 0), tz, 3});
	rc::wr8(c.mem, tz_name(c, 0) + 3, 0);
	tz += 3;
	const bool negative = rc::rd8(c.mem, tz) == '-';
	if (negative) ++tz;

	// The hours, then minutes and seconds after colons. The original
	// compares signed bytes, which gives the same as unsigned for digits,
	// against '0' in bl, which the callees after the first save.
	const auto is_digit = [&](uint8_t b) { return b >= '0' && b <= '9'; };
	uint32_t timezone = civ3::call_at(c, 0x18, civ3_atol, {tz}) * 3600;
	c.ebx = '0';
	wr(c, civ3::globals::_timezone, timezone);
	for (uint8_t b; (b = rc::rd8(c.mem, tz)) == '+' || is_digit(b);) ++tz;
	for (int part = 0; part < 2 && rc::rd8(c.mem, tz) == ':'; ++part) {
		++tz;
		const uint32_t n = civ3::call_at(c, 0x18, civ3_atol, {tz});
		timezone = rd(c, civ3::globals::_timezone) + (part ? n : n * 60);
		wr(c, civ3::globals::_timezone, timezone);
		while (is_digit(rc::rd8(c.mem, tz))) ++tz;
	}
	if (negative) wr(c, civ3::globals::_timezone, 0 - timezone);

	// Any character after the offset turns daylight time on: _daylight is
	// that character, sign-extended.
	const auto daylight = static_cast<uint32_t>(static_cast<int8_t>(rc::rd8(c.mem, tz)));
	wr(c, civ3::globals::_daylight, daylight);
	if (daylight) {
		civ3::call_at(c, 0x18, civ3_strncpy, {tz_name(c, 1), tz, 3});
		rc::wr8(c.mem, tz_name(c, 1) + 3, 0);
	} else {
		rc::wr8(c.mem, tz_name(c, 1), 0);
	}
	return tz_name(c, 1);
}

// Whether the local time in `tb` is daylight time, under the time lock.
CIV3_CDECL(_isindst) {
	const uint32_t tb = A(0);
	civ3::call_at(c, 4, civ3__lock, {time_lock});
	const uint32_t dst = civ3::call_at(c, 8, civ3__isindst_lk, {tb});
	civ3::call_at(c, 0xc, civ3__unlock, {time_lock});
	return dst;
}

// 1 if the zone has daylight time and the local time in `tb` (tm_year,
// tm_yday, tm_hour, tm_min, tm_sec) is in it, else 0. The year's start and
// end of daylight time come from cvtdate, cached for one year: Windows'
// dates (tzapiused), or the US rules before 2007 for a TZ variable (the
// first Sunday of April and the last Sunday of October, 2:00). Daylight
// time is from the start's day and time up to, not including, the end's;
// where the start's day is not before the end's (the southern hemisphere's
// zones) it is the rest of the year outside the standard-time days between
// them. Both are compared by day of the year first and by the time of day
// only on those days.
CIV3_CDECL(_isindst_lk) {
	const uint32_t tb = A(0);
	if (!rd(c, civ3::globals::_daylight)) return 0;
	// The callees save ebx, esi and edi, which hold 1, tb and 0.
	const civ3::Holding ebx(c, &rc::Cpu::ebx, 1), esi(c, &rc::Cpu::esi, tb), edi(c, &rc::Cpu::edi, 0);
	const uint32_t year = rd(c, tb + tm_year);
	if (year != rd(c, civ3::globals::dststart + tr_year) || year != rd(c, civ3::globals::dstend + tr_year)) {
		if (rd(c, civ3::globals::tzapiused)) {
			// A SYSTEMTIME's date with a year of 0 is a rule: wDay is the
			// week of the month (5 the last) and wDayOfWeek the day.
			const auto convert = [&](uint32_t trantype, uint32_t date) {
				const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, date + field); };
				const uint32_t y = rd(c, tb + tm_year);
				if (!word(st_year))
					civ3::call_at(c, 0xc, civ3_cvtdate,
					              {trantype, use_rule, y, word(st_month), word(st_day), word(st_day_of_week), 0,
					               word(st_hour), word(st_minute), word(st_second), word(st_milliseconds)});
				else
					civ3::call_at(c, 0xc, civ3_cvtdate,
					              {trantype, use_day, y, word(st_month), 0, 0, word(st_day), word(st_hour),
					               word(st_minute), word(st_second), word(st_milliseconds)});
			};
			convert(start_of_dst, tzinfo(tz_daylight_date));
			convert(end_of_dst, tzinfo(tz_standard_date));
		} else {
			// The first call's arguments stay on the stack under the second's.
			civ3::call_at(c, 0xc, civ3_cvtdate, {start_of_dst, use_rule, year, 4, 1, 0, 0, 2, 0, 0, 0});
			civ3::call_at(c, 0x38, civ3_cvtdate,
			              {end_of_dst, use_rule, rd(c, tb + tm_year), 10, 5, 0, 0, 2, 0, 0, 0});
		}
	}

	const int32_t start = s32(rd(c, civ3::globals::dststart + tr_yday)),
	              end = s32(rd(c, civ3::globals::dstend + tr_yday)), yday = s32(rd(c, tb + tm_yday));
	if (start < end) {
		if (yday < start || yday > end) return 0;
		if (yday > start && yday < end) return 1;
	} else {
		if (yday < end || yday > start) return 1;
		if (yday > end && yday < start) return 0;
	}
	const uint32_t ms =
		((rd(c, tb + tm_hour) * 60 + rd(c, tb + tm_min)) * 60 + rd(c, tb + tm_sec)) * 1000;
	if (yday == start) return s32(ms) >= s32(rd(c, civ3::globals::dststart + tr_ms));
	return s32(ms) < s32(rd(c, civ3::globals::dstend + tr_ms));
}

// Sets the start (trantype 1) or the end (any other) of daylight time in
// `year` (a tm_year): its day of the year from 0 and the milliseconds into
// it. A rule gives the dayofweek of the week'th week of the month, the last
// one for week 5; a day gives the date of the month. The end is converted
// to standard time by _dstbias, moving to the day before or after where
// that crosses midnight. Steam's original has MSVC 6's bug: the first
// such day of a month that starts on that day of the week is taken a week
// late (wday < dayofweek where it means <=); GOG's has the fix. The year's
// argument slot holds year & 3 after a rule. Returns the milliseconds.
CIV3_CDECL(cvtdate) {
	const uint32_t trantype = A(0), datetype = A(1), year = A(2), month = A(3), week = A(4), dayofweek = A(5),
	               date = A(6), hour = A(7), minute = A(8), second = A(9), msec = A(10);
	uint32_t yday;
	if (datetype == use_rule) {
		const uint32_t leap = year & 3;
		wr(c, c.esp + 0xc, leap);
		const uint32_t first = year_days(c, year, month - 1) + 1;
		// The weekday of the month's first day: 1970-01-01 (day 25567
		// from 1900) was a Thursday.
		const int32_t wday = s32(year * 365 + first + static_cast<uint32_t>(s32(year - 1) >> 2) - 25563) % 7;
		bool before;
		if constexpr (civ3::release_is_gog) before = wday <= s32(dayofweek);
		else before = wday < s32(dayofweek);
		yday = first + week * 7 - static_cast<uint32_t>(wday) + dayofweek - (before ? 7 : 0);
		if (week == 5) {
			const uint32_t last = leap ? days(c, month) : lpdays(c, month);
			if (s32(yday) > s32(last)) yday -= 7;
		}
	} else {
		yday = year_days(c, year, month - 1) + date;
	}
	if (trantype == start_of_dst) {
		const uint32_t ms = ((hour * 60 + minute) * 60 + second) * 1000 + msec;
		wr(c, civ3::globals::dststart + tr_yday, yday);
		wr(c, civ3::globals::dststart + tr_year, year);
		wr(c, civ3::globals::dststart + tr_ms, ms);
		return ms;
	}
	uint32_t ms = ((hour * 60 + minute) * 60 + rd(c, civ3::globals::_dstbias) + second) * 1000 + msec;
	wr(c, civ3::globals::dstend + tr_yday, yday);
	wr(c, civ3::globals::dstend + tr_ms, ms);
	if (s32(ms) < 0 || s32(ms) >= s32(ms_per_day)) {
		if (s32(ms) < 0) {
			ms += ms_per_day;
			--yday;
		} else {
			ms -= ms_per_day;
			++yday;
		}
		wr(c, civ3::globals::dstend + tr_ms, ms);
		wr(c, civ3::globals::dstend + tr_yday, yday);
	}
	wr(c, civ3::globals::dstend + tr_year, year);
	return ms;
}

// The value of the environment variable `option` (only "TZ" is asked
// for), or null: the first "name=value" of environ whose name is as long
// and the same but for case by the locale's comparison (_mbsnbicoll).
// Without environ, the wide environment is converted first, if there is
// one; before the environment is set up there is nothing.
CIV3_CDECL(_getenv_lk) {
	const uint32_t option = A(0);
	if (!rd(c, civ3::globals::__env_initialized)) return 0;
	// The callees save esi, ebx and edi, which hold the entry of environ,
	// the option and its length.
	const civ3::Holding esi(c, &rc::Cpu::esi, rd(c, civ3::globals::_environ)), ebx(c, &rc::Cpu::ebx, c.ebx),
	                    edi(c, &rc::Cpu::edi, c.edi);
	uint32_t& entry = c.esi;
	if (!entry) {
		if (!rd(c, civ3::globals::_wenviron) || civ3::call_at(c, 0xc, civ3___wtomb_environ)) return 0;
		entry = rd(c, civ3::globals::_environ);
		if (!entry) return 0;
	}
	if (!option) return 0;
	c.ebx = option;
	const uint32_t length = c.edi = civ3::call_at(c, 0xc, civ3_strlen, {option});
	for (uint32_t s; (s = rd(c, entry)); entry += 4) {
		if (civ3::call_at(c, 0xc, civ3_strlen, {s}) <= length) continue;
		if (rc::rd8(c.mem, rd(c, entry) + length) != '=') continue;
		if (!civ3::call_at(c, 0xc, civ3__mbsnbicoll, {rd(c, entry), option, length}))
			return rd(c, entry) + length + 1;
	}
	return 0;
}

#ifdef CIV3_RELEASE_GOG

// The milliseconds since the program started (__inittime), from the system
// time as a 64-bit count of 100 ns, its high dword multiplied out by
// _allmul as the original does; the low dword of the quotient. The FILETIME
// stays where the original's frame has it.
CIV3_CDECL(clock) {
	const uint32_t now = c.esp - 0xc; // low dword first
	call_import_at(c, 0x10, civ3::imports::GetSystemTimeAsFileTime, {now});
	// The callees save ebp, the original's frame pointer, and _aulldiv's
	// edi, which holds 0.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4);
	civ3::call_at(c, 0x10, civ3__allmul, {rd(c, now + 4), 0, 0, 1});
	const uint64_t start = rd(c, civ3::globals::_start_time) | uint64_t{rd(c, civ3::globals::_start_time + 4)} << 32;
	const uint64_t ticks = (uint64_t{c.edx} << 32 | c.eax) - start + rd(c, now);
	const civ3::Holding edi(c, &rc::Cpu::edi, 0);
	return civ3::call_at(c, 0x10, civ3__aulldiv,
	                     {static_cast<uint32_t>(ticks), static_cast<uint32_t>(ticks >> 32), 10000, 0});
}

// The time now as a time_t: the local time, taken back to UTC by
// __loctotime_t with Windows' daylight flag (1 in daylight time where the
// zone has a daylight date and bias, 0 otherwise, -1 if Windows does not
// know). The flag is asked again only when the UTC minute changes. Stores
// the result at `timeptr` too, if there is one. The SYSTEMTIMEs and the
// TIME_ZONE_INFORMATION stay where the original's frame has them.
CIV3_CDECL(time) {
	const uint32_t timeptr = A(0);
	const uint32_t local = c.esp - 0x14, utc = c.esp - 0x24, info = c.esp - 0xd0;
	call_import_at(c, 0xd0, civ3::imports::GetLocalTime, {local});
	call_import_at(c, 0xd0, civ3::imports::GetSystemTime, {utc});
	bool cached = true;
	for (const uint32_t field : {st_minute, st_hour, st_day, st_month, st_year})
		if (rc::rd16(c.mem, utc + field) != rc::rd16(c.mem, civ3::globals::gmt_cache + field)) {
			cached = false;
			break;
		}
	uint32_t dstflag = rd(c, civ3::globals::dstflag_cache);
	if (!cached) {
		const uint32_t state = call_import_at(c, 0xd0, civ3::imports::GetTimeZoneInformation, {info});
		if (state == time_zone_id_invalid)
			dstflag = 0xFFFFFFFFu;
		else
			dstflag = state == time_zone_id_daylight && rc::rd16(c.mem, info + tz_daylight_date + st_month) &&
			          rd(c, info + tz_daylight_bias);
		for (uint32_t k = 0; k < systemtime_size; k += 4) wr(c, civ3::globals::gmt_cache + k, rd(c, utc + k));
		wr(c, civ3::globals::dstflag_cache, dstflag);
	}
	const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, local + field); };
	const uint32_t r = civ3::call_at(c, 0xd0, civ3___loctotime_t,
	                                 {word(st_year), word(st_month), word(st_day), word(st_hour), word(st_minute),
	                                  word(st_second), dstflag});
	if (timeptr) wr(c, timeptr, r);
	return r;
}

// In the C locale (civ3/crt/c_locale.h), which the game never leaves: ASCII
// letters only, and like the original it writes only those. Returns the
// string.
CIV3_CDECL(_strlwr) {
	const uint32_t s = A(0);
	for (uint32_t p = s; const uint8_t b = rc::rd8(c.mem, p); ++p)
		if (b >= 'A' && b <= 'Z') rc::wr8(c.mem, p, b + 0x20);
	return s;
}

#endif
