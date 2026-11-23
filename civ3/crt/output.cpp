// Compatibility formatting for formats the game does not fix: the battle
// log's, read from script.txt, which FighterBattle::text (civ3/game/fight.cpp)
// passes without validating the conversions; the victory status graph's
// labels (civ3/ui/histograph.cpp); the labels' that the network screens
// pass (civ3/ui/mp_waiting.cpp, mp_setup_pickers.cpp); the Direct IP log's
// line, whose player's name and address are its format
// (civ3/net/connect.cpp); and the debug remarks', which pass their callers'
// arguments on as a va_list (civ3/game/game_statics.cpp). Their syntax
// cannot be bounded by the installed files. Native callers with fixed
// formats use the host library (crt/format.h).
//
// The format is MSVC 6's: flags "-+ #0", a width and a precision of digits
// or '*', the sizes h, l, w, I64 (a lone I is written out as text), and the
// conversions c C d i o u x X e E f g G n p s S Z, each parsed by the
// original's table of character classes and states (__lookuptable), so
// that malformed formats come out as they do in the game. Integer digits
// come from std::to_chars, with MSVC's precision and padding, and floating
// point from the host's exact decimal digits, laid out as MSVC 6's
// conversions lay them out (float_text below): %p is eight upper-case hex
// digits, %e has three exponent digits, and so on. The arguments are the
// guest's va_list, a pointer into the guest stack, which the engine walks
// as the original does (a double is two slots).
//
// sprintf writes through a FILE of its own on the stack (_IOWRT | _IOSTRG,
// the count left in _cnt). What the callees pass to each other stays in
// guest memory at the originals' places, and the calls are below it (the
// FILE, _output's buffer of a conversion's text and the count of characters
// written).

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/override.h"

#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(_output);
CIV3_HAND_WRITTEN(_flsbuf);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t sx8(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v))); }
uint32_t sx16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

// FILE's fields, and the string functions' flags: _IOWRT | _IOSTRG.
constexpr uint32_t f_ptr = 0, f_cnt = 4, f_base = 8, f_flag = 0xC, string_flags = 0x42;

// The flags of a conversion.
constexpr uint32_t fl_sign = 0x1, fl_signsp = 0x2, fl_left = 0x4, fl_leadzero = 0x8, fl_long = 0x10, fl_short = 0x20,
                   fl_signed = 0x40, fl_alternate = 0x80, fl_negative = 0x100, fl_forceoctal = 0x200,
                   fl_widechar = 0x800, fl_i64 = 0x8000;

// The parser's states.
enum State : uint32_t { normal, percent, flag, width, dot, precis, size, type };

// A stream reaches this engine through fprintf's work (civ3::crt::print_list,
// the Direct IP log's: civ3/net/connect.cpp). The platform owns its slow
// path (_flsbuf); no CRT helper ABI
// or its dead register results are needed within the native formatter.
void write_character(rc::Cpu& c, uint32_t depth, uint32_t ch, uint32_t stream, uint32_t count) {
	const uint32_t left = rd32(c, stream + f_cnt) - 1;
	wr32(c, stream + f_cnt, left);
	uint32_t result;
	if (s32(left) >= 0) {
		wr8(c, rd32(c, stream + f_ptr), ch);
		wr32(c, stream + f_ptr, rd32(c, stream + f_ptr) + 1);
		result = ch & 0xff;
	} else {
		result = civ3::call_at(c, depth, civ3__flsbuf, {ch, stream});
	}
	wr32(c, count, result == 0xffffffffu ? 0xffffffffu : rd32(c, count) + 1);
}

