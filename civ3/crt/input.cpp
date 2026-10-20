// The C runtime's formatted input (MSVC 6's input.c and the scanf family):
// _input, the engine behind sscanf and fscanf, with its helpers.
//
// The format is MSVC 6's: white space matching any white space, '*' to
// suppress the assignment, a width, the sizes h, l, L, w, I64, N and F, and
// the conversions c C d i o u x X p e E f g G n s S and [ ] (with ranges and
// ^), anything else after '%' matched as itself. Floating point goes
// through _cfltcvt_tab's _fassign (__strgtold12, ld12.cpp), never the
// host's strtod. Characters are read from the stream with _inc (which
// fills the buffer as getc does) and pushed back with _un_inc, so a string
// stream (sscanf's FILE on the stack, _IOREAD | _IOSTRG with the string's
// length) and a file stream (fscanf, under the stream's lock) behave alike.
// It runs in the C locale (c_locale.h): white space, digits and hex digits
// by the ctype table, which the original consults directly when
// __mb_cur_max is 1, and lead bytes, which the C locale has none of.
//
// Like the rest of the runtime's hand-written functions these keep the
// originals' frames and registers (override.h, civ3::push): the scan set's
// bitmap and the buffer a floating-point number is collected in stay in
// _input's frame.

#include "c_locale.h"

CIV3_HAND_WRITTEN(_input);
CIV3_HAND_WRITTEN(_inc);
CIV3_HAND_WRITTEN(_un_inc);
CIV3_HAND_WRITTEN(_whiteout);
CIV3_HAND_WRITTEN(_hextodec);
CIV3_HAND_WRITTEN(isspace);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(mbtowc);
CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(_allshl);
CIV3_HAND_WRITTEN(_allmul);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(_ungetc_lk);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

uint32_t push_pop(rc::Cpu& c, uint32_t v) {
	civ3::push(c, v);
	return civ3::pop(c);
}

void call_pushed(rc::Cpu& c, rc::HostFn fn, uint32_t ret) { civ3::call(c, fn, {}, ret); }

constexpr uint32_t eof = 0xFFFFFFFFu;

// The ctype table's bits of a character (an int, EOF too), as the C
// locale's paths read them: the low byte of its entry, and eax holds it.
uint32_t ctype_low(rc::Cpu& c, uint32_t ch, uint32_t mask) {
	c.eax = rd32(c, civ3::globals::_pctype);
	c.eax = rd8(c, c.eax + 2 * ch) & mask;
	return c.eax;
}

// The same by the other path's registers: ecx the table, eax the byte as
// an index, then its bits.
uint32_t ctype_ecx(rc::Cpu& c, uint8_t ch, uint32_t mask) {
	c.ecx = rd32(c, civ3::globals::_pctype);
	c.eax = rd8(c, c.ecx + 2 * uint32_t{ch}) & mask;
	return c.eax;
}

// Whether the table marks a byte as a lead byte (_LEADBYTE, 0x8000), which
// the C locale's never does; ecx holds the table.
bool lead_byte(rc::Cpu& c, uint8_t ch) {
	c.ecx = rd32(c, civ3::globals::_pctype);
	c.eax = ch;
	return rd8(c, c.ecx + 2 * c.eax + 1) & 0x80;
}

} // namespace

// sscanf(string, format, ...): a FILE on the stack over the string, read
// (_IOREAD | _IOSTRG) for its length.
CIV3_CDECL(sscanf) {
	constexpr uint32_t self = civ3::entries::sscanf;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x20;
	const uint32_t file = c.ebp - 0x20;
	c.eax = rd32(c, c.ebp + 8);
	wr32(c, file + 0xC, 0x49);
	civ3::push(c, c.eax);
	wr32(c, file + 8, c.eax);
	wr32(c, file, c.eax);
	call_pushed(c, civ3_strlen, self + 0x1c);
	wr32(c, file + 4, c.eax);
	c.eax = c.ebp + 0x10;
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, c.ebp + 0xC));
	c.eax = file;
	civ3::push(c, c.eax);
	call_pushed(c, civ3__input, self + 0x2f);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// fscanf(stream, format, ...), under the stream's lock.
