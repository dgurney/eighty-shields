// The C runtime's time functions (MSVC 6, multithreaded): the conversion of
// a file's time to a time_t that _findfirst and _findnext give, the time
// zone it goes through (__tzset, from the TZ variable or Windows' time zone)
// and the daylight-saving test, and GOG's clock and time, which only its
// GameSpy code calls, with GOG's _strlwr.
//
// The time zone stays in the runtime's globals in guest memory, where the
// original keeps it, set once per process by the first conversion. Like
// the rest of the runtime's hand-written functions these keep the
// original's frames and registers (civ3::push in
// civ3/include/civ3/override.h): __loctotime_t hands _isindst a struct tm
// on its stack of which it sets only some fields, and _isindst reads two
// it does not set on the days the clocks change, so what earlier calls left
// there decides the result.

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
uint32_t tz_name(const rc::Cpu& c, int i) {
	return rc::rd32(c.mem, civ3::globals::_tzname + 4 * static_cast<uint32_t>(i));
}

} // namespace

// A FILETIME (UTC) as a time_t, through the local time Windows makes of it,
// which __loctotime_t takes back to UTC by the C runtime's time zone. -1
// for a time of 0, one Windows cannot convert or a year outside 1970-2038.
CIV3_CDECL(__timet_from_ft) {
	constexpr uint32_t self = civ3::entries::__timet_from_ft;
	const uint32_t ft = A(0);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t local = c.ebp - 8, st = c.ebp - 0x18;
	c.eax = ft;
	uint32_t r = 0xFFFFFFFFu;
	if (rc::rd32(c.mem, ft) || rc::rd32(c.mem, ft + 4)) {
		c.ecx = local;
		if (civ3::call_import(c, civ3::imports::FileTimeToLocalFileTime, {ft, local}, self + 0x1f)) {
			c.eax = local;
			if (civ3::call_import(c, civ3::imports::FileTimeToSystemTime, {local, st}, self + 0x31)) {
				const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, st + field); };
				c.eax = word(st_year);
				r = civ3::call(c, civ3___loctotime_t,
				               {word(st_year), word(st_month), word(st_day), word(st_hour), word(st_minute),
				                word(st_second), 0xFFFFFFFFu},
				               self + 0x5a);
			}
		}
	}
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// A local date and time as a time_t: the seconds since 1970 by the
// proleptic count of the original (every fourth year a leap year), plus the
// zone's _timezone, plus _dstbias for daylight time (dstflag 1, or -1 with
// _isindst saying so where the zone has daylight time). -1 for a year
// outside 1970-2038; nothing else is checked, and a time past 2038-01-19
// wraps. The year's argument slot ends up holding the standard-time result.
CIV3_CDECL(__loctotime_t) {
	constexpr uint32_t self = civ3::entries::__loctotime_t;
	const uint32_t yr = A(0), month = A(1), day = A(2), hour = A(3), minute = A(4), second = A(5),
	               dstflag = A(6);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x24;
	const uint32_t tb = c.ebp - 0x24, result_slot = c.ebp + 8;
	civ3::push(c, c.ebx);
	c.ebx = yr - 1900;
	if (s32(c.ebx) < 70 || s32(c.ebx) > 138) {
		c.ebx = civ3::pop(c);
		c.esp = c.ebp;
		c.ebp = civ3::pop(c);
		return 0xFFFFFFFFu;
	}
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = month;
	c.esi = days(c, month - 1) + day;
	if (!(c.ebx & 3) && s32(month) > 2) ++c.esi;
	civ3::call(c, civ3___tzset, {}, self + 0x44);

	// Only these fields of the tm are set: _isindst also reads tm_min and
	// tm_sec, which keep what the stack held.
	const uint32_t yday = c.esi, year = c.ebx;
	rc::wr32(c.mem, tb + tm_yday, yday);
	rc::wr32(c.mem, tb + tm_year, year);
	rc::wr32(c.mem, tb + tm_hour, hour);
	rc::wr32(c.mem, tb + tm_mon, month - 1);
	const uint32_t elapsed_days = year * 365 + yday + static_cast<uint32_t>(s32(year - 1) >> 2);
	c.eax = hour;
	c.edx = second;
	c.ecx = ((elapsed_days * 24 + hour) * 60 + minute) * 60 + rc::rd32(c.mem, civ3::globals::_timezone);
	c.ecx += second + minus_epoch_seconds;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	rc::wr32(c.mem, result_slot, c.ecx);

	if (dstflag == 1) {
		c.ecx += rc::rd32(c.mem, civ3::globals::_dstbias);
	} else if (dstflag == 0xFFFFFFFFu && rc::rd32(c.mem, civ3::globals::_daylight)) {
		c.eax = tb;
		const uint32_t dst = civ3::call(c, civ3__isindst, {tb}, self + 0xaa);
		civ3::pop_ecx(c);
		c.ecx = rc::rd32(c.mem, result_slot);
		if (dst) c.ecx += rc::rd32(c.mem, civ3::globals::_dstbias);
	}
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.ecx;
}