// The string functions' work: _output through a FILE over the buffer,
// where the original's ebp frame has it, then the terminator, or _flsbuf's
// failure when the count ran out. Returns _output's count.
uint32_t string_output(rc::Cpu& c, uint32_t buffer, uint32_t count, uint32_t format, uint32_t argptr) {
	// The FILE, in the original's ebp frame.
	constexpr uint32_t depth = 0x24;
	const uint32_t file = c.esp - depth;
	wr32(c, file + f_ptr, buffer);
	wr32(c, file + f_base, buffer);
	wr32(c, file + f_cnt, count);
	wr32(c, file + f_flag, string_flags);
	const uint32_t written = civ3::call_at(c, depth, civ3__output, {file, format, argptr});
	const uint32_t left = rd32(c, file + f_cnt) - 1;
	wr32(c, file + f_cnt, left);
	if (s32(left) >= 0) {
		wr8(c, rd32(c, file + f_ptr), 0);
	} else {
		civ3::call_at(c, depth, civ3__flsbuf, {0, file});
	}
	return written;
}

// ---------------------------------------------------------------- floating point
//
// MSVC 6 converts a double through _cfltcvt (0x0064e1da): _fltout2
// (0x00654561) makes its sign, its decimal point's place and a mantissa of
// at most 17 digits, which _fptostr (0x006544ea) rounds to the digits a
// conversion asks for, and _cftoe, _cftof and _cftog (0x0064df28, 0x0064e04b,
// 0x0064e147) lay them out. The layout is written out here; the digits are
// the host's exact ones (printf of 780 digits, more than the 767 a double
// can have), from which the 17 are made as _fltout2's $I10_OUTPUT
// (0x00655a9e) makes them: the first 18 digits, the 18th rounding the 17th
// half up, without the trailing zeros. That is MSVC's own mantissa wherever
// the 96-bit arithmetic it computes the 18 digits in gives the exact ones,
// which it does unless the exact digits from the 18th on lie within about
// 1e-6 of a unit of the 18th of a multiple of 5 in it (a double whose
// expansion ends at a 5 in the 18th place, or runs of zeros or nines after
// it): the game's own format, the histograph's "%5.1f" of a score part
// (0x0072be5c, civ3/ui/histograph.cpp), formats float values times small
// integers, whose digits up to the 7th it rounds, which no such run reaches.
// The other formats here are files', whose doubles are two dwords of other
// arguments or of the stack. What the host's printf would do differently
// is the rounding (MSVC rounds the 17 digits half up again, so 0.25 is 0.3
// at one digit, and prints zeros past them), the three digits of the
// exponent, an unsigned zero (__dtold, 0x006545bd, drops a zero's sign) and
// the infinities' and NaNs' texts, which are mantissas of their own that
// _fptostr rounds like digits ("1.#INF00", and 1.#J at two digits).

struct Decimal {
	char sign;            // '-' or ' '
	int32_t decpt;        // the digits' value is 0.digits times 10 to decpt
	std::string mantissa; // digits, or the text of an infinity or a NaN
};

Decimal fltout(uint64_t bits) {
	const char sign = bits >> 63 ? '-' : ' ';
	const auto exponent = static_cast<uint32_t>(bits >> 52 & 0x7ff);
	const uint64_t fraction = bits & ((uint64_t{1} << 52) - 1);
	if (exponent == 0x7ff) {
		// The extended value __dtold makes: the integer bit, then the
		// fraction, which $I10_OUTPUT tells apart as an infinity, the
		// indefinite (negative, the quiet bit alone), a quiet or a
		// signalling NaN.
		const uint32_t high = 0x80000000u | static_cast<uint32_t>(fraction >> 21);
		const auto low = static_cast<uint32_t>(fraction << 11);
		const char* text;
		if ((high == 0x80000000u && low == 0) || (high & 0x40000000u)) {
			if (sign == ' ' || high != 0xc0000000u) text = high == 0x80000000u && low == 0 ? "1#INF" : "1#QNAN";
			else text = low ? "1#QNAN" : "1#IND";
		} else {
			text = "1#SNAN";
		}
		return {sign, 1, text};
	}
	if (!exponent && !fraction) return {' ', 0, "0"};
	char exact[800];
	std::snprintf(exact, sizeof exact, "%.780e", std::fabs(std::bit_cast<double>(bits))); // raw: a host buffer
	// "d.ddd...e+x": the digits without the point, then the exponent.
	std::string digits(1, exact[0]);
	const char* p = exact + 2;
	for (; *p != 'e'; ++p) digits += *p;
	const int32_t decpt = std::atoi(p + 1) + 1;
	Decimal d{sign, decpt, digits.substr(0, 17)};
	if (digits[17] >= '5') {
		int32_t k = 16;
		for (; k >= 0 && d.mantissa[static_cast<size_t>(k)] == '9'; --k) d.mantissa[static_cast<size_t>(k)] = '0';
		if (k < 0) {
			d.mantissa = "1";
			++d.decpt;
		} else {
			++d.mantissa[static_cast<size_t>(k)];
		}
	}
	while (d.mantissa.size() > 1 && d.mantissa.back() == '0') d.mantissa.pop_back();
	return d;
}