CIV3_CDECL(fscanf) {
	constexpr uint32_t self = civ3::entries::fscanf;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.esi);
	// The lock's argument stays on the stack under _input's.
	civ3::push(c, rd32(c, c.ebp + 8));
	call_pushed(c, civ3__lock_file, self + 0xc);
	c.eax = c.ebp + 0x10;
	civ3::push(c, c.eax);
	civ3::push(c, rd32(c, c.ebp + 0xC));
	civ3::push(c, rd32(c, c.ebp + 8));
	call_pushed(c, civ3__input, self + 0x1b);
	civ3::push(c, rd32(c, c.ebp + 8));
	c.esi = c.eax;
	call_pushed(c, civ3__unlock_file, self + 0x25);
	c.esp += 0x14;
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// A hex digit's value plus '0' (letters folded to upper case), which the
// caller subtracts '0' from.
CIV3_CDECL(_hextodec) {
	const uint32_t ch = A(0);
	civ3::push(c, c.esi);
	c.esi = ch;
	if (!ctype_low(c, c.esi, civ3::crt::digit)) c.esi = (c.esi & ~0x20u) - 7;
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	return c.eax;
}

// The next character of the stream, getc's: from its buffer, else
// _filbuf's (EOF at the end).
CIV3_CDECL(_inc) {
	constexpr uint32_t self = civ3::entries::_inc;
	c.edx = A(0);
	wr32(c, c.edx + 4, rd32(c, c.edx + 4) - 1);
	if (s32(rd32(c, c.edx + 4)) >= 0) {
		c.ecx = rd32(c, c.edx);
		c.eax = rd8(c, c.ecx);
		c.ecx++;
		wr32(c, c.edx, c.ecx);
		return c.eax;
	}
	c.eax = civ3::call(c, civ3__filbuf, {c.edx}, self + 0x18);
	civ3::pop_ecx(c);
	return c.eax;
}

// Pushes a character back (not EOF).
CIV3_CDECL(_un_inc) {
	constexpr uint32_t self = civ3::entries::_un_inc;
	const uint32_t ch = A(0), stream = A(1);
	if (ch != eof) {
		c.eax = civ3::call(c, civ3__ungetc_lk, {ch, stream}, self + 0x14);
		c.ecx = rd32(c, c.esp - 4);
	}
	return c.eax;
}

// Reads characters, counting them in *counter, until one that is not white
// space, which it returns.
CIV3_CDECL(_whiteout) {
	constexpr uint32_t self = civ3::entries::_whiteout;
	const uint32_t counter = A(0), stream = A(1);
	civ3::push(c, c.esi);
	c.esi = counter;
	civ3::push(c, c.edi);
	do {
		civ3::push(c, stream);
		wr32(c, c.esi, rd32(c, c.esi) + 1);
		call_pushed(c, civ3__inc, self + 0x11);
		c.edi = c.eax;
		civ3::push(c, c.edi);
		call_pushed(c, civ3_isspace, self + 0x19);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
	} while (c.eax);
	c.eax = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return c.eax;
}

