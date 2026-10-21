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
// These functions leave below the stack only what later code reads of the
// originals' frames (tools/recomp/data/kept.json), and call where the
// originals call, as later code reads their callees' frames too; what the
// callees read or write through pointers stays in guest memory at the
// originals' places (sscanf's FILE, and in _input's frame the text of a
// floating-point field, the scan set's bitmap, a multibyte character and
// its wide one, and the count of characters read).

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

using namespace civ3::crt;

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr uint32_t eof = 0xFFFFFFFFu;

// Whether the table marks a byte as a lead byte (_LEADBYTE, 0x8000), which
// the C locale's never does.
bool lead_byte(const rc::Cpu& c, uint32_t ch) { return ctype(c, ch & 0xFF) & 0x8000; }

} // namespace

// sscanf(string, format, ...): a FILE on the stack over the string, read
// (_IOREAD | _IOSTRG) for its length, where the original's ebp frame has
// it. The original leaves strlen's argument on the stack under _input's.
CIV3_CDECL(sscanf) {
	const uint32_t string = A(0), file = c.esp - 0x24;
	wr32(c, file + 0xC, 0x49);
	wr32(c, file + 8, string);
	wr32(c, file, string);
	wr32(c, file + 4, civ3::call_at(c, 0x24, civ3_strlen, {string}));
	return civ3::call_at(c, 0x28, civ3__input, {file, A(1), c.esp + 0xC});
}

// fscanf(stream, format, ...), under the stream's lock. The original's ebp
// frame saves esi, and leaves its callees' arguments on the stack until it
// returns; _unlock saves its ebp where later code reads it.
CIV3_CDECL(fscanf) {
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4);
	civ3::call_at(c, 8, civ3__lock_file, {A(0)});
	const uint32_t r = civ3::call_at(c, 0xC, civ3__input, {A(0), A(1), c.esp + 0xC});
	civ3::call_at(c, 0x18, civ3__unlock_file, {A(0)});
	return r;
}

// A hex digit's value plus '0' (letters folded to upper case), which the
// caller subtracts '0' from.
CIV3_CDECL(_hextodec) {
	const uint32_t ch = A(0);
	return ctype_byte(c, ch) & digit ? ch : (ch & ~0x20u) - 7;
}

// The next character of the stream, getc's: from its buffer, else
// _filbuf's (EOF at the end).
CIV3_CDECL(_inc) {
	const uint32_t stream = A(0);
	const uint32_t left = rd32(c, stream + 4) - 1;
	wr32(c, stream + 4, left);
	if (s32(left) < 0) return civ3::call(c, civ3__filbuf, {stream});
	const uint32_t p = rd32(c, stream);
	const uint8_t ch = rd8(c, p);
	wr32(c, stream, p + 1);
	return ch;
}

// Pushes a character back (not EOF, which leaves eax as it is).
CIV3_CDECL(_un_inc) {
	if (A(0) == eof) return c.eax;
	return civ3::call(c, civ3__ungetc_lk, {A(0), A(1)});
}

// Reads characters, counting them in *counter, until one that is not white
// space, which it returns. The original saves esi and edi, reads the stream
// from its slot for each character and leaves it on the stack under
// isspace's argument. It keeps the character in edi, which _filbuf's callees
// save where later code reads it (_read_lk).
CIV3_CDECL(_whiteout) {
	const uint32_t counter = A(0);
	const civ3::Holding edi(c, &rc::Cpu::edi, c.edi);
	for (;;) {
		wr32(c, counter, rd32(c, counter) + 1);
		const uint32_t ch = civ3::call_at(c, 8, civ3__inc, {A(1)});
		c.edi = ch;
		if (!civ3::call_at(c, 0xC, civ3_isspace, {ch})) return ch;
	}
}

