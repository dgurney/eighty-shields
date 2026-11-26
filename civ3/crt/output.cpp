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
#include "civ3/guest/stdio.h"
#include "civ3/guest/format_arguments.h"

#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

uint32_t runtime_output(rc::Cpu&, civ3::CrtFile, civ3::gaddr<const char>, civ3::gaddr<const void>);
CIV3_NATIVE(cdecl, runtime_output, _output);

namespace {

using civ3::Bytes;
using civ3::CrtFile;
using civ3::Frame;
using civ3::gaddr;
using civ3::Local;

CIV3_LITERAL(__lookuptable, uint8_t[0x59], {
	0x06, 0x00, 0x00, 0x06, 0x00, 0x01, 0x00, 0x00, 0x10, 0x00, 0x03, 0x06, 0x00, 0x06, 0x02, 0x10,
	0x04, 0x45, 0x45, 0x45, 0x05, 0x05, 0x05, 0x05, 0x05, 0x35, 0x30, 0x00, 0x50, 0x00, 0x00, 0x00,
	0x00, 0x20, 0x28, 0x38, 0x50, 0x58, 0x07, 0x08, 0x00, 0x37, 0x30, 0x30, 0x57, 0x50, 0x07, 0x00,
	0x00, 0x20, 0x20, 0x08, 0x00, 0x00, 0x00, 0x00, 0x08, 0x60, 0x68, 0x60, 0x60, 0x60, 0x60, 0x00,
	0x00, 0x70, 0x70, 0x78, 0x78, 0x78, 0x78, 0x08, 0x07, 0x08, 0x00, 0x00, 0x07, 0x00, 0x08, 0x08,
	0x08, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x07, 0x08
});
CIV3_STRING(str_null, "(null)");
CIV3_LITERAL(str_wnull, uint16_t[7], {'(', 'n', 'u', 'l', 'l', ')', 0});
CIV3_STRING(str_e000, "e+000");
CIV3_STRING(str_qnan, "1#QNAN");
CIV3_STRING(str_inf, "1#INF");
CIV3_STRING(str_ind, "1#IND");
CIV3_STRING(str_snan, "1#SNAN");
CIV3_GLOBAL_INIT(null_string, __nullstring, gaddr<const char>, str_null.ptr());
CIV3_GLOBAL_INIT(null_wide_string, __wnullstring, gaddr<const uint16_t>, str_wnull.ptr());
CIV3_GLOBAL(character_types, _pctype, gaddr<const uint16_t>);

struct CountedStringLayout {
	uint16_t length;
	uint16_t capacity;
	gaddr<const char> buffer;
};
static_assert(offsetof(CountedStringLayout, buffer) == 4);

struct CountedString : civ3::View<CountedString, CountedStringLayout> {
	using View::View;
	CIV3_FIELDS(length, capacity, buffer)
};

int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t sx8(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v))); }
uint32_t sx16(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }

// The string functions use _IOWRT | _IOSTRG.
constexpr uint32_t string_flags = 0x42;

// The flags of a conversion.
constexpr uint32_t fl_sign = 0x1, fl_signsp = 0x2, fl_left = 0x4, fl_leadzero = 0x8, fl_long = 0x10, fl_short = 0x20,
                   fl_signed = 0x40, fl_alternate = 0x80, fl_negative = 0x100, fl_forceoctal = 0x200,
                   fl_widechar = 0x800, fl_i64 = 0x8000;

// The parser's states.
enum State : uint32_t { normal, percent, flag, width, dot, precis, size, type };