// The engine: reads `stream` by `format`, assigning through the pointers of
// the va_list `arglist`; returns the fields assigned, or EOF when the input
// ended before any conversion matched.
CIV3_CDECL(_input) {
	constexpr uint32_t self = civ3::entries::_input;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x1C4;
	const uint32_t ebp = c.ebp;
	// The frame: a floating-point field's text, the scan set's bitmap, the
	// va_list's place before the argument was taken, the bytes of a
	// multibyte character and its wide one, and the conversion's state.
	const uint32_t floatstring = ebp - 0x1C4, table = ebp - 0x64, arglist_before = ebp - 0x44, wchar = ebp - 0x3E,
	               comchr = ebp - 0x3C, mbchar = ebp - 0x38, prevchar = ebp - 0x35, count = ebp - 0x34,
	               start = ebp - 0x30, pointer = ebp - 0x2C, num64 = ebp - 0x28, widthset = ebp - 0x20,
	               started = ebp - 0x1C, reject = ebp - 0x18, negative = ebp - 0x17, widechar = ebp - 0x16,
	               match = ebp - 0x15, ch = ebp - 0x14, done_flag = ebp - 0xF, suppress = ebp - 0xE,
	               longone = ebp - 0xD, width = ebp - 0xC, wide = ebp - 5, charcount = ebp - 4;
	// The I64 counter shares its place with the start of a string field.
	const uint32_t integer64 = start;
	const uint32_t stream_slot = ebp + 8, format_slot = ebp + 0xC, arglist = ebp + 0x10;
	const uint32_t tab = civ3::globals::_cfltcvt_tab;
	const auto stream = [&] { return rd32(c, stream_slot); };
	const auto inc8 = [&](uint32_t a, int d) { wr8(c, a, static_cast<uint8_t>(rd8(c, a) + d)); };
	const auto add32 = [&](uint32_t a, uint32_t d) { wr32(c, a, rd32(c, a) + d); };
	// _inc(stream) with its pop ecx: the next character, counted.
	const auto next = [&](uint32_t ret) {
		add32(charcount, 1);
		c.eax = civ3::call(c, civ3__inc, {stream()}, self + ret);
		civ3::pop_ecx(c);
		return c.eax;
	};
	// _un_inc(ch, stream) with its two pops.
	const auto unget = [&](uint32_t v, uint32_t ret) {
		add32(charcount, 0xFFFFFFFFu);
		civ3::call(c, civ3__un_inc, {v, stream()}, self + ret);
		c.ecx = rd32(c, c.esp - 4);
	};
	// The next character into ebx and ch.
	const auto next_ebx = [&](uint32_t ret) {
		c.ebx = next(ret);
		wr32(c, ch, c.ebx);
	};
	// width-- reaching 0, by the original's `mov eax, width; dec width;
	// test eax, eax`.
	const auto width_left = [&] {
		c.eax = rd32(c, width);
		wr32(c, width, c.eax - 1);
		return c.eax != 0;
	};

	wr8(c, match, 0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rd32(c, format_slot);
	c.ebx = 0;
	civ3::push(c, c.edi);
	c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, c.esi);
	wr32(c, charcount, c.ebx);
	wr32(c, count, c.ebx);
	if (!(c.eax & 0xFF)) goto finish;
	c.edi = stream();
	goto directive;

next_directive:
	c.edi = stream();
	c.ebx = 0;
directive:
	if (ctype_ecx(c, static_cast<uint8_t>(c.eax), civ3::crt::space)) {
		// White space in the format: any white space in the input.
		const uint32_t s = c.esp;
		add32(charcount, 0xFFFFFFFFu);
		civ3::push(c, c.edi);
		civ3::push(c, c.edi);
		c.eax = charcount;
		civ3::push(c, c.eax);
		call_pushed(c, civ3__whiteout, self + 0x68);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		civ3::push(c, c.eax);
		call_pushed(c, civ3__un_inc, self + 0x70);
		c.eax = rd8(c, c.esi + 1);
		c.esi++;
		civ3::push(c, c.eax);
		call_pushed(c, civ3_isspace, self + 0x7b);
		c.esp = s;
		while (c.eax) {
			c.eax = rd8(c, c.esi + 1);
			c.esi++;
			civ3::push(c, c.eax);
			call_pushed(c, civ3_isspace, self + 0x8d);
			c.ecx = civ3::pop(c);
		}
	}
	if (rd8(c, c.esi) != '%') {
		// An ordinary character: the next of the input must be it (both
		// bytes of a lead byte's).
		add32(charcount, 1);
		c.ebx = civ3::call(c, civ3__inc, {c.edi}, self + 0x97b);
		c.eax = c.ebx;
		civ3::pop_ecx(c);
		c.eax = rd8(c, c.esi);
		c.esi++;
		wr32(c, ch, c.ebx);
		wr32(c, format_slot, c.esi);
		if (c.eax != c.ebx) {
			add32(charcount, 0xFFFFFFFFu);
			civ3::call(c, civ3__un_inc, {c.ebx, c.edi}, self + 0x9eb);
			c.ecx = rd32(c, c.esp - 4);
			goto error_return;
		}
		if (lead_byte(c, static_cast<uint8_t>(c.ebx))) {
			add32(charcount, 1);
			c.eax = civ3::call(c, civ3__inc, {c.edi}, self + 0x9a5);
			civ3::pop_ecx(c);
			c.ecx = rd8(c, c.esi);
			c.esi++;
			wr32(c, format_slot, c.esi);
			if (c.ecx != c.eax) {
				const uint32_t s = c.esp;
				add32(charcount, 0xFFFFFFFFu);
				civ3::push(c, c.edi);
				civ3::push(c, c.eax);
				call_pushed(c, civ3__un_inc, self + 0x9f9);
				add32(charcount, 0xFFFFFFFFu);
				civ3::push(c, c.edi);
				civ3::push(c, c.ebx);
				call_pushed(c, civ3__un_inc, self + 0xa03);
				c.esp = s;
				goto error_return;
			}
			add32(charcount, 0xFFFFFFFFu);
		}
		goto directive_done;
	}

	// A conversion: its flags, width and size.
	wr8(c, prevchar, 0);
	wr8(c, reject, 0);
	wr8(c, negative, 0);
	wr8(c, suppress, 0);
	wr8(c, done_flag, 0);
	wr8(c, widechar, 0);
	c.edi = 0;
	wr8(c, wide, 0);
	wr32(c, started, c.ebx);
	wr32(c, widthset, c.ebx);
	wr32(c, width, c.ebx);
	wr8(c, longone, 1);
	wr32(c, integer64, c.ebx);
	do {
		c.ebx = rd8(c, c.esi + 1);
		c.esi++;
		if (ctype_ecx(c, static_cast<uint8_t>(c.ebx), civ3::crt::digit)) {
			c.eax = rd32(c, width);
			add32(widthset, 1);
			c.eax = c.ebx + c.eax * 10 - '0';
			wr32(c, width, c.eax);
			continue;
		}
		switch (c.ebx) {
		case 'N':
		case 'F':
			break;
		case '*': inc8(suppress, 1); break;
		case 'L': inc8(longone, 1); break;
		case 'I':
			if (rd8(c, c.esi + 1) == '6' && rd8(c, c.esi + 2) == '4') {
				c.eax = c.esi + 2;
				add32(integer64, 1);
				wr32(c, num64, 0);
				wr32(c, num64 + 4, 0);
				c.esi = c.eax;
				break;
			}
			if (rd8(c, c.esi + 1) == '6') c.eax = c.esi + 2;
			inc8(done_flag, 1);
			break;
		case 'l':
			inc8(longone, 1);
			inc8(wide, 1);
			break;
		case 'w': inc8(wide, 1); break;
		case 'h':
			inc8(longone, -1);
			inc8(wide, -1);
			break;
		default: inc8(done_flag, 1); break;
		}
	} while (!rd8(c, done_flag));
	wr32(c, format_slot, c.esi);
	if (!rd8(c, suppress)) {
		c.eax = rd32(c, arglist);
		wr32(c, arglist_before, c.eax);
		c.eax += 4;
		wr32(c, arglist, c.eax);
		c.eax = rd32(c, c.eax - 4);
		wr32(c, pointer, c.eax);
	}
	wr8(c, done_flag, 0);
	if (!rd8(c, wide)) {
		c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, c.esi);
		const uint8_t al = static_cast<uint8_t>(c.eax);
		wr8(c, wide, al == 'S' || al == 'C' ? 1 : 0xFF);
	}
	c.ebx = rd32(c, format_slot);
	c.esi = rd8(c, c.ebx) | 0x20;
	wr32(c, comchr, c.esi);
	if (c.esi != 'n') {
		if (c.esi == 'c' || c.esi == '{') {
			add32(charcount, 1);
			c.eax = civ3::call(c, civ3__inc, {stream()}, self + 0x1e6);
		} else {
			civ3::push(c, stream());
			c.eax = charcount;
			civ3::push(c, c.eax);
			call_pushed(c, civ3__whiteout, self + 0x1d8);
			c.ecx = civ3::pop(c);
			c.esp += 4;
		}
		c.ecx = rd32(c, c.esp - 4);
		wr32(c, ch, c.eax);
	}
	c.eax = 0;
	if (rd32(c, widthset) && !rd32(c, width)) goto error_unget_ch;

	switch (c.esi) {
	case 'n':
		c.edi = rd32(c, charcount);
		if (rd8(c, suppress)) goto conversion_done;
		goto assign_integer;
	case 'c':
		if (!rd32(c, widthset)) {
			add32(width, 1);
			wr32(c, widthset, 1);
		}
		if (static_cast<int8_t>(rd8(c, wide)) > 0) wr8(c, widechar, 1);
		c.edi = civ3::globals::cbrackset;
		goto scanset_complement;
	case 's':
		if (static_cast<int8_t>(rd8(c, wide)) > 0) wr8(c, widechar, 1);
		c.edi = civ3::globals::sbrackset;
		goto scanset_complement;
	case '{':
		if (static_cast<int8_t>(rd8(c, wide)) > 0) wr8(c, widechar, 1);
		c.edi = rd32(c, format_slot) + 1;
		wr32(c, format_slot, c.edi);
		if (rd8(c, c.edi) != '^') goto scanset;
		c.eax = c.edi;
		c.edi = c.eax + 1;
		goto scanset_complement;
	case 'e':
	case 'f':
	case 'g':
		goto floating;
	case 'i':
		c.esi = push_pop(c, 'd');
		goto integer_sign;
	case 'x':
		goto integer_sign;
	case 'p':
		wr8(c, longone, 1);
		goto integer;
	case 'd':
	case 'o':
	case 'u':
		goto integer;
	default: {
		// Anything else after '%' (another '%' among them) matches itself,
		// and gives the argument it took back.
		c.eax = rd8(c, c.ebx);
		if (c.eax != rd32(c, ch)) goto error_unget_ch;
		inc8(match, -1);
		if (!rd8(c, suppress)) {
			c.eax = rd32(c, arglist_before);
			wr32(c, arglist, c.eax);
		}
		goto conversion_done;
	}
	}

