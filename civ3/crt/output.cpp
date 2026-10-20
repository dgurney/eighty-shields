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
// runs out: _vsnprintf then returns -1 and writes no terminator. fprintf
// and printf hold the stream's lock and lend stdout or stderr a buffer for
// the call (_stbuf, _ftbuf). Like the rest of the runtime's hand-written
// functions these keep the originals' frames and registers (override.h,
// civ3::push): the 512-byte buffer of the conversions stays in _output's
// frame, where the game's next calls find it.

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

void call_pushed(rc::Cpu& c, rc::HostFn fn, uint32_t ret) { civ3::call(c, fn, {}, ret); }

// FILE's fields, and the string functions' flags: _IOWRT | _IOSTRG.
constexpr uint32_t f_ptr = 0, f_cnt = 4, f_base = 8, f_flag = 0xC, string_flags = 0x42;

// The flags of a conversion.
constexpr uint32_t fl_sign = 0x1, fl_signsp = 0x2, fl_left = 0x4, fl_leadzero = 0x8, fl_long = 0x10, fl_short = 0x20,
                   fl_signed = 0x40, fl_alternate = 0x80, fl_negative = 0x100, fl_forceoctal = 0x200,
                   fl_widechar = 0x800, fl_i64 = 0x8000;

// The parser's states.
enum State : uint32_t { normal, percent, flag, width, dot, precis, size, type };

// sprintf, vsprintf and _vsnprintf: the string's FILE at ebp - 0x20, which
// the frame leaves _output's three arguments below; then the terminator,
// or _flsbuf's failure when the count ran out. Returns _output's count.
uint32_t string_end(rc::Cpu& c, uint32_t self, uint32_t flsbuf_ret) {
	const uint32_t file = c.ebp - 0x20;
	c.esp += 0xC;
	wr32(c, file + f_cnt, rd32(c, file + f_cnt) - 1);
	c.esi = c.eax;
	if (s32(rd32(c, file + f_cnt)) >= 0) {
		c.eax = rd32(c, file + f_ptr);
		wr8(c, c.eax, 0);
	} else {
		c.eax = civ3::call(c, civ3__flsbuf, {0, file}, self + flsbuf_ret);
		c.ecx = rd32(c, c.esp - 4);
	}
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

} // namespace

// sprintf(buffer, format, ...): no limit (_cnt 0x7FFFFFFF).
CIV3_CDECL(sprintf) {
	constexpr uint32_t self = civ3::entries::sprintf;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t file = c.ebp - 0x20;
	c.eax = rd32(c, c.ebp + 8);
	civ3::push(c, c.esi);
	wr32(c, file + f_base, c.eax);
	wr32(c, file + f_ptr, c.eax);
	c.eax = c.ebp + 0x10;
	wr32(c, file + f_flag, string_flags);
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, c.ebp + 0xC));
	wr32(c, file + f_cnt, 0x7FFFFFFF);
	c.eax = file;
	civ3::push(c, c.eax);
	call_pushed(c, civ3__output, self + 0x2e);
	return string_end(c, self, 0x4b);
}

// vsprintf(buffer, format, args).
CIV3_CDECL(vsprintf) {
	constexpr uint32_t self = civ3::entries::vsprintf;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t file = c.ebp - 0x20;
	c.eax = rd32(c, c.ebp + 8);
	civ3::push(c, c.esi);
	civ3::push(c, rd32(c, c.ebp + 0x10));
	wr32(c, file + f_base, c.eax);
	wr32(c, file + f_ptr, c.eax);
	c.eax = file;
	civ3::push(c, rd32(c, c.ebp + 0xC));
	wr32(c, file + f_flag, string_flags);
	wr32(c, file + f_cnt, 0x7FFFFFFF);
	civ3::push(c, c.eax);
	call_pushed(c, civ3__output, self + 0x2d);
	return string_end(c, self, 0x4a);
}