// Sets the time zone up on the first call only, under the time lock.
// Returns eax as it finds it then, else what _unlock leaves.
CIV3_CDECL(__tzset) {
	constexpr uint32_t self = civ3::entries::__tzset;
	if (rc::rd32(c.mem, civ3::globals::tz_first_time)) return c.eax;
	civ3::call(c, civ3__lock, {time_lock}, self + 0x10);
	civ3::pop_ecx(c);
	if (!rc::rd32(c.mem, civ3::globals::tz_first_time)) {
		civ3::call(c, civ3__tzset_lk, {}, self + 0x1f);
		rc::wr32(c.mem, civ3::globals::tz_first_time, rc::rd32(c.mem, civ3::globals::tz_first_time) + 1);
	}
	const uint32_t r = civ3::call(c, civ3__unlock, {time_lock}, self + 0x2c);
	civ3::pop_ecx(c);
	return r;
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
CIV3_CDECL(_tzset_lk) {
	constexpr uint32_t self = civ3::entries::_tzset_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t used_default = c.ebp - 4, negative = c.ebp - 8;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	civ3::push(c, env_lock);
	c.edi = civ3::pop(c);
	c.ebx = 0;
	// The lock's argument stays on the stack as the slot of the calls that
	// follow.
	civ3::push(c, c.edi);
	rc::wr32(c.mem, negative, 0);
	civ3::call(c, civ3__lock, {}, self + 0x16);
	rc::wr32(c.mem, civ3::globals::dstend + tr_year, 0xFFFFFFFFu);
	rc::wr32(c.mem, civ3::globals::dststart + tr_year, 0xFFFFFFFFu);
	rc::wr32(c.mem, civ3::globals::tzapiused, 0);
	rc::wr32(c.mem, c.esp, civ3::globals::str_TZ);
	c.esi = civ3::call(c, civ3__getenv_lk, {}, self + 0x36);
	c.ecx = civ3::pop(c);

	const auto finish = [&] {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		c.esp = c.ebp;
		c.ebp = civ3::pop(c);
		return c.eax;
	};
	const auto unlock_and_finish = [&] {
		c.eax = civ3::call(c, civ3__unlock, {c.edi}, self + 0x281);
		civ3::pop_ecx(c);
		return finish();
	};

	if (!c.esi) {
		civ3::push(c, c.edi);
		civ3::call(c, civ3__unlock, {}, self + 0x47);
		rc::wr32(c.mem, c.esp, civ3::globals::tzinfo);
		// GetTimeZoneInformation pops the slot.
		c.esp += 4;
		c.eax = civ3::call_import(c, civ3::imports::GetTimeZoneInformation, {civ3::globals::tzinfo}, self + 0x54);
		if (c.eax == time_zone_id_invalid) return finish();
		c.eax = rc::rd32(c.mem, tzinfo(tz_bias)) * 60;
		c.ecx = rc::rd32(c.mem, tzinfo(tz_standard_bias));
		civ3::push(c, 1);
		c.edx = civ3::pop(c);
		rc::wr32(c.mem, civ3::globals::_timezone, c.eax);
		rc::wr32(c.mem, civ3::globals::tzapiused, c.edx);
		if (rc::rd16(c.mem, tzinfo(tz_standard_date + st_month))) {
			c.esi = c.ecx * 60;
			c.eax += c.esi;
			rc::wr32(c.mem, civ3::globals::_timezone, c.eax);
		}
		if (rc::rd16(c.mem, tzinfo(tz_daylight_date + st_month)) &&
		    (c.eax = rc::rd32(c.mem, tzinfo(tz_daylight_bias)))) {
			rc::wr32(c.mem, civ3::globals::_daylight, c.edx);
			c.eax = (c.eax - c.ecx) * 60;
			rc::wr32(c.mem, civ3::globals::_dstbias, c.eax);
		} else {
			rc::wr32(c.mem, civ3::globals::_daylight, 0);
			rc::wr32(c.mem, civ3::globals::_dstbias, 0);
		}
		// Each name into its 64-byte buffer: cut at 63 bytes, or empty if
		// the conversion fails or needs the default character.
		c.esi = rc::rd32(c.mem, civ3::imports::WideCharToMultiByte);
		c.edi = wc_flags;
		uint32_t ret = self + 0xe6;
		for (int i = 0; i < 2; ++i) {
			const uint32_t name = tzinfo(i ? tz_daylight_name : tz_standard_name);
			c.eax = used_default;
			const uint32_t ok = civ3::call_indirect(
				c, c.esi,
				{rc::rd32(c.mem, civ3::globals::__lc_codepage), c.edi, name, 0xFFFFFFFFu, tz_name(c, i), 0x3F, c.ebx,
			     used_default},
				ret);
			c.eax = tz_name(c, i);
			rc::wr8(c.mem, ok && !rc::rd32(c.mem, used_default) ? c.eax + 0x3F : c.eax, 0);
			ret = self + 0x11f;
		}
		return finish();
	}

	if (!rc::rd8(c.mem, c.esi)) return unlock_and_finish();
	c.eax = rc::rd32(c.mem, civ3::globals::lastTZ);
	if (c.eax) {
		const uint32_t differ = civ3::call(c, civ3_strcmp, {c.esi, c.eax}, self + 0x157);
		civ3::pop_ecx(c);
		if (!differ) return unlock_and_finish();
	}
	// free, strlen and malloc leave their arguments on the stack until the
	// add esp after them.
	const uint32_t esp = c.esp;
	civ3::push(c, rc::rd32(c.mem, civ3::globals::lastTZ));
	civ3::call(c, civ3_free, {}, self + 0x16c);
	civ3::push(c, c.esi);
	c.eax = civ3::call(c, civ3_strlen, {}, self + 0x172) + 1;
	civ3::push(c, c.eax);
	c.eax = civ3::call(c, civ3_malloc, {}, self + 0x179);
	c.esp = esp;
	rc::wr32(c.mem, civ3::globals::lastTZ, c.eax);
	if (!c.eax) return unlock_and_finish();
	civ3::push(c, c.esi);
	civ3::push(c, c.eax);
	civ3::call(c, civ3_strcpy, {}, self + 0x190);
	civ3::push(c, c.edi);
	civ3::call(c, civ3__unlock, {}, self + 0x196);
	civ3::call(c, civ3_strncpy, {tz_name(c, 0), c.esi, 3}, self + 0x1a4);
	c.esp = esp;
	c.eax = tz_name(c, 0);
	c.esi += 3;
	rc::wr8(c.mem, c.eax + 3, 0);
	if (rc::rd8(c.mem, c.esi) == '-') {
		rc::wr32(c.mem, negative, 1);
		++c.esi;
	}

	// The hours, then minutes and seconds after colons. The original
	// compares signed bytes, which gives the same as unsigned for digits.
	const auto is_digit = [&](uint8_t b) { return b >= '0' && b <= '9'; };
	c.eax = civ3::call(c, civ3_atol, {c.esi}, self + 0x1c6);
	civ3::pop_ecx(c);
	c.ebx = (c.ebx & 0xFFFFFF00u) | '0';
	c.ecx = c.eax * 3600;
	rc::wr32(c.mem, civ3::globals::_timezone, c.ecx);
	for (uint8_t b; (b = rc::rd8(c.mem, c.esi)) == '+' || is_digit(b);) ++c.esi;
	uint32_t ret = self + 0x1f4;
	for (int part = 0; part < 2 && rc::rd8(c.mem, c.esi) == ':'; ++part) {
		++c.esi;
		c.eax = civ3::call(c, civ3_atol, {c.esi}, ret);
		civ3::pop_ecx(c);
		if (!part) c.eax *= 60;
		c.ecx = rc::rd32(c.mem, civ3::globals::_timezone) + c.eax;
		rc::wr32(c.mem, civ3::globals::_timezone, c.ecx);
		while (is_digit(rc::rd8(c.mem, c.esi))) ++c.esi;
		ret = self + 0x21f;
	}
	if (rc::rd32(c.mem, negative)) {
		c.ecx = 0 - c.ecx;
		rc::wr32(c.mem, civ3::globals::_timezone, c.ecx);
	}

	// Any character after the offset turns daylight time on: _daylight is
	// that character, sign-extended.
	c.eax = static_cast<uint32_t>(static_cast<int8_t>(rc::rd8(c.mem, c.esi)));
	rc::wr32(c.mem, civ3::globals::_daylight, c.eax);
	if (c.eax) {
		civ3::call(c, civ3_strncpy, {tz_name(c, 1), c.esi, 3}, self + 0x263);
		c.eax = tz_name(c, 1);
		rc::wr8(c.mem, c.eax + 3, 0);
	} else {
		c.eax = tz_name(c, 1);
		rc::wr8(c.mem, c.eax, 0);
	}
	return finish();
}

// Whether the local time in `tb` is daylight time, under the time lock.
CIV3_CDECL(_isindst) {
	constexpr uint32_t self = civ3::entries::_isindst;
	const uint32_t tb = A(0);
	civ3::push(c, c.esi);
	// The lock's argument stays on the stack until the end.
	civ3::push(c, time_lock);
	civ3::call(c, civ3__lock, {}, self + 0x8);
	civ3::push(c, tb);
	const uint32_t dst = civ3::call(c, civ3__isindst_lk, {}, self + 0x11);
	civ3::push(c, time_lock);
	c.esi = dst;
	civ3::call(c, civ3__unlock, {}, self + 0x1a);
	c.esp += 0xC;
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	return c.eax;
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
	constexpr uint32_t self = civ3::entries::_isindst_lk;
	const uint32_t tb = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = 0;
	const auto finish = [&](uint32_t r) {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		return r;
	};
	if (!rc::rd32(c.mem, civ3::globals::_daylight)) return finish(0);
	c.esi = tb;
	civ3::push(c, 1);
	c.ebx = civ3::pop(c);
	c.eax = rc::rd32(c.mem, c.esi + tm_year);
	if (c.eax != rc::rd32(c.mem, civ3::globals::dststart + tr_year) ||
	    c.eax != rc::rd32(c.mem, civ3::globals::dstend + tr_year)) {
		if (rc::rd32(c.mem, civ3::globals::tzapiused)) {
			// A SYSTEMTIME's date with a year of 0 is a rule: wDay is the
			// week of the month (5 the last) and wDayOfWeek the day.
			const auto convert = [&](uint32_t trantype, uint32_t date, uint32_t year, uint32_t ret) {
				const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, date + field); };
				const uint32_t month = word(st_month);
				if (!rc::rd16(c.mem, date + st_year))
					civ3::call(c, civ3_cvtdate,
					           {trantype, use_rule, year, month, word(st_day), word(st_day_of_week), 0, word(st_hour),
					            word(st_minute), word(st_second), word(st_milliseconds)},
					           ret);
				else
					civ3::call(c, civ3_cvtdate,
					           {trantype, use_day, year, month, 0, 0, word(st_day), word(st_hour), word(st_minute),
					            word(st_second), word(st_milliseconds)},
					           ret);
			};
			convert(start_of_dst, tzinfo(tz_daylight_date), c.eax, self + 0x9e);
			convert(end_of_dst, tzinfo(tz_standard_date), rc::rd32(c.mem, c.esi + tm_year), self + 0xed);
		} else {
			// Both calls' arguments stay on the stack until the end.
			const auto push_args = [&](std::initializer_list<uint32_t> args) {
				for (auto it = args.end(); it != args.begin();) civ3::push(c, *--it);
			};
			push_args({start_of_dst, use_rule, c.eax, 4, 1, 0, 0, 2, 0, 0, 0});
			civ3::call(c, civ3_cvtdate, {}, self + 0x11c);
			push_args({end_of_dst, use_rule, rc::rd32(c.mem, c.esi + tm_year), 10, 5, 0, 0, 2, 0, 0, 0});
			civ3::call(c, civ3_cvtdate, {}, self + 0x131);
			c.esp += 0x58;
		}
	}

	c.edx = rc::rd32(c.mem, civ3::globals::dststart + tr_yday);
	c.eax = rc::rd32(c.mem, civ3::globals::dstend + tr_yday);
	c.ecx = rc::rd32(c.mem, c.esi + tm_yday);
	const int32_t start = s32(c.edx), end = s32(c.eax), yday = s32(c.ecx);
	if (start < end) {
		if (yday < start || yday > end) return finish(0);
		if (yday > start && yday < end) return finish(c.ebx);
	} else {
		if (yday < end || yday > start) return finish(c.ebx);
		if (yday > end && yday < start) return finish(0);
	}
	const uint32_t ms = ((rc::rd32(c.mem, c.esi + tm_hour) * 60 + rc::rd32(c.mem, c.esi + tm_min)) * 60 +
	                     rc::rd32(c.mem, c.esi + tm_sec)) *
	                    1000;
	if (yday == start) c.ecx = s32(ms) >= s32(rc::rd32(c.mem, civ3::globals::dststart + tr_ms));
	else c.ecx = s32(ms) < s32(rc::rd32(c.mem, civ3::globals::dstend + tr_ms));
	return finish(c.ecx);
}