// A stream reaches this engine through fprintf's work (civ3::crt::print_line_format,
// the Direct IP log's: civ3/net/connect.cpp). The platform owns its slow
// path (_flsbuf); no CRT helper ABI
// or its dead register results are needed within the native formatter.
void write_character(rc::Cpu& c, uint32_t depth, uint32_t ch, CrtFile stream, const Local<uint32_t>& count) {
	stream.cnt() -= 1;
	uint32_t result;
	if (stream.cnt() >= 0) {
		civ3::deref(c, stream.next().get()) = static_cast<uint8_t>(ch);
		stream.next() = stream.next().get() + 1;
		result = ch & 0xff;
	} else {
		result = civ3::direct_at<civ3::crt::_flsbuf>(c, depth, ch, stream);
	}
	count.set(result == 0xffffffffu ? 0xffffffffu : count.get() + 1);
}

// The string functions' work: _output through a FILE over the buffer,
// where the original's ebp frame has it, then the terminator, or _flsbuf's
// failure when the count ran out. Returns _output's count.
uint32_t string_output(rc::Cpu& c, uint32_t caller_depth, gaddr<char> buffer, uint32_t count,
                       gaddr<const char> format, gaddr<const void> args) {
	const uint32_t depth = caller_depth + 0x24;
	const CrtFile file = Frame(c).local<CrtFile>(depth);
	file.next() = buffer.as<uint8_t>();
	file.base() = buffer.as<uint8_t>();
	file.cnt() = s32(count);
	file.flag() = string_flags;
	const uint32_t written = civ3::direct_at<runtime_output>(c, depth, file, format, args);
	file.cnt() -= 1;
	if (file.cnt() >= 0)
		civ3::deref(c, file.next().get()) = 0;
	else
		civ3::direct_at<civ3::crt::_flsbuf>(c, depth, 0u, file);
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
			if (sign == ' ' || high != 0xc0000000u) text = high == 0x80000000u && low == 0 ? str_inf.get() : str_qnan.get();
			else text = low ? str_qnan.get() : str_ind.get();
		} else {
			text = str_snan.get();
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
uint32_t runtime_sprintf(rc::Cpu& c, gaddr<char> buffer, gaddr<const char> format) {
	return string_output(c, 0, buffer, 0x7FFFFFFF, format, Frame(c).arg<uint32_t>(2).ptr());
}
CIV3_NATIVE(cdecl, runtime_sprintf, sprintf);
CIV3_ADAPTER(sprintf, runtime_sprintf);

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                                   int32_t value) {
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format, value);
}

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                                   double value) {
	const uint64_t bits = std::bit_cast<uint64_t>(value);
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format,
	                                            static_cast<uint32_t>(bits), static_cast<uint32_t>(bits >> 32));
}

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                                   int32_t value, gaddr<const char> text) {
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format, value, text);
}

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                            gaddr<const char> text) {
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format, text);
}

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                            gaddr<const char> first, gaddr<const char> second) {
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format, first, second);
}

uint32_t civ3::crt::sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                            gaddr<const char> first, gaddr<const char> second, gaddr<const char> third) {
	return direct_variadic_at<&runtime_sprintf>(c, depth, buffer, format, first, second, third);
}