floating: {
	// The field's text into floatstring, for _fassign: a sign, digits, the
	// decimal point and digits, and an exponent; at most 349 characters.
	c.ebx = rd32(c, ch);
	c.esi = floatstring;
	if (c.ebx == '-') {
		wr8(c, floatstring, c.ebx);
		c.esi = floatstring + 1;
	}
	if (c.ebx == '-' || c.ebx == '+') {
		c.edi = stream();
		add32(width, 0xFFFFFFFFu);
		next_ebx(0x28e);
	} else {
		c.edi = stream();
	}
	if (!rd32(c, widthset) || s32(rd32(c, width)) > 0x15D) wr32(c, width, 0x15D);
	const auto collect = [&](uint32_t ret) {
		add32(started, 1);
		wr8(c, c.esi, c.ebx);
		c.esi++;
		next_ebx(ret);
	};
	while (ctype_low(c, c.ebx, civ3::crt::digit) && width_left()) collect(0x2ec);
	if (rd8(c, civ3::globals::__decimal_point) == static_cast<uint8_t>(c.ebx) && width_left()) {
		next_ebx(0x30f);
		c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, civ3::globals::__decimal_point);
		wr8(c, c.esi, c.eax);
		c.esi++;
		while (ctype_low(c, c.ebx, civ3::crt::digit) && width_left()) collect(0x35a);
	}
	if (rd32(c, started) && (c.ebx == 'e' || c.ebx == 'E') && width_left()) {
		wr8(c, c.esi, 'e');
		c.esi++;
		next_ebx(0x391);
		if (c.ebx == '-' || c.ebx == '+') {
			if (c.ebx == '-') {
				wr8(c, c.esi, c.eax);
				c.esi++;
			}
			if (width_left()) {
				next_ebx(0x3be);
			} else {
				wr32(c, width, rd32(c, width) & c.eax);
			}
		}
		while (ctype_low(c, c.ebx, civ3::crt::digit) && width_left()) {
			add32(started, 1);
			wr8(c, c.esi, c.ebx);
			c.esi++;
			next_ebx(0x3be);
		}
	}
	unget(c.ebx, 0x404);
	if (!rd32(c, started)) goto error_return;
	if (rd8(c, suppress)) goto conversion_done;
	add32(count, 1);
	wr8(c, c.esi, 0);
	{
		const uint32_t s = c.esp;
		c.eax = floatstring;
		civ3::push(c, c.eax);
		c.eax = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, longone))));
		civ3::push(c, rd32(c, pointer));
		c.eax--;
		civ3::push(c, c.eax);
		civ3::call_indirect(c, rd32(c, tab + 8), {}, self + 0x436);
		c.esp = s;
	}
	goto conversion_done;
}

