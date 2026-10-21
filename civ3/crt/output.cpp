// The C runtime's formatted output (MSVC 6's output.c and the printf
// family): _output, the engine behind sprintf, vsprintf, _vsnprintf, fprintf
// and printf, with its helpers.
//
// The format is MSVC 6's: flags "-+ #0", a width and a precision of digits
// or '*', the sizes h, l, w, I64 (a lone I is written out as text), and the
// conversions c C d i o u x X e E f g G n p s S Z, each parsed by the
// original's table of character classes and states (__lookuptable), so
// that malformed formats come out as they do in the game. Integers are
// converted with the C runtime's 64-bit division (_aullrem, _aulldiv),
// floating point through _cfltcvt_tab (cvt.cpp), never the host's printf:
// %p is eight upper-case hex digits, %e has three exponent digits, and so
// on. The arguments are the guest's va_list, a pointer into the guest
// stack, which the engine walks as the original does (a double is two
// slots).
//
// The string functions write through a FILE of their own on the stack
// (_IOWRT | _IOSTRG, the count left in _cnt), whose _flsbuf fails when it
// runs out: _vsnprintf returns -1 when the output does not fit, and the
// count when it fills it exactly, with no terminator in either. fprintf
// and printf hold the stream's lock and lend stdout or stderr a buffer for
// the call (_stbuf, _ftbuf). These functions leave below the stack only what
// later code reads of the originals' frames (tools/recomp/data/kept.json),
// and call where the originals call, as later code reads their callees'
// frames too; what the callees pass to each other stays in guest memory at
// the originals' places (the FILE, _output's buffer of a conversion's text
// and the count of characters written).

#include "c_locale.h"

CIV3_HAND_WRITTEN(_output);
CIV3_HAND_WRITTEN(write_char);
CIV3_HAND_WRITTEN(write_multi_char);
CIV3_HAND_WRITTEN(write_string);
CIV3_HAND_WRITTEN(get_int_arg);
CIV3_HAND_WRITTEN(get_int64_arg);
CIV3_HAND_WRITTEN(get_short_arg);
CIV3_HAND_WRITTEN(wctomb);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(_aullrem);
CIV3_HAND_WRITTEN(_aulldiv);
CIV3_HAND_WRITTEN(_flsbuf);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_lock_file2);
CIV3_HAND_WRITTEN(_unlock_file2);
CIV3_HAND_WRITTEN(_stbuf);
CIV3_HAND_WRITTEN(_ftbuf);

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

// sprintf, vsprintf and _vsnprintf: _output through a FILE over the buffer,
// where the original's ebp frame has it, then the terminator, or _flsbuf's
// failure when the count ran out. Returns _output's count.
uint32_t string_output(rc::Cpu& c, uint32_t buffer, uint32_t count, uint32_t format, uint32_t argptr) {
	// The ebp frame of 0x20 bytes and esi.
	constexpr uint32_t depth = 0x28;
	const uint32_t file = c.esp - 0x24;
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

} // namespace

// sprintf(buffer, format, ...): no limit (_cnt 0x7FFFFFFF).
CIV3_CDECL(sprintf) { return string_output(c, A(0), 0x7FFFFFFF, A(1), c.esp + 0xC); }

// vsprintf(buffer, format, args).
CIV3_CDECL(vsprintf) { return string_output(c, A(0), 0x7FFFFFFF, A(1), A(2)); }

// _vsnprintf(buffer, count, format, args): -1 when the output does not fit,
// with as many characters as fit; no terminator when it fills the count
// exactly, which is returned then.
CIV3_CDECL(_vsnprintf) { return string_output(c, A(0), A(1), A(2), A(3)); }

// fprintf(stream, format, ...), under the stream's lock. The original keeps
// the stream in esi and _stbuf's result in edi, which _output saves where
// later code reads them; it pops its callees' arguments only at the end.
CIV3_CDECL(fprintf) {
	const uint32_t stream = A(0);
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	civ3::call_at(c, 0xC, civ3__lock_file, {stream});
	const uint32_t lent = civ3::call_at(c, 0x10, civ3__stbuf, {stream});
	const civ3::Holding edi(c, &rc::Cpu::edi, lent);
	const uint32_t written = civ3::call_at(c, 0x14, civ3__output, {stream, A(1), c.esp + 0xC});
	civ3::call_at(c, 0x20, civ3__ftbuf, {lent, stream});
	civ3::call_at(c, 0x28, civ3__unlock_file, {stream});
	return written;
}