// _fptostr: `digits` characters of the mantissa, '0' past its end, the next
// one rounding them half up, which carries through '9's and can make one
// digit more, a place more before the point.
std::string fptostr(Decimal& d, int32_t digits) {
	std::string out = "0";
	size_t next = 0;
	for (int32_t k = 0; k < digits; ++k) out += next < d.mantissa.size() ? d.mantissa[next++] : '0';
	if (digits >= 0 && next < d.mantissa.size() && d.mantissa[next] > '4') {
		size_t k = out.size() - 1;
		for (; out[k] == '9'; --k) out[k] = '0';
		++out[k];
	}
	if (out[0] == '1') {
		++d.decpt;
		return out;
	}
	return out.substr(1);
}

// _cftoe2 (0x0064df89): the first digit, then the point and `after` digits
// where `ndec` is above 0, and the exponent of three digits.
std::string exponent_form(const Decimal& d, const std::string& digits, int32_t ndec, int32_t after, bool caps) {
	std::string out = d.sign == '-' ? "-" : "";
	out += digits[0];
	if (ndec > 0) out += '.' + digits.substr(1, static_cast<size_t>(after));
	char e[6] = {caps ? 'E' : 'e', '+', '0', '0', '0', 0};
	if (d.mantissa[0] != '0') {
		int32_t x = d.decpt - 1;
		if (x < 0) {
			x = -x;
			e[1] = '-';
		}
		e[2] = static_cast<char>('0' + x / 100);
		e[3] = static_cast<char>('0' + x / 10 % 10);
		e[4] = static_cast<char>('0' + x % 10);
	}
	return out + e;
}

// _cftof2 (0x0064e0a0): the digits with the point after the first `decpt`
// of them, or after a 0 where there are none before it, then the zeros
// between it and the first digit: all of them for %g, at most `ndec` for %f.
std::string fixed_form(const Decimal& d, std::string digits, int32_t ndec, bool g) {
	size_t at = static_cast<size_t>(d.decpt);
	if (d.decpt <= 0) {
		digits.insert(0, 1, '0');
		at = 1;
	}
	if (ndec > 0) {
		digits.insert(at, 1, '.');
		if (d.decpt < 0) {
			const int32_t zeros = g || -d.decpt <= ndec ? -d.decpt : ndec;
			digits.insert(at + 1, static_cast<size_t>(zeros), '0');
		}
	}
	return d.sign == '-' ? '-' + digits : digits;
}

// _cfltcvt's text of the double `bits` for the conversion `ch` ('e', 'f' or
// 'g') of `ndec` digits.
std::string float_text(uint64_t bits, uint8_t ch, int32_t ndec, bool caps) {
	Decimal d = fltout(bits);
	if (ch == 'e') return exponent_form(d, fptostr(d, ndec + 1), ndec, ndec, caps);
	if (ch == 'f') return fixed_form(d, fptostr(d, d.decpt + ndec), ndec, false);
	const int32_t magnitude = d.decpt - 1;
	std::string digits = fptostr(d, ndec);
	if (d.decpt - 1 < -4 || d.decpt - 1 >= ndec) return exponent_form(d, digits, ndec, ndec - 1, caps);
	// Rounded up to a place more: one digit fewer.
	if (magnitude < d.decpt - 1) digits.pop_back();
	return fixed_form(d, digits, ndec, true);
}