integer_sign:
	// %i and %x: a sign, then 0x (or for %i a leading 0, octal).
	c.ebx = rd32(c, ch);
	if (c.ebx == '-') wr8(c, negative, 1);
	if (c.ebx == '-' || c.ebx == '+') {
		add32(width, 0xFFFFFFFFu);
		if (!rd32(c, width) && rd32(c, widthset)) {
			wr8(c, done_flag, 1);
		} else {
			next_ebx(0x4f4);
		}
	}
	if (c.ebx != '0') goto digits;
	next_ebx(0x50e);
	if (static_cast<uint8_t>(c.ebx) == 'x' || static_cast<uint8_t>(c.ebx) == 'X') {
		next_ebx(0x553);
		c.esi = push_pop(c, 'x');
		goto digits;
	}
	wr32(c, started, 1);
	if (c.esi != 'x') {
		c.esi = push_pop(c, 'o');
		goto digits;
	}
	unget(c.ebx, 0x53e);
	c.ebx = push_pop(c, '0');
	wr32(c, ch, c.ebx);
	goto digits;

integer:
	// %d, %o, %u and %p: a sign, then the digits.
	c.ebx = rd32(c, ch);
	if (c.ebx == '-') wr8(c, negative, 1);
	if (c.ebx == '-' || c.ebx == '+') {
		add32(width, 0xFFFFFFFFu);
		if (!rd32(c, width) && rd32(c, widthset)) {
			wr8(c, done_flag, 1);
		} else {
			add32(charcount, 1);
			c.eax = civ3::call(c, civ3__inc, {stream()}, self + 0x742);
			civ3::pop_ecx(c);
			c.ebx = c.eax;
			wr32(c, ch, c.ebx);
		}
	}