// _vsnprintf(buffer, count, format, args): -1 when the output and its
// terminator do not fit, with as many characters as fit and no terminator.
CIV3_CDECL(_vsnprintf) {
	constexpr uint32_t self = civ3::entries::_vsnprintf;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t file = c.ebp - 0x20;
	c.eax = rd32(c, c.ebp + 8);
	civ3::push(c, c.esi);
	civ3::push(c, rd32(c, c.ebp + 0x14));
	wr32(c, file + f_base, c.eax);
	wr32(c, file + f_ptr, c.eax);
	c.eax = rd32(c, c.ebp + 0xC);
	civ3::push(c, rd32(c, c.ebp + 0x10));
	wr32(c, file + f_cnt, c.eax);
	c.eax = file;
	wr32(c, file + f_flag, string_flags);
	civ3::push(c, c.eax);
	call_pushed(c, civ3__output, self + 0x2c);
	return string_end(c, self, 0x49);
}

// fprintf(stream, format, ...), under the stream's lock.
CIV3_CDECL(fprintf) {
	constexpr uint32_t self = civ3::entries::fprintf;
	const uint32_t entry = c.esp, stream = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	civ3::push(c, c.esi);
	call_pushed(c, civ3__lock_file, self + 0xd);
	civ3::push(c, c.esi);
	call_pushed(c, civ3__stbuf, self + 0x13);
	c.edi = c.eax;
	c.eax = entry + 0xC;
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, entry + 8));
	civ3::push(c, c.esi);
	call_pushed(c, civ3__output, self + 0x24);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = c.eax;
	call_pushed(c, civ3__ftbuf, self + 0x2d);
	civ3::push(c, c.esi);
	call_pushed(c, civ3__unlock_file, self + 0x33);
	c.esp += 0x20;
	c.eax = c.ebx;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

// printf(format, ...) on stdout, under its lock.
CIV3_CDECL(printf) {
	constexpr uint32_t self = civ3::entries::printf;
	const uint32_t entry = c.esp;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = civ3::globals::_iob + 0x20;
	civ3::push(c, c.edi);
	civ3::push(c, c.esi);
	civ3::push(c, 1);
	call_pushed(c, civ3__lock_file2, self + 0x10);
	civ3::push(c, c.esi);
	call_pushed(c, civ3__stbuf, self + 0x16);
	c.edi = c.eax;
	c.eax = entry + 8;
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, entry + 4));
	civ3::push(c, c.esi);
	call_pushed(c, civ3__output, self + 0x27);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = c.eax;
	call_pushed(c, civ3__ftbuf, self + 0x30);
	civ3::push(c, c.esi);
	civ3::push(c, 1);
	call_pushed(c, civ3__unlock_file2, self + 0x38);
	c.esp += 0x28;
	c.eax = c.ebx;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