// _forcdecpt (0x0064de2a): a point after the first character and the digits
// after it, where the text has none ('#' with no digits after the point).
void force_point(std::string& s) {
	size_t k = 0;
	if (civ3::crt::lower_ascii(static_cast<uint8_t>(s[0])) != 'e')
		do ++k;
		while (k < s.size() && civ3::crt::is_decimal_digit(s[k]));
	s.insert(k, 1, '.');
}

// _cropzeros (0x0064de84): the zeros at the end of the digits after the
// point, and the point where none are left, before any exponent (%g
// without '#').
void crop_zeros(std::string& s) {
	const size_t point = s.find('.');
	if (point == std::string::npos) return;
	size_t stop = point + 1;
	while (stop < s.size() && s[stop] != 'e' && s[stop] != 'E') ++stop;
	size_t last = stop - 1;
	while (s[last] == '0') --last;
	if (last == point) --last;
	s.erase(last + 1, stop - last - 1);
}

} // namespace

// sprintf(buffer, format, ...): no limit (_cnt 0x7FFFFFFF).
CIV3_CDECL(sprintf) { return string_output(c, A(0), 0x7FFFFFFF, A(1), c.esp + 0xC); }

// _vsnprintf's work (0x0064c042), sprintf's with a count, and fprintf's
// (0x0064b0dc), _output's on the stream in its lock: the temporary buffer
// that fprintf gives stdout and stderr (_stbuf) it gives no other stream.
uint32_t civ3::crt::format_list(rc::Cpu& c, uint32_t depth, uint32_t buffer, uint32_t count, uint32_t format,
                                uint32_t argptr) {
	c.esp -= depth;
	const uint32_t written = string_output(c, buffer, count, format, argptr);
	c.esp += depth;
	return written;
}
uint32_t civ3::crt::print_list(rc::Cpu& c, uint32_t depth, uint32_t stream, uint32_t format, uint32_t argptr) {
	lock_stream(c, depth, stream);
	const uint32_t written = civ3::call_at(c, depth, civ3__output, {stream, format, argptr});
	unlock_stream(c, depth, stream);
	return written;
}