// printf(format, ...) on stdout, under its lock, as fprintf.
CIV3_CDECL(printf) {
	const uint32_t stream = civ3::globals::_iob + 0x20;
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	civ3::call_at(c, 0xC, civ3__lock_file2, {1, stream});
	const uint32_t lent = civ3::call_at(c, 0x14, civ3__stbuf, {stream});
	const civ3::Holding edi(c, &rc::Cpu::edi, lent);
	const uint32_t written = civ3::call_at(c, 0x18, civ3__output, {stream, A(0), c.esp + 8});
	civ3::call_at(c, 0x24, civ3__ftbuf, {lent, stream});
	civ3::call_at(c, 0x2C, civ3__unlock_file2, {1, stream});
	return written;
}

// Writes a character to the stream (into a string's buffer directly, else
// through _flsbuf) and counts it in *pnumwritten, or sets that to -1 when
// the write fails. Returns pnumwritten. Later code reads the ebp the
// original saves (Steam).
CIV3_CDECL(write_char) {
	const uint32_t ch = A(0), stream = A(1);
	civ3::leave(c, -4, c.ebp);
	uint32_t result;
	const uint32_t left = rd32(c, stream + f_cnt) - 1;
	wr32(c, stream + f_cnt, left);
	if (s32(left) >= 0) {
		wr8(c, rd32(c, stream + f_ptr), ch);
		wr32(c, stream + f_ptr, rd32(c, stream + f_ptr) + 1);
		result = ch & 0xFF;
	} else {
		result = civ3::call_at(c, 4, civ3__flsbuf, {ch, stream});
	}
	const uint32_t pnumwritten = A(2);
	wr32(c, pnumwritten, result == 0xFFFFFFFFu ? 0xFFFFFFFFu : rd32(c, pnumwritten) + 1);
	return pnumwritten;
}

// Writes `num` copies of a character, until a write fails. Returns what is
// left of the count, or write_char's result where a write failed.
CIV3_CDECL(write_multi_char) {
	const uint32_t pnumwritten = A(3);
	// The original's esi and edi.
	constexpr uint32_t depth = 8;
	for (uint32_t left = A(1); s32(left) > 0; --left) {
		// The original holds the count after this one in edi, which the
		// heap saves (below _flsbuf), and reads the character and the
		// stream from their slots for each.
		const civ3::Holding edi(c, &rc::Cpu::edi, left - 1);
		const uint32_t r = civ3::call_at(c, depth, civ3_write_char, {A(0), A(2), pnumwritten});
		if (rd32(c, pnumwritten) == 0xFFFFFFFFu) return r;
	}
	return s32(A(1)) > 0 ? 0 : A(1);
}

// Writes `len` characters of a string, until a write fails, returning as
// write_multi_char. Later code reads the esi the original saves (GOG) and
// the return address of its call of write_char (Steam).
CIV3_CDECL(write_string) {
	const uint32_t len = A(1), pnumwritten = A(3);
	// The original's ebx, esi and edi.
	constexpr uint32_t depth = 0xC;
	civ3::leave(c, -8, c.esi);
	uint32_t s = A(0);
	// The original holds pnumwritten in edi, which the heap saves (below
	// _flsbuf).
	const civ3::Holding edi(c, &rc::Cpu::edi, pnumwritten);
	for (uint32_t left = len; s32(left) > 0; --left) {
		// The original reads the stream from its slot for each character.
		const uint32_t r = civ3::call_at(c, depth, civ3_write_char, {sx8(rd8(c, s++)), A(2), pnumwritten},
		                                 civ3::entries::write_string + 0x25);
		if (rd32(c, pnumwritten) == 0xFFFFFFFFu) return r;
	}
	return s32(len) > 0 ? 0 : len;
}

// The next argument of a va_list, which moves on past it.
CIV3_CDECL(get_int_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 4);
	return rd32(c, rd32(c, pargptr) - 4);
}