// Writes a character to the stream (into a string's buffer directly, else
// through _flsbuf) and counts it in *pnumwritten, or sets that to -1 when
// the write fails. Returns pnumwritten, with the stream in ecx.
CIV3_CDECL(write_char) {
	constexpr uint32_t self = civ3::entries::write_char;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t ch = rd32(c, c.ebp + 8);
	c.ecx = rd32(c, c.ebp + 0xC);
	wr32(c, c.ecx + f_cnt, rd32(c, c.ecx + f_cnt) - 1);
	if (s32(rd32(c, c.ecx + f_cnt)) >= 0) {
		c.edx = rd32(c, c.ecx + f_ptr);
		c.eax = (c.eax & 0xFFFFFF00u) | (ch & 0xFF);
		wr8(c, c.edx, c.eax);
		wr32(c, c.ecx + f_ptr, rd32(c, c.ecx + f_ptr) + 1);
		c.eax &= 0xFF;
	} else {
		c.eax = civ3::call(c, civ3__flsbuf, {ch, c.ecx}, self + 0x22);
		c.ecx = rd32(c, c.esp - 4);
	}
	const bool failed = c.eax == 0xFFFFFFFFu;
	c.eax = rd32(c, c.ebp + 0x10);
	wr32(c, c.eax, failed ? 0xFFFFFFFFu : rd32(c, c.eax) + 1);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// Writes `num` copies of a character, until a write fails.
CIV3_CDECL(write_multi_char) {
	constexpr uint32_t self = civ3::entries::write_multi_char;
	const uint32_t ch = A(0), num = A(1), stream = A(2), pnum = A(3);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = num;
	c.eax = c.edi--;
	if (s32(c.eax) > 0) {
		c.esi = pnum;
		do {
			civ3::call(c, civ3_write_char, {ch, stream, c.esi}, self + 0x1f);
			if (rd32(c, c.esi) == 0xFFFFFFFFu) break;
			c.eax = c.edi--;
		} while (s32(c.eax) > 0);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// Writes `len` characters of a string, until a write fails.
CIV3_CDECL(write_string) {
	constexpr uint32_t self = civ3::entries::write_string;
	const uint32_t string = A(0), len = A(1), stream = A(2), pnum = A(3);
	civ3::push(c, c.ebx);
	c.ebx = len;
	c.eax = c.ebx--;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	if (s32(c.eax) > 0) {
		c.edi = pnum;
		c.esi = string;
		do {
			c.eax = sx8(rd8(c, c.esi));
			c.esi++;
			civ3::call(c, civ3_write_char, {c.eax, stream, c.edi}, self + 0x25);
			if (rd32(c, c.edi) == 0xFFFFFFFFu) break;
			c.eax = c.ebx--;
		} while (s32(c.eax) > 0);
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return c.eax;
}

// The next argument of a va_list, which moves on past it.
CIV3_CDECL(get_int_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 4);
	return rd32(c, rd32(c, pargptr) - 4);
}

// A 64-bit one, with the va_list's new place in ecx.
CIV3_CDECL64(get_int64_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 8);
	c.ecx = rd32(c, pargptr);
	return rd32(c, c.ecx - 8) | uint64_t{rd32(c, c.ecx - 4)} << 32;
}

// A 16-bit one, in ax: the high half of eax is the va_list's place's.
CIV3_CDECL(get_short_arg) {
	const uint32_t pargptr = A(0);
	wr32(c, pargptr, rd32(c, pargptr) + 4);
	c.eax = rd32(c, pargptr);
	return (c.eax & 0xFFFF0000u) | rc::rd16(c.mem, c.eax - 4);
}

// The engine: writes `format` with the arguments of the va_list `argptr`
// to `stream`, and returns the characters written, or -1 once a write has
// failed (which ends it at the next character of the format).
CIV3_CDECL(_output) {
	constexpr uint32_t self = civ3::entries::_output;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x248;
	const uint32_t ebp = c.ebp;
	// The frame: the buffer of a conversion's text, the double and the
	// radix of the one at hand, the bytes of a wide character, then the
	// conversion's state.
	const uint32_t buffer = ebp - 0x248, buffer_end = ebp - 0x49, dbl = ebp - 0x48, radix = ebp - 0x40,
	               mbchar = ebp - 0x38, capexp = ebp - 0x34, state = ebp - 0x30, hexadd = ebp - 0x2C,
	               no_output = ebp - 0x28, bufferiswide = ebp - 0x24, fldwidth = ebp - 0x20, prefixlen = ebp - 0x1C,
	               prefix = ebp - 0x16, charsout = ebp - 0x14, precision = ebp - 0x10, textlen = ebp - 0xC,
	               text = ebp - 8, flags = ebp - 4;
	const uint32_t stream = ebp + 8, format_slot = ebp + 0xC, argptr = ebp + 0x10;
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);

	const auto bl = [&] { return static_cast<uint8_t>(c.ebx); };
	const auto set_bl = [&](uint8_t v) { c.ebx = (c.ebx & 0xFFFFFF00u) | v; };
	const auto or_flags = [&](uint32_t bits) { wr32(c, flags, rd32(c, flags) | bits); };
	const auto has = [&](uint32_t bits) { return (rd32(c, flags) & bits) != 0; };
	// get_int_arg(&argptr) and its pop ecx.
	const auto int_arg = [&](uint32_t ret) {
		civ3::push(c, argptr);
		call_pushed(c, civ3_get_int_arg, self + ret);
		c.ecx = civ3::pop(c);
		return c.eax;
	};
	// write_multi_char(ch, n, stream, &charsout).
	const auto pad = [&](uint32_t ch, uint32_t n, uint32_t ret) {
		civ3::call(c, civ3_write_multi_char, {ch, n, rd32(c, stream), charsout}, self + ret);
	};
	const auto write = [&](uint32_t s, uint32_t n, uint32_t ret) {
		civ3::call(c, civ3_write_string, {s, n, rd32(c, stream), charsout}, self + ret);
	};

	c.edi = rd32(c, format_slot);
	c.esi = 0;
	set_bl(rd8(c, c.edi));
	c.edi++;
	wr32(c, textlen, c.esi);
	wr32(c, charsout, c.esi);
	wr32(c, format_slot, c.edi);
	if (!bl()) goto done;
	c.ecx = rd32(c, precision);
	c.edx = 0;
	goto check;
	for (;;) {
		c.ecx = rd32(c, precision);
		c.esi = rd32(c, state);
		c.edx = 0;
	check:
		if (s32(rd32(c, charsout)) < 0) goto done;
		{
			// The character's class (by __lookuptable's low nibble, 0 outside
			// ' ' to 'x'), then the next state (the high nibble of the entry
			// for the class and the state).
			const int8_t ch = static_cast<int8_t>(bl());
			c.eax = ch >= ' ' && ch <= 'x'
			            ? rd8(c, civ3::globals::__lookuptable + static_cast<uint32_t>(ch - ' ')) & 0xF
			            : 0;
			c.eax = static_cast<uint32_t>(
				static_cast<int32_t>(static_cast<int8_t>(rd8(c, civ3::globals::__lookuptable + c.esi + c.eax * 8)))
				>> 4);
		}
		wr32(c, state, c.eax);
		switch (c.eax) {
		case normal:
			goto normal_char;
		case percent:
			wr32(c, precision, 0xFFFFFFFFu);
			for (const uint32_t v : {capexp, no_output, fldwidth, prefixlen, flags, bufferiswide}) wr32(c, v, c.edx);
			break;
		case flag:
			switch (bl()) {
			case ' ': or_flags(fl_signsp); break;
			case '#': or_flags(fl_alternate); break;
			case '+': or_flags(fl_sign); break;
			case '-': or_flags(fl_left); break;
			case '0': or_flags(fl_leadzero); break;
			}
			break;
		case width:
			if (bl() == '*') {
				c.eax = int_arg(0xea);
				wr32(c, fldwidth, c.eax);
				if (s32(c.eax) < 0) {
					or_flags(fl_left);
					c.eax = 0 - c.eax;
					wr32(c, fldwidth, c.eax);
				}
			} else {
				c.ecx = sx8(bl());
				c.eax = c.ecx + rd32(c, fldwidth) * 10 - '0';
				wr32(c, fldwidth, c.eax);
			}
			break;
		case dot:
			wr32(c, precision, c.edx);
			break;
		case precis:
			if (bl() == '*') {
				c.eax = int_arg(0x129);
				wr32(c, precision, c.eax);
				if (s32(c.eax) < 0) wr32(c, precision, 0xFFFFFFFFu);
			} else {
				c.eax = c.ecx * 5;
				c.ecx = sx8(bl());
				c.eax = c.ecx + c.eax * 2 - '0';
				wr32(c, precision, c.eax);
			}
			break;
		case size:
			switch (bl()) {
			case 'I':
				if (rd8(c, c.edi) == '6' && rd8(c, c.edi + 1) == '4') {
					c.edi += 2;
					or_flags(fl_i64);
					wr32(c, format_slot, c.edi);
					break;
				}
				// A lone I is an ordinary character.
				wr32(c, state, c.edx);
				goto normal_char;
			case 'h': or_flags(fl_short); break;
			case 'l': or_flags(fl_long); break;
			case 'w': or_flags(fl_widechar); break;
			}
			break;
		case type:
			goto conversion;
		}
		goto next;

	normal_char:
		wr32(c, state, c.edx);
		c.ecx = rd32(c, civ3::globals::_pctype);
		wr32(c, bufferiswide, c.edx);
		c.eax = bl();
		if (rd8(c, c.ecx + c.eax * 2 + 1) & 0x80) {
			// A lead byte: it and the next character are written as they are.
			civ3::call(c, civ3_write_char, {sx8(bl()), rd32(c, stream), charsout}, self + 0x1c2);
			set_bl(rd8(c, c.edi));
			c.edi++;
			wr32(c, format_slot, c.edi);
		}
		civ3::call(c, civ3_write_char, {sx8(bl()), rd32(c, stream), charsout}, self + 0x1db);
		goto next;

	conversion:
		c.eax = sx8(bl());
		switch (bl()) {
		case 'S':
			if (!(rd32(c, flags) & (fl_short | fl_long | fl_widechar))) or_flags(fl_widechar);
			[[fallthrough]];
		case 's': {
			c.esi = rd32(c, precision);
			if (c.esi == 0xFFFFFFFFu) c.esi = 0x7FFFFFFF;
			c.eax = int_arg(0x243);
			c.ecx = c.eax;
			wr32(c, text, c.ecx);
			if (has(fl_long | fl_widechar)) {
				if (!c.ecx) {
					c.ecx = rd32(c, civ3::globals::__wnullstring);
					wr32(c, text, c.ecx);
				}
				wr32(c, bufferiswide, 1);
				c.eax = c.ecx;
				for (;;) {
					c.edx = c.esi--;
					if (!c.edx || !rc::rd16(c.mem, c.eax)) break;
					c.eax += 2;
				}
				c.eax = static_cast<uint32_t>(s32(c.eax - c.ecx) >> 1);
			} else {
				if (!c.ecx) {
					c.ecx = rd32(c, civ3::globals::__nullstring);
					wr32(c, text, c.ecx);
				}
				c.eax = c.ecx;
				for (;;) {
					c.edx = c.esi--;
					if (!c.edx || !rd8(c, c.eax)) break;
					c.eax++;
				}
				c.eax -= c.ecx;
			}
			goto set_textlen;
		}
		case 'C':
			if (!(rd32(c, flags) & (fl_short | fl_long | fl_widechar))) or_flags(fl_widechar);
			[[fallthrough]];
		case 'c':
			civ3::push(c, argptr);
			if (has(fl_long | fl_widechar)) {
				call_pushed(c, civ3_get_short_arg, self + 0x2cc);
				civ3::push(c, c.eax);
				c.eax = buffer;
				civ3::push(c, c.eax);
				call_pushed(c, civ3_wctomb, self + 0x2d9);
				c.esp += 0xC;
				wr32(c, textlen, c.eax);
				if (s32(c.eax) < 0) wr32(c, no_output, 1);
			} else {
				call_pushed(c, civ3_get_int_arg, self + 0x307);
				c.ecx = civ3::pop(c);
				wr8(c, buffer, c.eax);
				wr32(c, textlen, 1);
			}
			c.eax = buffer;
			wr32(c, text, c.eax);
			goto output;
		case 'Z': {
			// A counted string (ANSI_STRING or UNICODE_STRING: lengths,
			// then the buffer).
			c.eax = int_arg(0x32c);
			if (c.eax && (c.ecx = rd32(c, c.eax + 4))) {
				if (has(fl_widechar)) {
					c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, c.eax))));
					c.eax >>= 1;
					wr32(c, text, c.ecx);
					wr32(c, textlen, c.eax);
					wr32(c, bufferiswide, 1);
					goto output;
				}
				wr32(c, bufferiswide, 0);
				wr32(c, text, c.ecx);
				c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(rc::rd16(c.mem, c.eax))));
				goto set_textlen;
			}
			c.eax = rd32(c, civ3::globals::__nullstring);
			wr32(c, text, c.eax);
			civ3::push(c, c.eax);
			goto text_strlen;
		}
		case 'E':
		case 'G':
			wr32(c, capexp, 1);
			set_bl(static_cast<uint8_t>(bl() + 0x20));
			[[fallthrough]];
		case 'e':
		case 'f':
		case 'g': {
			or_flags(fl_signed);
			c.edi = buffer;
			wr32(c, text, c.edi);
			if (s32(c.ecx) < s32(c.edx)) {
				wr32(c, precision, 6);
			} else if (c.ecx == c.edx && bl() == 'g') {
				wr32(c, precision, 1);
			}
			c.eax = rd32(c, argptr);
			civ3::push(c, rd32(c, capexp));
			c.eax += 8;
			wr32(c, argptr, c.eax);
			civ3::push(c, rd32(c, precision));
			c.ecx = rd32(c, c.eax - 8);
			wr32(c, dbl, c.ecx);
			c.eax = rd32(c, c.eax - 4);
			wr32(c, dbl + 4, c.eax);
			c.eax = sx8(bl());
			civ3::push(c, c.eax);
			c.eax = buffer;
			civ3::push(c, c.eax);
			c.eax = dbl;
			civ3::push(c, c.eax);
			civ3::call_indirect(c, rd32(c, tab), {}, self + 0x3b0);
			c.esi = rd32(c, flags);
			c.esp += 0x14;
			c.esi &= fl_alternate;
			if (c.esi && !rd32(c, precision)) {
				c.eax = buffer;
				civ3::push(c, c.eax);
				civ3::call_indirect(c, rd32(c, tab + 0xC), {}, self + 0x3d1);
				c.ecx = civ3::pop(c);
			}
			if (bl() == 'g' && !c.esi) {
				c.eax = buffer;
				civ3::push(c, c.eax);
				civ3::call_indirect(c, rd32(c, tab + 4), {}, self + 0x3e8);
				c.ecx = civ3::pop(c);
			}
			if (rd8(c, buffer) == '-') {
				or_flags(fl_negative);
				c.edi = buffer + 1;
				wr32(c, text, c.edi);
			}
			civ3::push(c, c.edi);
			goto text_strlen;
		}
		case 'n':
			// The characters written so far, to the int (or with h the short)
			// the argument points to; nothing is written.
			c.eax = int_arg(0x4c4);
			if (has(fl_short)) {
				c.ecx = (c.ecx & 0xFFFF0000u) | rc::rd16(c.mem, charsout);
				rc::wr16(c.mem, c.eax, static_cast<uint16_t>(c.ecx));
			} else {
				c.ecx = rd32(c, charsout);
				wr32(c, c.eax, c.ecx);
			}
			wr32(c, no_output, 1);
			goto next;
		case 'p':
			// Eight upper-case hex digits.
			wr32(c, precision, 8);
			[[fallthrough]];
		case 'X':
			wr32(c, hexadd, 7);
			goto hex;
		case 'x':
			wr32(c, hexadd, 0x27);
		hex:
			wr32(c, textlen, 0x10);
			if (has(fl_alternate)) {
				c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, hexadd);
				wr8(c, prefix, '0');
				c.eax = (c.eax & 0xFFFFFF00u) | static_cast<uint8_t>(c.eax + 0x51);
				wr32(c, prefixlen, 2);
				wr8(c, prefix + 1, c.eax);
			}
			goto number;
		case 'o':
			wr32(c, textlen, 8);
			if (has(fl_alternate)) or_flags(fl_forceoctal);
			goto number;
		case 'd':
		case 'i':
			or_flags(fl_signed);
			[[fallthrough]];
		case 'u':
			wr32(c, textlen, 10);
			goto number;
		default:
			goto output;
		}

	number: {
		// The radix is in textlen until the digits are made.
		if (has(fl_i64)) {
			civ3::push(c, argptr);
			call_pushed(c, civ3_get_int64_arg, self + 0x4ff);
			c.ecx = civ3::pop(c);
		} else if (has(fl_short)) {
			const bool is_signed = has(fl_signed);
			civ3::push(c, argptr);
			call_pushed(c, civ3_get_int_arg, self + (is_signed ? 0x517 : 0x523));
			c.ecx = civ3::pop(c);
			c.eax = is_signed ? static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(c.eax)))
			                  : c.eax & 0xFFFF;
			c.edx = s32(c.eax) < 0 ? 0xFFFFFFFFu : 0;
		} else if (has(fl_signed)) {
			c.eax = int_arg(0x538);
			c.edx = s32(c.eax) < 0 ? 0xFFFFFFFFu : 0;
		} else {
			c.eax = int_arg(0x540);
			c.edx = 0;
		}
		uint64_t v = c.eax | uint64_t{c.edx} << 32;
		if (has(fl_signed) && static_cast<int64_t>(v) < 0) {
			v = 0 - v;
			c.eax = static_cast<uint32_t>(v);
			c.edx = static_cast<uint32_t>(v >> 32);
			or_flags(fl_negative);
		}
		c.esi = static_cast<uint32_t>(v);
		c.edi = static_cast<uint32_t>(v >> 32);
		if (!has(fl_i64)) c.edi = 0;
		if (s32(rd32(c, precision)) < 0) {
			wr32(c, precision, 1);
		} else {
			wr32(c, flags, rd32(c, flags) & ~fl_leadzero);
		}
		c.eax = c.esi | c.edi;
		if (!c.eax) wr32(c, prefixlen, 0);
		c.eax = buffer_end;
		wr32(c, text, c.eax);
		// The digits from the last, at least `precision` of them.
		for (;;) {
			c.eax = rd32(c, precision);
			wr32(c, precision, c.eax - 1);
			if (s32(c.eax) <= 0) {
				c.eax = c.esi | c.edi;
				if (!c.eax) break;
			}
			c.eax = rd32(c, textlen);
			c.edx = s32(c.eax) < 0 ? 0xFFFFFFFFu : 0;
			wr32(c, radix, c.eax);
			wr32(c, radix + 4, c.edx);
			civ3::call(c, civ3__aullrem, {c.esi, c.edi, c.eax, c.edx}, self + 0x5b7);
			c.ebx = c.eax + '0';
			civ3::call(c, civ3__aulldiv, {c.esi, c.edi, rd32(c, radix), rd32(c, radix + 4)}, self + 0x5c9);
			c.esi = c.eax;
			c.edi = c.edx;
			if (s32(c.ebx) > '9') c.ebx += rd32(c, hexadd);
			c.eax = rd32(c, text);
			wr32(c, text, c.eax - 1);
			wr8(c, c.eax, c.ebx);
		}
		c.eax = buffer_end - rd32(c, text);
		wr32(c, text, rd32(c, text) + 1);
		wr32(c, textlen, c.eax);
		if (!has(fl_forceoctal)) goto output;
		c.ecx = rd32(c, text);
		if (rd8(c, c.ecx) == '0' && c.eax) goto output;
		wr32(c, text, rd32(c, text) - 1);
		c.eax++;
		c.ecx = rd32(c, text);
		wr8(c, c.ecx, '0');
		goto set_textlen;
	}

	text_strlen:
		call_pushed(c, civ3_strlen, self + 0x405);
		c.ecx = civ3::pop(c);
	set_textlen:
		wr32(c, textlen, c.eax);
	output:
		if (!rd32(c, no_output)) {
			c.ebx = rd32(c, flags);
			if (c.ebx & fl_signed) {
				uint8_t sign = 0;
				if (c.ebx & fl_negative) sign = '-';
				else if (c.ebx & fl_sign) sign = '+';
				else if (c.ebx & fl_signsp) sign = ' ';
				if (sign) {
					wr8(c, prefix, sign);
					wr32(c, prefixlen, 1);
				}
			}
			c.esi = rd32(c, fldwidth) - rd32(c, prefixlen) - rd32(c, textlen);
			if (!(c.ebx & (fl_left | fl_leadzero))) pad(' ', c.esi, 0x65f);
			c.eax = prefix;
			write(c.eax, rd32(c, prefixlen), 0x675);
			if (c.ebx & fl_leadzero && !(c.ebx & fl_left)) pad('0', c.esi, 0x691);
			if (rd32(c, bufferiswide) && s32(rd32(c, textlen)) > 0) {
				// Each wide character as the multibyte one wctomb makes of it.
				c.eax = rd32(c, textlen);
				c.ebx = rd32(c, text);
				c.edi = c.eax - 1;
				for (;;) {
					c.eax = (c.eax & 0xFFFF0000u) | rc::rd16(c.mem, c.ebx);
					c.ebx++;
					civ3::push(c, c.eax);
					c.eax = mbchar;
					civ3::push(c, c.eax);
					c.ebx++;
					call_pushed(c, civ3_wctomb, self + 0x6b8);
					c.ecx = civ3::pop(c);
					c.ecx = civ3::pop(c);
					if (s32(c.eax) <= 0) break;
					c.ecx = charsout;
					civ3::call(c, civ3_write_string, {mbchar, c.eax, rd32(c, stream), c.ecx}, self + 0x6cf);
					c.eax = c.edi--;
					if (!c.eax) break;
				}
			} else {
				write(rd32(c, text), rd32(c, textlen), 0x6ed);
			}
			if (rd32(c, flags) & fl_left) pad(' ', c.esi, 0x705);
		}
	next:
		c.edi = rd32(c, format_slot);
		set_bl(rd8(c, c.edi));
		c.edi++;
		wr32(c, format_slot, c.edi);
		if (!bl()) break;
	}
done:
	c.eax = rd32(c, charsout);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}