// _vsnprintf's work (0x0064c042), sprintf's with a count, and fprintf's
// (0x0064b0dc), _output's on the stream in its lock: the temporary buffer
// that fprintf gives stdout and stderr (_stbuf) it gives no other stream.
uint32_t civ3::crt::format_list(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, uint32_t count,
                                gaddr<const char> format, FormatArguments args) {
	return string_output(c, depth, buffer, count, format, args.words());
}
uint32_t civ3::crt::print_line_format(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream, gaddr<const char> line) {
	lock_stream(c, depth, stream);
	const uint32_t written = direct_at<runtime_output>(c, depth, CrtFile(c, stream), line, line.as<const void>());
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
uint32_t runtime_output(rc::Cpu& c, CrtFile, gaddr<const char>, gaddr<const void>) {
	constexpr uint32_t depth = 4 + 0x248;
	const Frame frame(c);
	const Bytes conversion(c, frame.local<uint8_t>(depth).ptr());
	const gaddr<void> buffer = conversion.ptr();
	const gaddr<uint8_t> buffer_end = frame.local<uint8_t>(4 + 0x49).ptr();
	const gaddr<uint8_t> prefix = frame.local<uint8_t>(4 + 0x16).ptr();
	const Local<uint32_t> charsout = frame.local<uint32_t>(4 + 0x14);
	// The original reloads these argument slots, which the conversion's
	// writes can reach.
	const civ3::proxy_t<gaddr<CrtFile>> stream_slot = frame.arg<gaddr<CrtFile>>(0);
	const civ3::proxy_t<gaddr<const uint8_t>> format_slot = frame.arg<gaddr<const uint8_t>>(1);
	const civ3::proxy_t<gaddr<const uint8_t>> argptr = frame.arg<gaddr<const uint8_t>>(2);
	const auto stream = [&] { return CrtFile(c, stream_slot.get()); };

	gaddr<const uint8_t> format = nullptr;
	// The next argument, a dword: an integer, or a pointer.
	const auto int_arg = [&] {
		argptr.set(argptr.get() + 4);
		return Bytes(c, argptr.get() - 4).at<uint32_t>(0).get();
	};
	const auto ptr_arg = [&] {
		argptr.set(argptr.get() + 4);
		return Bytes(c, argptr.get() - 4).at<gaddr<uint8_t>>(0).get();
	};
	const auto write_char = [&](uint8_t ch) { write_character(c, depth, sx8(ch), stream(), charsout); };
	const auto pad = [&](uint8_t ch, uint32_t n) {
		for (; s32(n) > 0; --n) {
			write_character(c, depth, ch, stream(), charsout);
			if (charsout.get() == 0xffffffffu) break;
		}
	};
	const auto write = [&](gaddr<uint8_t> s, uint32_t n) {
		for (; s32(n) > 0; --n) {
			write_char(deref(c, s));
			s += 1;
			if (charsout.get() == 0xffffffffu) break;
		}
	};
	const auto length = [&](gaddr<uint8_t> s) { return static_cast<uint32_t>(Bytes(c, s).str().size()); };

	// The conversion's state. A conversion that has no text of its own
	// writes the last one's again, which before the first is whatever the
	// original's frame holds there.
	State state = normal;
	uint32_t flags = 0, fldwidth = 0, precision = 0, prefixlen = 0, hexadd = 0, textlen = 0;
	gaddr<uint8_t> text = frame.local<gaddr<uint8_t>>(4 + 8).get();
	bool capexp = false, no_output = false, bufferiswide = false;

	// The next character of the format, from its slot.
	const auto next_char = [&] {
		format = format_slot.get();
		const uint8_t ch = deref(c, format);
		format += 1;
		format_slot.set(format);
		return ch;
	};
	charsout.set(0);
	for (uint8_t ch; (ch = next_char()) && s32(charsout.get()) >= 0;) {
		// The character's class (by __lookuptable's low nibble, 0 outside
		// ' ' to 'x'), then the next state (the high nibble of the entry for
		// the class and the state).
		const int8_t sch = static_cast<int8_t>(ch);
		const uint32_t cls =
			sch >= ' ' && sch <= 'x' ? __lookuptable.get()[static_cast<uint32_t>(sch - ' ')] & 0xF : 0;
		state = static_cast<State>(static_cast<uint32_t>(
			static_cast<int32_t>(static_cast<int8_t>(__lookuptable.get()[state + cls * 8])) >> 4));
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
				if (Bytes(c, format).at<uint8_t>(0).get() == '6' && Bytes(c, format).at<uint8_t>(1).get() == '4') {
					format += 2;
					format_slot.set(format);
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
			text = ptr_arg();
			gaddr<uint8_t> p;
			if (flags & (fl_long | fl_widechar)) {
				if (!text) text = null_wide_string(c).get().as<uint8_t>();
				bufferiswide = true;
				for (p = text; max-- && Bytes(c, p).at<uint16_t>(0).get(); p += 2) {}
				textlen = static_cast<uint32_t>((p - text) >> 1);
			} else {
				if (!text) text = null_string(c).get().as<uint8_t>();
				for (p = text; max-- && Bytes(c, p).at<uint8_t>(0).get(); p += 1) {}
				textlen = static_cast<uint32_t>(p - text);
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
					conversion.at<uint8_t>(0) = static_cast<uint8_t>(wc);
					textlen = 1;
				} else {
					textlen = 0xFFFFFFFFu;
					no_output = true;
				}
			} else {
				conversion.at<uint8_t>(0) = static_cast<uint8_t>(int_arg());
				textlen = 1;
			}
			text = buffer.as<uint8_t>();
			break;
		case 'Z': {
			// A counted string (ANSI_STRING or UNICODE_STRING: lengths, then
			// the buffer).
			const CountedString counted(c, ptr_arg().as<CountedString>());
			const gaddr<const char> s = counted ? counted.buffer().get() : 0;
			if (!s) {
				text = null_string(c).get().as<uint8_t>();
				textlen = length(text);
			} else if (flags & fl_widechar) {
				text = s.as<uint8_t>();
				textlen = sx16(counted.length().get()) >> 1;
				bufferiswide = true;
			} else {
				bufferiswide = false;
				text = s.as<uint8_t>();
				textlen = sx16(counted.length().get());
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
			text = buffer.as<uint8_t>();
			if (s32(precision) < 0) {
				precision = 6;
			} else if (!precision && ch == 'g') {
				precision = 1;
			}
			const Bytes arg(c, argptr.get());
			argptr.set(argptr.get() + 8);
			const uint64_t bits = arg.at<uint32_t>(0).get() | uint64_t{arg.at<uint32_t>(4).get()} << 32;
			std::string t = float_text(bits, ch, s32(precision), capexp);
			const bool alternate = flags & fl_alternate;
			if (alternate && !precision) force_point(t);
			if (ch == 'g' && !alternate) crop_zeros(t);
			conversion.copy(t.c_str(), t.size() + 1);
			if (Bytes(c, buffer).at<uint8_t>(0).get() == '-') {
				flags |= fl_negative;
				text = buffer.as<uint8_t>() + 1;
			}
			textlen = length(text);
			break;
		}
		case 'n': {
			// The characters written so far, to the int (or with h the short)
			// the argument points to; nothing is written.
			const gaddr<uint8_t> p = ptr_arg();
			if (flags & fl_short) {
				Bytes(c, p).at<uint16_t>(0) = Bytes(c, charsout.ptr()).at<uint16_t>(0).get();
			} else {
				Bytes(c, p).at<uint32_t>(0) = charsout.get();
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
					Bytes(c, prefix).at<uint8_t>(0) = static_cast<uint8_t>('0');
					Bytes(c, prefix).at<uint8_t>(1) = static_cast<uint8_t>(hexadd + 0x51);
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
				deref(c, text) = static_cast<uint8_t>(digit);
				text -= 1;
			}
			textlen = static_cast<uint32_t>(buffer_end - text);
			text += 1;
			// # forces a leading 0 to octal.
			if (flags & fl_forceoctal && (Bytes(c, text).at<uint8_t>(0).get() != '0' || !textlen)) {
				text -= 1;
				deref(c, text) = static_cast<uint8_t>('0');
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
					Bytes(c, prefix).at<uint8_t>(0) = static_cast<uint8_t>(sign);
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
				gaddr<uint8_t> p = text;
				for (uint32_t left = textlen; left; --left) {
					const uint16_t wc = Bytes(c, p).at<uint16_t>(0).get();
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
		if (Bytes(character_types(c)).at<uint8_t>(2 * uint32_t{ch} + 1).get() & 0x80) {
			// A lead byte: it and the next character are written as they are.
			write_char(ch);
			ch = deref(c, format);
			format += 1;
			format_slot.set(format);
		}
		write_char(ch);
	}

	return charsout.get();
}

CIV3_ADAPTER(_output, runtime_output);