digits:
	if (rd32(c, integer64)) {
		if (!rd8(c, done_flag)) {
			for (;;) {
				if (c.esi == 'x') {
					if (!ctype_low(c, c.ebx, civ3::crt::hex)) goto unget64;
					c.eax = rd32(c, num64);
					c.edx = rd32(c, num64 + 4);
					c.ecx = push_pop(c, 4);
					civ3::call(c, civ3__allshl, {}, self + 0x79c);
					civ3::push(c, c.ebx);
					wr32(c, num64, c.eax);
					wr32(c, num64 + 4, c.edx);
					call_pushed(c, civ3__hextodec, self + 0x7a8);
					c.ebx = c.eax;
					c.ecx = civ3::pop(c);
					wr32(c, ch, c.ebx);
				} else {
					if (!ctype_low(c, c.ebx, civ3::crt::digit)) goto unget64;
					if (c.esi == 'o') {
						if (s32(c.ebx) >= '8') goto unget64;
						c.eax = rd32(c, num64);
						c.edx = rd32(c, num64 + 4);
						c.ecx = push_pop(c, 3);
						civ3::call(c, civ3__allshl, {}, self + 0x7ec);
					} else {
						civ3::call(c, civ3__allmul, {rd32(c, num64), rd32(c, num64 + 4), 10, 0}, self + 0x7fd);
					}
					wr32(c, num64, c.eax);
					wr32(c, num64 + 4, c.edx);
				}
				add32(started, 1);
				c.eax = c.ebx - '0';
				c.edx = s32(c.eax) < 0 ? 0xFFFFFFFFu : 0;
				{
					const uint64_t v = (rd32(c, num64) | uint64_t{rd32(c, num64 + 4)} << 32) +
					                   (c.eax | uint64_t{c.edx} << 32);
					wr32(c, num64, static_cast<uint32_t>(v));
					wr32(c, num64 + 4, static_cast<uint32_t>(v >> 32));
				}
				if (rd32(c, widthset)) {
					add32(width, 0xFFFFFFFFu);
					if (!rd32(c, width)) break;
				}
				add32(charcount, 1);
				c.eax = civ3::call(c, civ3__inc, {stream()}, self + 0x826);
				c.ebx = c.eax;
				civ3::pop_ecx(c);
				wr32(c, ch, c.ebx);
				continue;
			unget64:
				add32(charcount, 0xFFFFFFFFu);
				civ3::call(c, civ3__un_inc, {c.ebx, stream()}, self + 0x83d);
				c.ecx = rd32(c, c.esp - 4);
				break;
			}
		}
		if (rd8(c, negative)) {
			c.eax = rd32(c, num64);
			c.ecx = rd32(c, num64 + 4);
			const uint64_t v = 0 - (c.eax | uint64_t{c.ecx} << 32);
			c.eax = static_cast<uint32_t>(v);
			c.ecx = static_cast<uint32_t>(v >> 32);
			wr32(c, num64, c.eax);
			wr32(c, num64 + 4, c.ecx);
		}
	} else {
		if (!rd8(c, done_flag)) {
			for (;;) {
				if (c.esi == 'x' || c.esi == 'p') {
					if (!ctype_low(c, c.ebx, civ3::crt::hex)) goto unget32;
					civ3::push(c, c.ebx);
					c.edi <<= 4;
					call_pushed(c, civ3__hextodec, self + 0x8e1);
					c.ebx = c.eax;
					c.ecx = civ3::pop(c);
					wr32(c, ch, c.ebx);
				} else {
					if (!ctype_low(c, c.ebx, civ3::crt::digit)) goto unget32;
					if (c.esi == 'o') {
						if (s32(c.ebx) >= '8') goto unget32;
						c.edi <<= 3;
					} else {
						c.edi *= 10;
					}
				}
				add32(started, 1);
				c.edi += c.ebx - '0';
				if (rd32(c, widthset)) {
					add32(width, 0xFFFFFFFFu);
					if (!rd32(c, width)) break;
				}
				add32(charcount, 1);
				c.eax = civ3::call(c, civ3__inc, {stream()}, self + 0x904);
				c.ebx = c.eax;
				civ3::pop_ecx(c);
				wr32(c, ch, c.ebx);
				continue;
			unget32:
				add32(charcount, 0xFFFFFFFFu);
				civ3::call(c, civ3__un_inc, {c.ebx, stream()}, self + 0x91b);
				c.ecx = rd32(c, c.esp - 4);
				break;
			}
		}
		if (rd8(c, negative)) c.edi = 0 - c.edi;
	}
	if (!rd32(c, started)) goto error_return;
	if (rd8(c, suppress)) goto conversion_done;
	add32(count, 1);