// The engine: writes `format` with the arguments of the va_list `argptr`
// to `stream`, and returns the characters written, or -1 once a write has
// failed (which ends it at the next character of the format).
//
// The original's ebp frame holds, from its entry esp down, its saved ebp,
// the conversion's state, the bytes of a wide character, the double and the
// radix of the one at hand and the 512-byte buffer of its text. The buffer,
// the prefix and the count of characters written stay there, where a text
// longer than the buffer (a precision from a file's format) reaches them as
// it reaches the original's, and the calls are below them; the rest are
// locals here.
CIV3_CDECL(_output) {
	constexpr uint32_t depth = 4 + 0x248;
	const uint32_t frame = c.esp - 4;
	const uint32_t buffer = frame - 0x248, buffer_end = frame - 0x49, prefix = frame - 0x16, charsout = frame - 0x14;
	// The original reads the stream, the format's place and the va_list's
	// from their argument slots, which its callees' writes can reach.
	const uint32_t stream_slot = c.esp + 4, format_slot = c.esp + 8, argptr = c.esp + 0xC;
	const auto stream = [&] { return rd32(c, stream_slot); };

	// The format's place.
	uint32_t format = 0;
	const auto int_arg = [&] {
		wr32(c, argptr, rd32(c, argptr) + 4);
		return rd32(c, rd32(c, argptr) - 4);
	};
	const auto write_char = [&](uint8_t ch) { write_character(c, depth, sx8(ch), stream(), charsout); };
	const auto pad = [&](uint8_t ch, uint32_t n) {
		for (; s32(n) > 0; --n) {
			write_character(c, depth, ch, stream(), charsout);
			if (rd32(c, charsout) == 0xffffffffu) break;
		}
	};
	const auto write = [&](uint32_t s, uint32_t n) {
		for (; s32(n) > 0; --n) {
			write_char(rd8(c, s++));
			if (rd32(c, charsout) == 0xffffffffu) break;
		}
	};
	const auto length = [&](uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); };

	// The conversion's state. A conversion that has no text of its own
	// writes the last one's again, which before the first is whatever the
	// original's frame holds there.
	State state = normal;
	uint32_t flags = 0, fldwidth = 0, precision = 0, prefixlen = 0, hexadd = 0, textlen = 0;
	uint32_t text = rd32(c, frame - 8);
	bool capexp = false, no_output = false, bufferiswide = false;

	// The next character of the format, from its slot.
	const auto next_char = [&] {
		format = rd32(c, format_slot);
		const uint8_t ch = rd8(c, format++);
		wr32(c, format_slot, format);
		return ch;
	};
	wr32(c, charsout, 0);
	for (uint8_t ch; (ch = next_char()) && s32(rd32(c, charsout)) >= 0;) {
		// The character's class (by __lookuptable's low nibble, 0 outside
		// ' ' to 'x'), then the next state (the high nibble of the entry for
		// the class and the state).
		const int8_t sch = static_cast<int8_t>(ch);
		const uint32_t cls =
			sch >= ' ' && sch <= 'x' ? rd8(c, civ3::globals::__lookuptable + static_cast<uint32_t>(sch - ' ')) & 0xF : 0;
		state = static_cast<State>(static_cast<uint32_t>(
			static_cast<int32_t>(static_cast<int8_t>(rd8(c, civ3::globals::__lookuptable + state + cls * 8))) >> 4));
		switch (state) {
		case normal:
			goto normal_char;
		case percent:
			precision = 0xFFFFFFFFu;
			capexp = no_output = bufferiswide = false;
			fldwidth = prefixlen = flags = 0;
			continue;
		case flag:
			switch (ch) {
			case ' ': flags |= fl_signsp; break;
			case '#': flags |= fl_alternate; break;
			case '+': flags |= fl_sign; break;
			case '-': flags |= fl_left; break;
			case '0': flags |= fl_leadzero; break;
			}
			continue;
		case width:
			if (ch == '*') {
				// A negative width is a '-' flag.
				fldwidth = int_arg();
				if (s32(fldwidth) < 0) {
					flags |= fl_left;
					fldwidth = 0 - fldwidth;
				}
			} else {
				fldwidth = fldwidth * 10 + sx8(ch) - '0';
			}
			continue;
		case dot:
			precision = 0;
			continue;
		case precis:
			if (ch == '*') {
				// A negative precision is none.
				precision = int_arg();
				if (s32(precision) < 0) precision = 0xFFFFFFFFu;
			} else {
				precision = precision * 10 + sx8(ch) - '0';
			}
			continue;
		case size:
			switch (ch) {
			case 'I':
				if (rd8(c, format) == '6' && rd8(c, format + 1) == '4') {
					format += 2;
					wr32(c, format_slot, format);
					flags |= fl_i64;
					continue;
				}
				// A lone I is an ordinary character.
				state = normal;
				goto normal_char;
			case 'h': flags |= fl_short; break;
			case 'l': flags |= fl_long; break;
			case 'w': flags |= fl_widechar; break;
			}
			continue;
		case type:
			break;
		default:
			continue;
		}

		// A conversion.
		switch (ch) {
		case 'S':
			if (!(flags & (fl_short | fl_long | fl_widechar))) flags |= fl_widechar;
			[[fallthrough]];
		case 's': {
			// At most `precision` characters, up to the terminator.
			uint32_t max = precision == 0xFFFFFFFFu ? 0x7FFFFFFF : precision;
			text = int_arg();
			uint32_t p;
			if (flags & (fl_long | fl_widechar)) {
				if (!text) text = rd32(c, civ3::globals::__wnullstring);
				bufferiswide = true;
				for (p = text; max-- && rc::rd16(c.mem, p); p += 2) {}
				textlen = static_cast<uint32_t>(s32(p - text) >> 1);
			} else {
				if (!text) text = rd32(c, civ3::globals::__nullstring);
				for (p = text; max-- && rd8(c, p); ++p) {}
				textlen = p - text;
			}
			break;
		}
		case 'C':
			if (!(flags & (fl_short | fl_long | fl_widechar))) flags |= fl_widechar;
			[[fallthrough]];
		case 'c':
			if (flags & (fl_long | fl_widechar)) {
				// wctomb's in the C locale (0x006547a7): the byte of a
				// character below 0x100, else nothing (EILSEQ in errno,
				// which nothing reads: civ3/crt/fileops.cpp).
				const uint32_t wc = int_arg() & 0xffff;
				if (wc < 0x100) {
					wr8(c, buffer, wc);
					textlen = 1;
				} else {
					textlen = 0xFFFFFFFFu;
					no_output = true;
				}
			} else {
				wr8(c, buffer, int_arg());
				textlen = 1;
			}
			text = buffer;
			break;
		case 'Z': {
			// A counted string (ANSI_STRING or UNICODE_STRING: lengths, then
			// the buffer).
			const uint32_t counted = int_arg();
			const uint32_t s = counted ? rd32(c, counted + 4) : 0;
			if (!s) {
				text = rd32(c, civ3::globals::__nullstring);
				textlen = length(text);
			} else if (flags & fl_widechar) {
				text = s;
				textlen = sx16(rc::rd16(c.mem, counted)) >> 1;
				bufferiswide = true;
			} else {
				bufferiswide = false;
				text = s;
				textlen = sx16(rc::rd16(c.mem, counted));
			}
			break;
		}
		case 'E':
		case 'G':
			capexp = true;
			ch += 'a' - 'A';
			[[fallthrough]];
		case 'e':
		case 'f':
		case 'g': {
			flags |= fl_signed;
			text = buffer;
			if (s32(precision) < 0) {
				precision = 6;
			} else if (!precision && ch == 'g') {
				precision = 1;
			}
			const uint32_t arg = rd32(c, argptr);
			wr32(c, argptr, arg + 8);
			const uint64_t bits = rd32(c, arg) | uint64_t{rd32(c, arg + 4)} << 32;
			std::string t = float_text(bits, ch, s32(precision), capexp);
			const bool alternate = flags & fl_alternate;
			if (alternate && !precision) force_point(t);
			if (ch == 'g' && !alternate) crop_zeros(t);
			civ3::guest_copy(c, buffer, t.c_str(), t.size() + 1);
			RC_AUDIT_WRITE(buffer, static_cast<uint32_t>(t.size() + 1));
			if (rd8(c, buffer) == '-') {
				flags |= fl_negative;
				text = buffer + 1;
			}
			textlen = length(text);
			break;
		}
		case 'n': {
			// The characters written so far, to the int (or with h the short)
			// the argument points to; nothing is written.
			const uint32_t p = int_arg();
			if (flags & fl_short) {
				rc::wr16(c.mem, p, rc::rd16(c.mem, charsout));
			} else {
				wr32(c, p, rd32(c, charsout));
			}
			no_output = true;
			continue;
		}
		case 'p':
		case 'X':
		case 'x':
		case 'o':
		case 'd':
		case 'i':
		case 'u': {
			uint32_t radix = 10;
			if (ch == 'p') precision = 8;
			if (ch == 'p' || ch == 'X' || ch == 'x') {
				hexadd = ch == 'x' ? 0x27 : 7;
				radix = 16;
				if (flags & fl_alternate) {
					// 0x or 0X.
					wr8(c, prefix, '0');
					wr8(c, prefix + 1, hexadd + 0x51);
					prefixlen = 2;
				}
			} else if (ch == 'o') {
				radix = 8;
				if (flags & fl_alternate) flags |= fl_forceoctal;
			} else if (ch != 'u') {
				flags |= fl_signed;
			}
			uint64_t v;
			if (flags & fl_i64) {
				const uint32_t low = int_arg();
				v = low | uint64_t{int_arg()} << 32;
			} else if (flags & fl_short) {
				const bool is_signed = flags & fl_signed;
				const uint32_t a = int_arg();
				v = is_signed ? static_cast<uint64_t>(static_cast<int16_t>(a)) : a & 0xFFFF;
			} else if (flags & fl_signed) {
				v = static_cast<uint64_t>(static_cast<int32_t>(int_arg()));
			} else {
				v = int_arg();
			}
			if (flags & fl_signed && static_cast<int64_t>(v) < 0) {
				v = 0 - v;
				flags |= fl_negative;
			}
			if (!(flags & fl_i64)) v &= 0xFFFFFFFFu;
			// A precision drops the 0 flag.
			if (s32(precision) < 0) {
				precision = 1;
			} else {
				flags &= ~fl_leadzero;
			}
			if (!v) prefixlen = 0;
			char digits[64];
			const char* end = std::to_chars(digits, digits + sizeof digits, v, radix).ptr;
			uint32_t left = v ? static_cast<uint32_t>(end - digits) : 0;
			text = buffer_end;
			for (;;) {
				const uint32_t digits_left = precision--;
				if (s32(digits_left) <= 0 && !left) break;
				uint8_t digit = left ? static_cast<uint8_t>(digits[--left]) : '0';
				if (radix == 16 && hexadd == 7 && digit >= 'a') digit -= 'a' - 'A';
				wr8(c, text--, digit);
			}
			textlen = buffer_end - text++;
			// # forces a leading 0 to octal.
			if (flags & fl_forceoctal && (rd8(c, text) != '0' || !textlen)) {
				wr8(c, --text, '0');
				++textlen;
			}
			break;
		}
		default:
			break;
		}

		// The conversion's text, with its sign or prefix and padded to the
		// width.
		if (!no_output) {
			if (flags & fl_signed) {
				const uint8_t sign = flags & fl_negative ? '-' : flags & fl_sign ? '+' : flags & fl_signsp ? ' ' : 0;
				if (sign) {
					wr8(c, prefix, sign);
					prefixlen = 1;
				}
			}
			const uint32_t padding = fldwidth - prefixlen - textlen;
			if (!(flags & (fl_left | fl_leadzero))) pad(' ', padding);
			write(prefix, prefixlen);
			if (flags & fl_leadzero && !(flags & fl_left)) pad('0', padding);
			if (bufferiswide && s32(textlen) > 0) {
				// Each wide character as the byte wctomb makes of it in the
				// C locale, up to the first from 0x100 on, which it makes
				// none of (0x006547a7, which compares the character's 16
				// bits).
				uint32_t p = text;
				for (uint32_t left = textlen; left; --left) {
					const uint16_t wc = rc::rd16(c.mem, p);
					p += 2;
					if (wc >= 0x100) break;
					write_char(static_cast<uint8_t>(wc));
				}
			} else {
				write(text, textlen);
			}
			if (flags & fl_left) pad(' ', padding);
		}
		continue;

	normal_char:
		bufferiswide = false;
		if (rd8(c, rd32(c, civ3::globals::_pctype) + 2 * uint32_t{ch} + 1) & 0x80) {
			// A lead byte: it and the next character are written as they are.
			write_char(ch);
			ch = rd8(c, format++);
			wr32(c, format_slot, format);
		}
		write_char(ch);
	}

	return rd32(c, charsout);
}