// Sets the start (trantype 1) or the end (any other) of daylight time in
// `year` (a tm_year): its day of the year from 0 and the milliseconds into
// it. A rule gives the dayofweek of the week'th week of the month, the last
// one for week 5; a day gives the date of the month. The end is converted
// to standard time by _dstbias, moving to the day before or after where
// that crosses midnight. Steam's original has MSVC 6's bug: the first
// such day of a month that starts on that day of the week is taken a week
// late (wday < dayofweek where it means <=); GOG's has the fix. The year's
// argument slot holds year & 3 after a rule.
CIV3_CDECL(cvtdate) {
	const uint32_t trantype = A(0), datetype = A(1), year = A(2), month = A(3), week = A(4), dayofweek = A(5),
	               date = A(6), hour = A(7), minute = A(8), second = A(9), msec = A(10);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ebx);
	c.ebx = year;
	civ3::push(c, c.esi);
	if (datetype == use_rule) {
		c.eax = month;
		const uint32_t leap_slot = c.ebp + 0x10; // the year's
		rc::wr32(c.mem, leap_slot, year & 3);
		c.esi = month << 2;
		const uint32_t first = year_days(c, year, month - 1) + 1;
		c.ecx = first;
		c.edx = year * 365;
		civ3::push(c, c.edi);
		// The weekday of the month's first day: 1970-01-01 (day 25567
		// from 1900) was a Thursday.
		civ3::push(c, 7);
		civ3::pop(c);
		const int32_t elapsed = s32(c.edx + first + static_cast<uint32_t>(s32(year - 1) >> 2) - 25563);
		c.edx = static_cast<uint32_t>(elapsed % 7);
		c.eax = week;
		civ3::pop(c);
		bool before;
		if constexpr (civ3::release_is_gog) before = s32(c.edx) <= s32(dayofweek);
		else before = s32(c.edx) < s32(dayofweek);
		c.eax = week * 7 - c.edx + dayofweek;
		c.ecx += before ? c.eax - 7 : c.eax;
		if (week == 5) {
			c.esi = rc::rd32(c.mem, leap_slot) ? days(c, month) : lpdays(c, month);
			if (s32(c.ecx) > s32(c.esi)) c.ecx -= 7;
		}
	} else {
		c.eax = month;
		c.ecx = year_days(c, year, month - 1) + date;
	}
	if (trantype == start_of_dst) {
		c.eax = ((hour * 60 + minute) * 60 + second) * 1000 + msec;
		rc::wr32(c.mem, civ3::globals::dststart + tr_yday, c.ecx);
		rc::wr32(c.mem, civ3::globals::dststart + tr_year, c.ebx);
		rc::wr32(c.mem, civ3::globals::dststart + tr_ms, c.eax);
	} else {
		rc::wr32(c.mem, civ3::globals::dstend + tr_yday, c.ecx);
		c.eax = ((hour * 60 + minute) * 60 + rc::rd32(c.mem, civ3::globals::_dstbias) + second) * 1000 + msec;
		rc::wr32(c.mem, civ3::globals::dstend + tr_ms, c.eax);
		if (s32(c.eax) < 0) {
			c.eax += ms_per_day;
			--c.ecx;
			rc::wr32(c.mem, civ3::globals::dstend + tr_ms, c.eax);
			rc::wr32(c.mem, civ3::globals::dstend + tr_yday, c.ecx);
		} else {
			c.edx = ms_per_day;
			if (s32(c.eax) >= s32(c.edx)) {
				c.eax -= c.edx;
				++c.ecx;
				rc::wr32(c.mem, civ3::globals::dstend + tr_ms, c.eax);
				rc::wr32(c.mem, civ3::globals::dstend + tr_yday, c.ecx);
			}
		}
		rc::wr32(c.mem, civ3::globals::dstend + tr_year, c.ebx);
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The value of the environment variable `option` (only "TZ" is asked
// for), or null: the first "name=value" of environ whose name is as long
// and the same but for case by the locale's comparison (_mbsnbicoll).
// Without environ, the wide environment is converted first, if there is
// one; before the environment is set up there is nothing.
CIV3_CDECL(_getenv_lk) {
	constexpr uint32_t self = civ3::entries::_getenv_lk;
	const uint32_t option = A(0);
	const bool initialized = rc::rd32(c.mem, civ3::globals::__env_initialized);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::globals::_environ);
	civ3::push(c, c.edi);
	const auto finish = [&](uint32_t r) {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		return r;
	};
	if (!initialized) return finish(0);
	if (!c.esi) {
		if (!rc::rd32(c.mem, civ3::globals::_wenviron)) return finish(0);
		if (civ3::call(c, civ3___wtomb_environ, {}, self + 0x23)) return finish(0);
		c.esi = rc::rd32(c.mem, civ3::globals::_environ);
		if (!c.esi) return finish(0);
	}
	c.ebx = option;
	if (!c.ebx) return finish(0);
	c.edi = civ3::call(c, civ3_strlen, {c.ebx}, self + 0x3f);
	civ3::pop_ecx(c);
	for (; (c.eax = rc::rd32(c.mem, c.esi)); c.esi += 4) {
		const uint32_t length = civ3::call(c, civ3_strlen, {c.eax}, self + 0x4e);
		civ3::pop_ecx(c);
		c.eax = length;
		if (length <= c.edi) continue;
		c.eax = rc::rd32(c.mem, c.esi);
		if (rc::rd8(c.mem, c.eax + c.edi) != '=') continue;
		if (!civ3::call(c, civ3__mbsnbicoll, {c.eax, c.ebx, c.edi}, self + 0x63))
			return finish(rc::rd32(c.mem, c.esi) + c.edi + 1);
	}
	return finish(0);
}

#ifdef CIV3_RELEASE_GOG

// The milliseconds since the program started (__inittime), from the system
// time as a 64-bit count of 100 ns, its high dword multiplied out by
// _allmul as the original does; the low dword of the quotient.
CIV3_CDECL(clock) {
	constexpr uint32_t self = civ3::entries::clock;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t now = c.ebp - 8; // a FILETIME, low dword first
	c.eax = now;
	civ3::push(c, c.edi);
	civ3::call_import(c, civ3::imports::GetSystemTimeAsFileTime, {now}, self + 0x10);
	civ3::call(c, civ3__allmul, {rc::rd32(c.mem, now + 4), 0, 0, 1}, self + 0x1e);
	const uint64_t start =
		rc::rd32(c.mem, civ3::globals::_start_time) | uint64_t{rc::rd32(c.mem, civ3::globals::_start_time + 4)} << 32;
	c.ecx = rc::rd32(c.mem, now);
	c.edi = 0;
	const uint64_t ticks = (uint64_t{c.edx} << 32 | c.eax) - start + c.ecx;
	c.eax = static_cast<uint32_t>(ticks);
	c.edx = static_cast<uint32_t>(ticks >> 32);
	const uint32_t r = civ3::call(c, civ3__aulldiv, {c.eax, c.edx, 10000, c.edi}, self + 0x40);
	c.edi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// The time now as a time_t: the local time, taken back to UTC by
// __loctotime_t with Windows' daylight flag (1 in daylight time where the
// zone has a daylight date and bias, 0 otherwise, -1 if Windows does not
// know). The flag is asked again only when the UTC minute changes. Stores
// the result at `timeptr` too, if there is one.
CIV3_CDECL(time) {
	constexpr uint32_t self = civ3::entries::time;
	const uint32_t timeptr = A(0);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xCC;
	const uint32_t local = c.ebp - 0x10, utc = c.ebp - 0x20, info = c.ebp - 0xCC;
	c.eax = local;
	civ3::call_import(c, civ3::imports::GetLocalTime, {local}, self + 0x13);
	c.eax = utc;
	civ3::call_import(c, civ3::imports::GetSystemTime, {utc}, self + 0x1d);
	bool cached = true;
	for (const uint32_t field : {st_minute, st_hour, st_day, st_month, st_year}) {
		const uint16_t w = rc::rd16(c.mem, utc + field);
		c.eax = (c.eax & 0xFFFF0000u) | w;
		if (w != rc::rd16(c.mem, civ3::globals::gmt_cache + field)) {
			cached = false;
			break;
		}
	}
	if (cached) {
		c.eax = rc::rd32(c.mem, civ3::globals::dstflag_cache);
	} else {
		c.eax = info;
		const uint32_t state = civ3::call_import(c, civ3::imports::GetTimeZoneInformation, {info}, self + 0x72);
		if (state == time_zone_id_invalid) {
			c.eax = 0xFFFFFFFFu;
		} else if (state == time_zone_id_daylight && rc::rd16(c.mem, info + tz_daylight_date + st_month) &&
		           rc::rd32(c.mem, info + tz_daylight_bias)) {
			civ3::push(c, 1);
			c.eax = civ3::pop(c);
		} else {
			c.eax = 0;
		}
		civ3::push(c, c.esi);
		civ3::push(c, c.edi);
		for (uint32_t k = 0; k < systemtime_size; k += 4)
			rc::wr32(c.mem, civ3::globals::gmt_cache + k, rc::rd32(c.mem, utc + k));
		c.edi = civ3::pop(c);
		rc::wr32(c.mem, civ3::globals::dstflag_cache, c.eax);
		c.esi = civ3::pop(c);
	}
	const auto word = [&](uint32_t field) -> uint32_t { return rc::rd16(c.mem, local + field); };
	const uint32_t dstflag = c.eax;
	c.eax = word(st_year);
	const uint32_t r = civ3::call(c, civ3___loctotime_t,
	                              {word(st_year), word(st_month), word(st_day), word(st_hour), word(st_minute),
	                               word(st_second), dstflag},
	                              self + 0xce);
	c.ecx = timeptr;
	if (c.ecx) rc::wr32(c.mem, c.ecx, r);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// In the C locale (civ3/crt/c_locale.h), which the game never leaves: ASCII
// letters only, and like the original it writes only those. Returns the
// string, with the last byte it looked at in cl and the terminator's address
// in edx.
CIV3_CDECL(_strlwr) {
	const uint32_t s = A(0);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// The buffer the other locales' path would free.
	rc::wr32(c.mem, c.ebp - 8, 0);
	c.eax = s;
	c.edx = s;
	if (rc::rd8(c.mem, s)) {
		do {
			uint8_t b = rc::rd8(c.mem, c.edx);
			if (b >= 'A' && b <= 'Z') {
				b += 0x20;
				rc::wr8(c.mem, c.edx, b);
			}
			c.ecx = (c.ecx & 0xFFFFFF00u) | b;
			++c.edx;
		} while (rc::rd8(c.mem, c.edx));
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return s;
}

#endif