assign_integer:
	if (rd32(c, integer64)) {
		c.eax = rd32(c, pointer);
		c.ecx = rd32(c, num64);
		wr32(c, c.eax, c.ecx);
		c.ecx = rd32(c, num64 + 4);
		wr32(c, c.eax + 4, c.ecx);
	} else {
		c.eax = rd32(c, pointer);
		if (rd8(c, longone)) {
			wr32(c, c.eax, c.edi);
		} else {
			rc::wr16(c.mem, c.eax, static_cast<uint16_t>(c.edi));
		}
	}
	goto conversion_done;

scanset_complement:
	wr8(c, reject, 0xFF);
scanset: {
	// The scan set's bitmap, from the set's characters and ranges (a '-'
	// between two characters, either way round); a ']' first is one of
	// them in a %[ set.
	civ3::call(c, civ3_memset, {table, 0, 0x20}, self + 0x57d);
	uint8_t dl;
	if (rd32(c, comchr) == '{' && rd8(c, c.edi) == ']') {
		dl = ']';
		c.edi++;
		wr8(c, table + (']' >> 3), 1 << (']' & 7));
	} else {
		dl = rd8(c, prevchar);
	}
	c.edx = (c.edx & 0xFFFFFF00u) | dl;
	const auto set_bit = [&](uint32_t b) {
		c.ecx = b & 7;
		c.eax = b >> 3;
		c.ebx = (c.ebx & 0xFFFFFF00u) | static_cast<uint8_t>(1u << c.ecx);
		c.eax = ebp + c.eax - 0x64;
		wr8(c, c.eax, rd8(c, c.eax) | static_cast<uint8_t>(c.ebx));
	};
	for (;;) {
		c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, c.edi);
		const uint8_t al = static_cast<uint8_t>(c.eax);
		if (al == ']') break;
		c.edi++;
		const uint8_t cl = rd8(c, c.edi);
		if (al == '-' && static_cast<uint8_t>(c.edx) && cl != ']') {
			c.ecx = (c.ecx & 0xFFFFFF00u) | cl;
			c.edi++;
			uint8_t lo = static_cast<uint8_t>(c.edx), hi = cl;
			if (lo >= cl) {
				hi = lo;
				lo = cl;
			}
			c.eax = (c.eax & 0xFFFFFF00u) | hi;
			c.edx = (c.edx & 0xFFFFFF00u) | lo;
			if (lo <= hi) {
				c.edx = lo;
				c.esi = hi - lo + 1;
				do {
					set_bit(c.edx);
					c.edx++;
				} while (--c.esi);
			}
			c.edx &= 0xFFFFFF00u;
			continue;
		}
		c.ecx = al;
		c.edx = (c.edx & 0xFFFFFF00u) | al;
		set_bit(c.ecx);
	}
}
	if (!rd8(c, c.edi)) goto error_return;
	if (rd32(c, comchr) == '{') wr32(c, format_slot, c.edi);
	c.edi = stream();
	c.esi = rd32(c, pointer);
	add32(charcount, 0xFFFFFFFFu);
	civ3::push(c, c.edi);
	civ3::push(c, rd32(c, ch));
	wr32(c, start, c.esi);
	call_pushed(c, civ3__un_inc, self + 0x623);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	for (;;) {
		if (rd32(c, widthset) && !width_left()) goto string_end;
		add32(charcount, 1);
		c.eax = civ3::call(c, civ3__inc, {c.edi}, self + 0x642);
		civ3::pop_ecx(c);
		wr32(c, ch, c.eax);
		if (c.eax == eof) break;
		// In the set when its bit, xored with reject, is set.
		c.ecx = c.eax;
		c.edx = push_pop(c, 1);
		c.ecx &= 7;
		c.ebx = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, reject))));
		c.edx <<= c.ecx;
		c.ecx = static_cast<uint32_t>(s32(c.eax) >> 3);
		c.ecx = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rd8(c, ebp + c.ecx - 0x64))));
		c.ecx ^= c.ebx;
		if (!(c.ecx & c.edx)) break;
		if (rd8(c, suppress)) {
			add32(start, 1);
			continue;
		}
		if (rd8(c, widechar)) {
			wr8(c, mbchar, c.eax);
			if (lead_byte(c, static_cast<uint8_t>(c.eax))) {
				add32(charcount, 1);
				c.eax = civ3::call(c, civ3__inc, {c.edi}, self + 0x691);
				civ3::pop_ecx(c);
				wr8(c, mbchar + 1, c.eax);
			}
			civ3::call(c, civ3_mbtowc, {wchar, mbchar, rd32(c, civ3::globals::__mb_cur_max)}, self + 0x6a8);
			c.eax = (c.eax & 0xFFFF0000u) | rc::rd16(c.mem, wchar);
			rc::wr16(c.mem, c.esi, static_cast<uint16_t>(c.eax));
			c.esi += 2;
		} else {
			wr8(c, c.esi, c.eax);
			c.esi++;
		}
		wr32(c, pointer, c.esi);
	}
	add32(charcount, 0xFFFFFFFFu);
	civ3::call(c, civ3__un_inc, {c.eax, c.edi}, self + 0x6d3);
	c.ecx = rd32(c, c.esp - 4);