// The engine: reads `stream` by `format`, assigning through the pointers of
// the va_list `arglist`; returns the fields assigned, or EOF when the input
// ended before any conversion matched.
//
// The original's ebp frame of 0x1C4 bytes holds the text of a
// floating-point field, the scan set's bitmap, a multibyte character and its
// wide one, the count of characters read (which %n gives) and the state of
// the conversion; then it saves ebx, esi and edi, and calls from below them.
// The callees reach the first ones through pointers, so they stay there; the
// rest are locals here. Later code reads some of the conversion's flags
// (GOG). Like the original, it reads the stream, the format's place and the
// va_list's from their argument slots where the original does, and writes the
// format's place there.
CIV3_CDECL(_input) {
	constexpr uint32_t depth = 0x1D4;
	const uint32_t frame = c.esp - 4;
	const uint32_t floatstring = frame - 0x1C4, table = frame - 0x64, wchar = frame - 0x3E, mbchar = frame - 0x38,
	               charcount = frame - 4;
	const uint32_t stream_slot = c.esp + 4, format_slot = c.esp + 8, arglist = c.esp + 0xC;
	const auto stream = [&] { return rd32(c, stream_slot); };
	// The callees save the original's ebp: _unlock's saved copy is read
	// later, below _filbuf's _getbuf's malloc (the heap's lock) or
	// _lock_fhandle's make_lock.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, frame);
	const auto add_count = [&](uint32_t d) { wr32(c, charcount, rd32(c, charcount) + d); };
	// _inc and _whiteout, with charcount, and with the ebx and edi the
	// original holds at them, which _filbuf's callees save where later code
	// reads them (_read_lk).
	const auto next = [&](uint32_t s, uint32_t ebx, uint32_t edi) {
		add_count(1);
		const civ3::Holding held_ebx(c, &rc::Cpu::ebx, ebx), held_edi(c, &rc::Cpu::edi, edi);
		return civ3::call_at(c, depth, civ3__inc, {s});
	};
	const auto whiteout = [&](uint32_t s, uint32_t at, uint32_t ebx, uint32_t edi) {
		const civ3::Holding held_ebx(c, &rc::Cpu::ebx, ebx), held_edi(c, &rc::Cpu::edi, edi);
		return civ3::call_at(c, at, civ3__whiteout, {charcount, s});
	};
	// _un_inc, with charcount.
	const auto unget = [&](uint32_t ch, uint32_t s) {
		add_count(0xFFFFFFFFu);
		civ3::call_at(c, depth, civ3__un_inc, {ch, s});
	};

	// The last character read, which before the first is whatever the
	// original's frame holds there.
	uint32_t ch = rd32(c, frame - 0x14);
	uint32_t count = 0;
	int8_t match = 0;
	// A conversion's state.
	uint8_t done = 0, suppress = 0, widechar = 0, negative = 0, reject = 0;
	int8_t wide = 0, longone = 0;
	uint32_t width = 0, widthset = 0, started = 0, integer64 = 0, pointer = 0, arglist_before = 0;
	bool converted = false;

	// The format's place, which the original keeps in esi.
	uint32_t fmt = rd32(c, format_slot);
	wr32(c, charcount, 0);
	uint8_t fc = rd8(c, fmt);
	if (!fc) goto finish;
	for (;;) {
		{
			const uint32_t s = stream();
			if (ctype_byte(c, fc) & space) {
				// White space in the format: any white space in the input. The
				// original leaves the stream on the stack under _whiteout's
				// arguments, where _un_inc takes it, and _un_inc's under
				// isspace's first.
				add_count(0xFFFFFFFFu);
				const uint32_t r = whiteout(s, depth + 4, 0, s);
				civ3::call_at(c, depth, civ3__un_inc, {r, s});
				bool more = civ3::call_at(c, depth + 8, civ3_isspace, {rd8(c, ++fmt)});
				while (more) more = civ3::call_at(c, depth, civ3_isspace, {rd8(c, ++fmt)});
			}
			if (rd8(c, fmt) != '%') {
				// An ordinary character: the next of the input must be it (both
				// bytes of a lead byte's).
				ch = next(s, 0, s);
				const uint32_t f = rd8(c, fmt++);
				wr32(c, format_slot, fmt);
				if (f != ch) {
					unget(ch, s);
					goto finish;
				}
				if (lead_byte(c, ch)) {
					const uint32_t second = next(s, ch, s);
					const uint32_t f2 = rd8(c, fmt++);
					wr32(c, format_slot, fmt);
					if (f2 != second) {
						// The original leaves the first _un_inc's arguments on
						// the stack under the second's.
						unget(second, s);
						add_count(0xFFFFFFFFu);
						civ3::call_at(c, depth + 8, civ3__un_inc, {ch, s});
						goto finish;
					}
					add_count(0xFFFFFFFFu);
				}
				goto directive_done;
			}
		}

		{
			// A conversion: its flags, width and size.
			converted = true;
			reject = negative = suppress = done = widechar = 0;
			wide = 0;
			longone = 1;
			uint32_t number = 0;
			uint64_t num64 = 0;
			started = widthset = width = integer64 = 0;
			do {
				const uint32_t b = rd8(c, ++fmt);
				if (ctype_byte(c, b) & digit) {
					++widthset;
					width = width * 10 + b - '0';
					continue;
				}
				switch (b) {
				case 'N':
				case 'F':
					break;
				case '*': ++suppress; break;
				case 'L': ++longone; break;
				case 'I':
					if (rd8(c, fmt + 1) == '6' && rd8(c, fmt + 2) == '4') {
						++integer64;
						num64 = 0;
						fmt += 2;
					} else {
						++done;
					}
					break;
				case 'l':
					++longone;
					++wide;
					break;
				case 'w': ++wide; break;
				case 'h':
					--longone;
					--wide;
					break;
				default: ++done; break;
				}
			} while (!done);
			wr32(c, format_slot, fmt);
			if (!suppress) {
				arglist_before = rd32(c, arglist);
				wr32(c, arglist, arglist_before + 4);
				pointer = rd32(c, arglist_before);
			}
			done = 0;
			if (!wide) wide = rd8(c, fmt) == 'S' || rd8(c, fmt) == 'C' ? 1 : -1;

			// The conversion, in lower case. All but %c, %[ and %n skip white
			// space first.
			const uint32_t conv_at = rd32(c, format_slot);
			uint32_t comchr = rd8(c, conv_at) | 0x20;
			if (comchr != 'n') {
				if (comchr == 'c' || comchr == '{') {
					ch = next(stream(), conv_at, 0);
				} else {
					ch = whiteout(stream(), depth, conv_at, 0);
				}
			}
			if (widthset && !width) goto error_unget_ch;

			uint32_t set;
			switch (comchr) {
			case 'n':
				number = rd32(c, charcount);
				if (suppress) goto conversion_done;
				goto assign_integer;
			case 'c':
				if (!widthset) {
					++width;
					widthset = 1;
				}
				if (wide > 0) widechar = 1;
				set = civ3::globals::cbrackset;
				goto scanset_complement;
			case 's':
				if (wide > 0) widechar = 1;
				set = civ3::globals::sbrackset;
				goto scanset_complement;
			case '{':
				if (wide > 0) widechar = 1;
				set = rd32(c, format_slot) + 1;
				wr32(c, format_slot, set);
				if (rd8(c, set) != '^') goto scanset;
				++set;
				goto scanset_complement;
			case 'e':
			case 'f':
			case 'g':
				goto floating;
			case 'i':
				comchr = 'd';
				goto integer_prefix;
			case 'x':
				goto integer_prefix;
			case 'p':
				longone = 1;
				goto integer;
			case 'd':
			case 'o':
			case 'u':
				goto integer;
			default:
				// Anything else after '%' (another '%' among them) matches
				// itself, and gives the argument it took back.
				if (rd8(c, conv_at) != ch) goto error_unget_ch;
				--match;
				if (!suppress) wr32(c, arglist, arglist_before);
				goto conversion_done;
			}

		floating: {
			// The field's text into floatstring, for _fassign: a sign, digits,
			// the decimal point and digits, and an exponent; at most 349
			// characters.
			const uint32_t s = stream();
			uint32_t out = floatstring;
			if (ch == '-') wr8(c, out++, '-');
			if (ch == '-' || ch == '+') {
				--width;
				ch = next(s, ch, s);
			}
			if (!widthset || s32(width) > 0x15D) width = 0x15D;
			const auto width_left = [&] { return width-- != 0; };
			const auto take_digits = [&] {
				while (ctype_byte(c, ch) & digit && width_left()) {
					++started;
					wr8(c, out++, ch);
					ch = next(s, ch, s);
				}
			};
			take_digits();
			if (rd8(c, civ3::globals::__decimal_point) == static_cast<uint8_t>(ch) && width_left()) {
				ch = next(s, ch, s);
				wr8(c, out++, rd8(c, civ3::globals::__decimal_point));
				take_digits();
			}
			if (started && (ch == 'e' || ch == 'E') && width_left()) {
				wr8(c, out++, 'e');
				ch = next(s, ch, s);
				if (ch == '-' || ch == '+') {
					if (ch == '-') wr8(c, out++, '-');
					if (width_left()) {
						ch = next(s, ch, s);
					} else {
						width = 0;
					}
				}
				take_digits();
			}
			unget(ch, s);
			if (!started) goto finish;
			if (suppress) goto conversion_done;
			++count;
			wr8(c, out, 0);
			civ3::call_indirect_at(c, depth, rd32(c, civ3::globals::_cfltcvt_tab + 8),
			                       {static_cast<uint32_t>(longone - 1), pointer, floatstring});
			goto conversion_done;
		}

		integer_prefix:
			// %i and %x: a sign, then 0x (or for %i a leading 0, octal).
			if (ch == '-') negative = 1;
			if (ch == '-' || ch == '+') {
				if (!--width && widthset) {
					done = 1;
				} else {
					ch = next(stream(), ch, 0);
				}
			}
			if (ch == '0') {
				ch = next(stream(), ch, 0);
				if (static_cast<uint8_t>(ch) == 'x' || static_cast<uint8_t>(ch) == 'X') {
					ch = next(stream(), ch, 0);
					comchr = 'x';
				} else {
					started = 1;
					if (comchr != 'x') {
						comchr = 'o';
					} else {
						// The 0 of %x is a digit.
						unget(ch, stream());
						ch = '0';
					}
				}
			}
			goto digits;

		integer:
			// %d, %o, %u and %p: a sign, then the digits.
			if (ch == '-') negative = 1;
			if (ch == '-' || ch == '+') {
				if (!--width && widthset) {
					done = 1;
				} else {
					ch = next(stream(), ch, 0);
				}
			}

		digits: {
			// The digits by the radix, into 32 bits or with I64 64, wrapping;
			// the first that is not one is given back, but where the width
			// ends.
			const bool hex_digits = comchr == 'x' || (!integer64 && comchr == 'p');
			bool give_back = false;
			while (!done) {
				if (hex_digits) {
					if (!(ctype_byte(c, ch) & civ3::crt::hex)) {
						give_back = true;
						break;
					}
					if (integer64) {
						c.eax = static_cast<uint32_t>(num64);
						c.edx = static_cast<uint32_t>(num64 >> 32);
						c.ecx = 4;
						civ3::call_at(c, depth, civ3__allshl);
						num64 = c.eax | uint64_t{c.edx} << 32;
					} else {
						number <<= 4;
					}
					ch = civ3::call_at(c, depth, civ3__hextodec, {ch});
				} else {
					if (!(ctype_byte(c, ch) & digit) || (comchr == 'o' && s32(ch) >= '8')) {
						give_back = true;
						break;
					}
					if (integer64) {
						if (comchr == 'o') {
							c.eax = static_cast<uint32_t>(num64);
							c.edx = static_cast<uint32_t>(num64 >> 32);
							c.ecx = 3;
							civ3::call_at(c, depth, civ3__allshl);
						} else {
							civ3::call_at(c, depth, civ3__allmul,
							              {static_cast<uint32_t>(num64), static_cast<uint32_t>(num64 >> 32), 10, 0});
						}
						num64 = c.eax | uint64_t{c.edx} << 32;
					} else {
						number = comchr == 'o' ? number << 3 : number * 10;
					}
				}
				++started;
				if (integer64) {
					num64 += static_cast<uint64_t>(static_cast<int64_t>(s32(ch - '0')));
				} else {
					number += ch - '0';
				}
				if (widthset && !--width) break;
				ch = next(stream(), ch, integer64 ? 0 : number);
			}
			if (give_back) unget(ch, stream());
			if (negative) {
				if (integer64) {
					num64 = 0 - num64;
				} else {
					number = 0 - number;
				}
			}
			if (!started) goto finish;
			if (suppress) goto conversion_done;
			++count;
		}

		assign_integer:
			if (integer64) {
				wr32(c, pointer, static_cast<uint32_t>(num64));
				wr32(c, pointer + 4, static_cast<uint32_t>(num64 >> 32));
			} else if (longone) {
				wr32(c, pointer, number);
			} else {
				rc::wr16(c.mem, pointer, static_cast<uint16_t>(number));
			}
			goto conversion_done;

		scanset_complement:
			reject = 0xFF;
		scanset: {
			// The scan set's bitmap, from the set's characters and ranges (a
			// '-' between two characters, either way round); a ']' first is
			// one of them in a %[ set.
			civ3::call_at(c, depth, civ3_memset, {table, 0, 0x20});
			const auto set_bit = [&](uint32_t b) { wr8(c, table + (b >> 3), rd8(c, table + (b >> 3)) | 1 << (b & 7)); };
			// ebx at the field's first read: the conversion's place, its low
			// byte the bit of the set's last character.
			uint32_t at_ebx = conv_at;
			uint8_t prev = 0;
			if (comchr == '{' && rd8(c, set) == ']') {
				prev = ']';
				++set;
				set_bit(']');
			}
			for (uint8_t b; (b = rd8(c, set)) != ']';) {
				++set;
				const uint8_t to = rd8(c, set);
				if (b == '-' && prev && to != ']') {
					++set;
					const uint8_t lo = prev < to ? prev : to, hi = prev < to ? to : prev;
					for (uint32_t k = lo; k <= hi; ++k) set_bit(k);
					at_ebx = (conv_at & ~0xFFu) | 1u << (hi & 7);
					prev = 0;
				} else {
					set_bit(b);
					at_ebx = (conv_at & ~0xFFu) | 1u << (b & 7);
					prev = b;
				}
			}
			if (!rd8(c, set)) goto finish;
			if (comchr == '{') wr32(c, format_slot, set);

			// The field: characters while their bits, xored with reject, are
			// set.
			const uint32_t s = stream();
			uint32_t out = pointer, start = pointer;
			unget(ch, s);
			for (;;) {
				if (widthset && !width--) goto string_end;
				ch = next(s, at_ebx, s);
				if (ch == eof) break;
				at_ebx = static_cast<uint32_t>(static_cast<int8_t>(reject));
				const uint8_t bits = rd8(c, table + static_cast<uint32_t>(s32(ch) >> 3)) ^ reject;
				if (!(bits & 1 << (ch & 7))) break;
				if (suppress) {
					++start;
					continue;
				}
				if (widechar) {
					wr8(c, mbchar, ch);
					if (lead_byte(c, ch)) wr8(c, mbchar + 1, next(s, at_ebx, s));
					civ3::call_at(c, depth, civ3_mbtowc, {wchar, mbchar, rd32(c, civ3::globals::__mb_cur_max)});
					rc::wr16(c.mem, out, rc::rd16(c.mem, wchar));
					out += 2;
				} else {
					wr8(c, out++, ch);
				}
				pointer = out;
			}
			unget(ch, s);
		string_end:
			if (start == out) goto finish;
			if (suppress) goto conversion_done;
			++count;
			if (comchr == 'c') goto conversion_done;
			if (widechar) {
				rc::wr16(c.mem, pointer, 0);
			} else {
				wr8(c, pointer, 0);
			}
		}
		}

	conversion_done:
		++match;
		fmt = rd32(c, format_slot) + 1;
		wr32(c, format_slot, fmt);
	directive_done:
		if (ch == eof) {
			// At the end of the input only a %n can follow.
			if (rd8(c, fmt) != '%') goto result;
			fmt = rd32(c, format_slot);
			if (rd8(c, fmt + 1) != 'n') goto result;
		}
		fc = rd8(c, fmt);
		if (!fc) goto finish;
	}

error_unget_ch:
	unget(ch, stream());
finish:
	if (ch != eof) goto out;
result:
	if (!count && !match) count = eof;
out:
	if (converted) {
		// The original's prevchar, which each conversion sets to 0 and nothing
		// changes: the scan set's parse keeps its own copy in a register.
		rc::wr8(c.mem, c.esp - 0x39, 0);
		rc::wr8(c.mem, c.esp - 0x13, done);
		rc::wr8(c.mem, c.esp - 0x12, suppress);
		rc::wr8(c.mem, c.esp - 9, static_cast<uint8_t>(wide));
	}
	return count;
}