// A 64-bit one.
CIV3_CDECL64(get_int64_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 8);
	const uint32_t p = rd32(c, pargptr);
	return rd32(c, p - 8) | uint64_t{rd32(c, p - 4)} << 32;
}

// A 16-bit one, in ax: the high half of eax is the va_list's place's.
CIV3_CDECL(get_short_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 4);
	const uint32_t p = rd32(c, pargptr);
	return (p & 0xFFFF0000u) | rc::rd16(c.mem, p - 4);
}

// The engine: writes `format` with the arguments of the va_list `argptr`
// to `stream`, and returns the characters written, or -1 once a write has
// failed (which ends it at the next character of the format).
//
// The original's ebp frame holds, from its entry esp down, its saved ebp,
// the conversion's state, the bytes of a wide character, the double and the
// radix of the one at hand and the 512-byte buffer of its text; then it
// saves ebx, esi and edi, and calls from below them. The buffer, the double,
// the wide character's bytes, the prefix and the count of characters
// written stay there, as the callees write or read them; the rest are
// locals here. Later code reads the precision and (Steam) the prefix's
// length, the saved registers (Steam), and what the calls push.
CIV3_CDECL(_output) {
	constexpr uint32_t self = civ3::entries::_output;
	constexpr uint32_t depth = 0x258;
	const uint32_t frame = c.esp - 4, ebx = c.ebx, esi = c.esi, edi = c.edi;
	const uint32_t buffer = frame - 0x248, buffer_end = frame - 0x49, dbl = frame - 0x48, mbchar = frame - 0x38,
	               prefix = frame - 0x16, charsout = frame - 0x14;
	// The original reads the stream, the format's place and the va_list's
	// from their argument slots, which its callees' writes can reach.
	const uint32_t stream_slot = c.esp + 4, format_slot = c.esp + 8, argptr = c.esp + 0xC;
	const auto stream = [&] { return rd32(c, stream_slot); };
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	civ3::leave(c, -0x250, ebx);
	civ3::leave(c, -0x254, esi);
	civ3::leave(c, -0x258, edi);
	// The callees save the original's ebp, and write_string esi (below).
	const civ3::Holding ebp = civ3::frame_pointer(c);

	// The format's place, which the original keeps in edi past its calls.
	uint32_t format = 0;
	const auto int_arg = [&](uint32_t ret) { return civ3::call_at(c, depth, civ3_get_int_arg, {argptr}, self + ret); };
	// A character of the format, with its place in edi, which the heap saves
	// (below _flsbuf).
	const auto write_char = [&](uint8_t ch, uint32_t ret) {
		const civ3::Holding edi_format(c, &rc::Cpu::edi, format);
		civ3::call_at(c, depth, civ3_write_char, {sx8(ch), stream(), charsout}, self + ret);
	};
	const auto pad = [&](uint8_t ch, uint32_t n, uint32_t ret) {
		civ3::call_at(c, depth, civ3_write_multi_char, {ch, n, stream(), charsout}, self + ret);
	};
	const auto write = [&](uint32_t s, uint32_t n, uint32_t ret) {
		civ3::call_at(c, depth, civ3_write_string, {s, n, stream(), charsout}, self + ret);
	};
	const auto length = [&](uint32_t s) { return civ3::call_at(c, depth, civ3_strlen, {s}, self + 0x405); };

	// The conversion's state. A conversion that has no text of its own
	// writes the last one's again, which before the first is whatever the
	// original's frame holds there.
	State state = normal;
	uint32_t flags = 0, fldwidth = 0, precision = 0, prefixlen = 0, hexadd = 0, textlen = 0;
	uint32_t text = rd32(c, frame - 8);
	bool capexp = false, no_output = false, bufferiswide = false, converted = false;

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
			converted = true;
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
				fldwidth = int_arg(0xea);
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
				precision = int_arg(0x129);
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
			text = int_arg(0x243);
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
				// The original leaves get_short_arg's argument on the stack
				// under wctomb's.
				const uint32_t wc = civ3::call_at(c, depth, civ3_get_short_arg, {argptr}, self + 0x2cc);
				textlen = civ3::call_at(c, depth + 4, civ3_wctomb, {buffer, wc}, self + 0x2d9);
				if (s32(textlen) < 0) no_output = true;
			} else {
				wr8(c, buffer, int_arg(0x307));
				textlen = 1;
			}
			text = buffer;
			break;
		case 'Z': {
			// A counted string (ANSI_STRING or UNICODE_STRING: lengths, then
			// the buffer).
			const uint32_t counted = int_arg(0x32c);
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
			wr32(c, dbl, rd32(c, arg));
			wr32(c, dbl + 4, rd32(c, arg + 4));
			civ3::call_indirect_at(c, depth, rd32(c, tab), {dbl, buffer, sx8(ch), precision, capexp}, self + 0x3b0);
			const bool alternate = flags & fl_alternate;
			if (alternate && !precision) civ3::call_indirect_at(c, depth, rd32(c, tab + 0xC), {buffer}, self + 0x3d1);
			if (ch == 'g' && !alternate) civ3::call_indirect_at(c, depth, rd32(c, tab + 4), {buffer}, self + 0x3e8);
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
			const uint32_t p = int_arg(0x4c4);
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
				v = civ3::call_at(c, depth, civ3_get_int64_arg, {argptr}, self + 0x4ff) | uint64_t{c.edx} << 32;
			} else if (flags & fl_short) {
				const bool is_signed = flags & fl_signed;
				const uint32_t a = civ3::call_at(c, depth, civ3_get_int_arg, {argptr}, self + (is_signed ? 0x517 : 0x523));
				v = is_signed ? static_cast<uint64_t>(static_cast<int16_t>(a)) : a & 0xFFFF;
			} else if (flags & fl_signed) {
				v = static_cast<uint64_t>(static_cast<int32_t>(int_arg(0x538)));
			} else {
				v = int_arg(0x540);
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
			// The digits from the last, at least `precision` of them.
			text = buffer_end;
			for (;;) {
				const uint32_t digits_left = precision--;
				if (s32(digits_left) <= 0 && !v) break;
				// The radix's high half is 0 (the original's cdq of 8, 10 or 16).
				const uint32_t lo = static_cast<uint32_t>(v), hi = static_cast<uint32_t>(v >> 32);
				uint32_t digit = civ3::call_at(c, depth, civ3__aullrem, {lo, hi, radix, 0}, self + 0x5b7) + '0';
				v = civ3::call_at(c, depth, civ3__aulldiv, {lo, hi, radix, 0}, self + 0x5c9) |
				    uint64_t{c.edx} << 32;
				if (s32(digit) > '9') digit += hexadd;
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
			const civ3::Holding padding_in_esi(c, &rc::Cpu::esi, padding);
			if (!(flags & (fl_left | fl_leadzero))) pad(' ', padding, 0x65f);
			write(prefix, prefixlen, 0x675);
			if (flags & fl_leadzero && !(flags & fl_left)) pad('0', padding, 0x691);
			if (bufferiswide && s32(textlen) > 0) {
				// Each wide character as the multibyte one wctomb makes of
				// it. The original pushes the character in eax, whose high
				// half is that of the count of those left.
				uint32_t p = text;
				for (uint32_t left = textlen; left; --left) {
					const uint32_t wc = (left & 0xFFFF0000u) | rc::rd16(c.mem, p);
					p += 2;
					const uint32_t n = civ3::call_at(c, depth, civ3_wctomb, {mbchar, wc}, self + 0x6b8);
					if (s32(n) <= 0) break;
					write(mbchar, n, 0x6cf);
				}
			} else {
				write(text, textlen, 0x6ed);
			}
			if (flags & fl_left) pad(' ', padding, 0x705);
		}
		continue;

	normal_char:
		bufferiswide = false;
		if (rd8(c, rd32(c, civ3::globals::_pctype) + 2 * uint32_t{ch} + 1) & 0x80) {
			// A lead byte: it and the next character are written as they are.
			write_char(ch, 0x1c2);
			ch = rd8(c, format++);
			wr32(c, format_slot, format);
		}
		write_char(ch, 0x1db);
	}

	if (converted) {
		civ3::leave(c, -0x14, precision);
		civ3::leave(c, -0x20, prefixlen);
	}
	return rd32(c, charsout);
}