string_end:
	if (rd32(c, start) == c.esi) goto error_return;
	if (rd8(c, suppress)) goto conversion_done;
	add32(count, 1);
	if (rd32(c, comchr) == 'c') goto conversion_done;
	c.eax = rd32(c, pointer);
	if (rd8(c, widechar)) {
		rc::wr16(c.mem, c.eax, 0);
	} else {
		wr8(c, c.eax, 0);
	}

conversion_done:
	inc8(match, 1);
	add32(format_slot, 1);
	c.esi = rd32(c, format_slot);
directive_done:
	if (rd32(c, ch) == eof) {
		// At the end of the input only a %n can follow.
		if (rd8(c, c.esi) != '%') goto result;
		c.eax = rd32(c, format_slot);
		if (rd8(c, c.eax + 1) != 'n') goto result;
		c.esi = c.eax;
	}
	c.eax = (c.eax & 0xFFFFFF00u) | rd8(c, c.esi);
	if (c.eax & 0xFF) goto next_directive;
	goto finish;

error_unget_ch:
	add32(charcount, 0xFFFFFFFFu);
	civ3::call(c, civ3__un_inc, {rd32(c, ch), stream()}, self + 0x9eb);
	c.ecx = rd32(c, c.esp - 4);
error_return:
finish:
	if (rd32(c, ch) != eof) {
		c.eax = rd32(c, count);
		goto out;
	}
result:
	c.eax = rd32(c, count);
	if (!c.eax && !rd8(c, match)) c.eax = eof;
out:
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}
