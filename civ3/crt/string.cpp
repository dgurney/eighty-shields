// The C runtime's string and memory functions (MSVC 6, statically linked).
//
// Each keeps the original's frame and leaves ecx and edx as the original
// does, for the hand-written functions that call them and game code that
// later reads the stack (override.h, civ3::push). Where those follow from
// the result, the host's functions do the work: the originals read the
// source a dword at a time once it is aligned, so they read up to three
// bytes past a terminator, never across a page, and the host's functions
// read what they like within the same bounds. Elsewhere the code follows
// the original's loops.

#include "c_locale.h"

#include <cstring>

// The calling thread's data block (_tiddata), allocated by its first call.
CIV3_HAND_WRITTEN(_getptd);

namespace {

// The result of a comparison as the CRT's: -1, 0 or 1, comparing the bytes
// as unsigned, which the host's functions do as well.
uint32_t sign(int r) { return r < 0 ? 0xFFFFFFFFu : r > 0; }

// Writes `regs` below the return address, as the original's pushes do.
void pushed(rc::Cpu& c, std::initializer_list<uint32_t> regs) {
	uint32_t at = c.esp;
	for (const uint32_t r : regs) rc::wr32(c.mem, at -= 4, r);
}

} // namespace

// The original's loop, which leaves the string in ecx and, once it has read
// an aligned dword, that dword plus 0x7EFEFEFF in edx: hand-written callers
// keep the registers their callees leave (override.h, civ3::push), and so
// does strlen for them. A dword with a zero byte sets one of the bits of
// 0x81010100 of ~x ^ (x + 0x7EFEFEFF); a byte from 0x80 up in the top byte
// sets one too, so the bytes are looked at then.
CIV3_CDECL(strlen) {
	const uint32_t s = A(0);
	uint32_t p = s;
	c.ecx = s;
	for (; p & 3; ++p)
		if (!rc::rd8(c.mem, p)) return p - s;
	for (;; p += 4) {
		const uint32_t x = rc::rd32(c.mem, p);
		c.edx = x + 0x7EFEFEFFu;
		if (!((~x ^ c.edx) & 0x81010100u)) continue;
		for (uint32_t k = 0; k < 4; ++k)
			if (!(x >> 8 * k & 0xFF)) return p + k - s;
	}
}

// The original's loops, for hand-written callers that keep the registers and
// frames their callees leave (the time zone's, which copies 3 bytes): edi,
// and for a count, esi and ebx pushed in its frame; ecx and edx as its loops
// leave them. It copies bytes until the source is aligned, then dwords
// (found to hold no zero byte as strlen finds it, a dword with a zero byte
// stored with its bytes from the zero on cleared), then the rest by bytes,
// and pads with zero bytes, then dwords once the destination is aligned,
// then bytes. Forwards, so a destination below an overlapping source gets
// the same bytes; one above it reads what it wrote, as the original does.
CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0), src = A(1), esp = c.esp;
	uint32_t n = A(2), edx = c.edx, rest, s = src, d = dst;
	uint8_t b = 0;
	civ3::push(c, c.edi);
	if (!n) goto done;
	civ3::push(c, c.esi);
	civ3::push(c, c.ebx);
	rest = n;
	if (!(s & 3)) {
		n >>= 2;
		if (n) goto copy_dwords;
		goto copy_bytes;
	}
	for (;;) {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, d++, b);
		if (!--n) goto done;
		if (!b) goto pad;
		if (!(s & 3)) break;
	}
	rest = n;
	n >>= 2;
	if (n) goto copy_dwords;
copy_rest:
	rest &= 3;
	if (!rest) goto done;
copy_bytes:
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, d++, b);
		if (!b) goto pad_bytes_after_one;
	} while (--rest);
	goto done;
copy_dwords:
	for (;;) {
		const uint32_t x = rc::rd32(c.mem, s);
		edx = rc::rd32(c.mem, s);
		s += 4;
		if ((~x ^ (x + 0x7EFEFEFFu)) & 0x81010100u) {
			if (!(edx & 0xFF)) edx = 0;
			else if (!(edx & 0xFF00)) edx &= 0xFF;
			else if (!(edx & 0xFF0000)) edx &= 0xFFFF;
			else if (edx & 0xFF000000u) goto whole_dword;
			rc::wr32(c.mem, d, edx);
			d += 4;
			b = 0;
			if (!--n) goto pad_rest;
			goto pad_dwords;
		}
	whole_dword:
		rc::wr32(c.mem, d, edx);
		d += 4;
		if (!--n) goto copy_rest;
	}
pad:
	while (d & 3) {
		rc::wr8(c.mem, d++, b);
		if (!--n) goto done;
	}
	rest = n;
	n >>= 2;
	if (n) goto pad_dwords;
pad_bytes:
	do {
		rc::wr8(c.mem, d++, b);
	pad_bytes_after_one:;
	} while (--rest);
	goto done;
pad_dwords:
	do {
		rc::wr32(c.mem, d, 0);
		d += 4;
	} while (--n);
pad_rest:
	rest &= 3;
	if (rest) goto pad_bytes;
done:
	c.esp = esp;
	c.ecx = n;
	c.edx = edx;
	return dst;
}

namespace {

// memcpy and memmove, which are the same code in MSVC 6 (memcpy.asm): both
// copy backwards when the destination is above an overlapping source, so
// the bytes come out as the host's memmove gives them, never the host's
// memcpy, whose overlapping copies are undefined. The rest is what callers
// that keep their frames see (the file functions', the FLC decoder's): the
// original pushes ebp, edi and esi, and leaves in ecx and edx what its path
// left there. It aligns the destination (forwards its start, backwards its
// end) by copying bytes, copies the dwords, fewer than 8 of them unrolled
// (backwards with a negated count), more with `rep movsd`, which ends with ecx
// 0, and copies the last bytes; edx is the number of those. Fewer than 4
// bytes to an unaligned destination go by bytes alone, with edx 3 and ecx the
// count (forwards less 4).
uint32_t move(rc::Cpu& c) {
	const uint32_t dst = A(0), src = A(1), n = A(2);
	rc::wr32(c.mem, c.esp - 4, c.ebp);
	rc::wr32(c.mem, c.esp - 8, c.edi);
	rc::wr32(c.mem, c.esp - 12, c.esi);
	std::memmove(civ3::ptr(c, dst), civ3::ptr(c, src), n);
	const bool down = dst > src && dst < src + n;
	// The address the bytes before the dwords align: the destination going
	// forwards, the last dword of it going backwards.
	const uint32_t align = (down ? dst + n - 4 : dst) & 3;
	uint32_t rest = n;
	if (align && n < 4) {
		c.ecx = down ? n : n - 4;
		c.edx = 3;
		return dst;
	}
	if (align) rest -= down ? align : 4 - align;
	const uint32_t dwords = rest >> 2;
	c.ecx = dwords >= 8 ? 0 : down ? 0 - dwords : dwords;
	c.edx = rest & 3;
	return dst;
}

} // namespace

CIV3_CDECL(memcpy) { return move(c); }
CIV3_CDECL(memmove) { return move(c); }

// As the original, for hand-written callers that keep their frames (the FLC
// decoder's): it pushes edi unless there is nothing to fill, and leaves edx
// 0, and ecx the destination for fewer than four bytes, otherwise 0.
CIV3_CDECL(memset) {
	const uint32_t dst = A(0), n = A(2);
	std::memset(civ3::ptr(c, dst), static_cast<uint8_t>(A(1)), n);
	if (n) rc::wr32(c.mem, c.esp - 4, c.edi);
	c.ecx = n >= 4 ? 0 : dst;
	c.edx = 0;
	return dst;
}

// The original pushes ebp, edi, esi and ebx and leaves the result in ecx
// too.
CIV3_CDECL(strncmp) {
	pushed(c, {c.ebp, c.edi, c.esi, c.ebx});
	c.ecx = sign(std::strncmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)), A(2)));
	return c.ecx;
}

// The original's loop, for hand-written callers that keep the registers
// their callees leave (the time zone's): it compares a byte and a word until
// the first string is aligned, then a dword of it at a time with the
// second's bytes, and leaves the strings' positions in edx and ecx. It
// moves edx past a byte or a word before comparing it and ecx once it
// matched, and both past a dword once all of it matched.
CIV3_CDECL(strcmp) {
	c.edx = A(0);
	c.ecx = A(1);
	// Compares a byte of the first string with the second's at `at`: -1 or
	// 1 where they differ (unsigned), 0 at a common terminator.
	uint32_t r = 2;
	const auto same = [&](uint8_t a, uint32_t at) {
		const uint8_t b = rc::rd8(c.mem, at);
		if (a != b) r = a < b ? 0xFFFFFFFFu : 1;
		else if (!a) r = 0;
		return r == 2;
	};
	if (c.edx & 3) {
		if (c.edx & 1) {
			// Past a matching byte, a terminator too.
			const uint8_t a = rc::rd8(c.mem, c.edx++), b = rc::rd8(c.mem, c.ecx);
			if (a != b) return a < b ? 0xFFFFFFFFu : 1;
			++c.ecx;
			if (!a) return 0;
			if (!(c.edx & 2)) goto dwords;
		}
		const uint16_t w = rc::rd16(c.mem, c.edx);
		c.edx += 2;
		if (!same(static_cast<uint8_t>(w), c.ecx) || !same(static_cast<uint8_t>(w >> 8), c.ecx + 1)) return r;
		c.ecx += 2;
	}
dwords:
	for (;;) {
		const uint32_t x = rc::rd32(c.mem, c.edx);
		for (uint32_t k = 0; k < 3; ++k)
			if (!same(static_cast<uint8_t>(x >> 8 * k), c.ecx + k)) return r;
		const uint8_t top = static_cast<uint8_t>(x >> 24);
		if (top != rc::rd8(c.mem, c.ecx + 3)) return top < rc::rd8(c.mem, c.ecx + 3) ? 0xFFFFFFFFu : 1;
		c.ecx += 4;
		c.edx += 4;
		if (!top) return 0;
	}
}

namespace {

// Whether a dword holds a zero byte, as the originals test it: one of the
// bits of 0x81010100 of ~x ^ (x + 0x7EFEFEFF), which a byte from 0x80 up in
// the top byte sets too.
bool maybe_zero(uint32_t x) { return (~x ^ (x + 0x7EFEFEFFu)) & 0x81010100u; }

// strcat's copy, which strcpy jumps into: the string A(1) to edi, a byte at
// a time until the source is aligned, then dwords, the one with the
// terminator stored as far as it goes. Forwards, reading the source as the
// copy goes, so a destination above an overlapping source reads what it
// wrote, as in the original. ecx and edx are left as its loops leave them
// (`edx` is what the caller left there).
uint32_t copy_string(rc::Cpu& c, uint32_t edi, uint32_t edx) {
	uint32_t ecx = A(1);
	for (; ecx & 3; ++edi) {
		const uint8_t b = rc::rd8(c.mem, ecx++);
		edx = (edx & ~0xFFu) | b;
		rc::wr8(c.mem, edi, b);
		if (!b) goto done;
	}
	for (;; edi += 4) {
		edx = rc::rd32(c.mem, ecx);
		ecx += 4;
		if (!maybe_zero(edx) || edx & 0xFF000000u && edx & 0xFF0000 && edx & 0xFF00 && edx & 0xFF) {
			rc::wr32(c.mem, edi, edx);
			continue;
		}
		if (!(edx & 0xFF))
			rc::wr8(c.mem, edi, 0);
		else if (!(edx & 0xFF00))
			rc::wr16(c.mem, edi, static_cast<uint16_t>(edx));
		else if (!(edx & 0xFF0000)) {
			rc::wr16(c.mem, edi, static_cast<uint16_t>(edx));
			rc::wr8(c.mem, edi + 2, 0);
		} else
			rc::wr32(c.mem, edi, edx);
		break;
	}
done:
	c.ecx = ecx;
	c.edx = edx;
	return A(0);
}

// The address of the terminator of the string at `p`, as strcat and strncat
// find it: bytes until `p` is aligned, then dwords. It leaves in `edx` the
// last dword plus 0x7EFEFEFF, once it has read one.
uint32_t string_end(rc::Cpu& c, uint32_t p, uint32_t& edx) {
	for (; p & 3; ++p)
		if (!rc::rd8(c.mem, p)) return p;
	for (;; p += 4) {
		const uint32_t x = rc::rd32(c.mem, p);
		edx = x + 0x7EFEFEFFu;
		if (!maybe_zero(x)) continue;
		for (uint32_t k = 0; k < 4; ++k)
			if (!(x >> 8 * k & 0xFF)) return p + k;
	}
}

// strchr from its second instruction on, which strstr jumps to with the
// character in eax (zero-extended) and the string as its own first
// argument. Like strlen's, its loop compares a dword at a time: it XORs it
// with the character in every byte, so that a matching byte is a zero one,
// and looks at the bytes of a dword in which either test finds one; ecx and
// edx are left as the loops leave them. It pushes ebx, and edi and esi once
// the string is aligned. The terminator matches a character of 0.
uint32_t strchr_from(rc::Cpu& c, uint32_t ch) {
	rc::wr32(c.mem, c.esp - 4, c.ebx);
	const uint8_t b = static_cast<uint8_t>(ch);
	uint32_t p = A(0);
	for (; p & 3;) {
		const uint8_t x = rc::rd8(c.mem, p++);
		c.ecx = (c.ecx & ~0xFFu) | x;
		c.edx = p;
		if (x == b) return p - 1;
		if (!x) return 0;
	}
	rc::wr32(c.mem, c.esp - 8, c.edi);
	rc::wr32(c.mem, c.esp - 12, c.esi);
	const uint32_t all = b * 0x01010101u;
	for (;;) {
		const uint32_t x = rc::rd32(c.mem, p);
		p += 4;
		c.edx = p;
		const uint32_t y = x ^ all;
		c.ecx = (~y ^ (y + 0x7EFEFEFFu)) & 0x81010100u;
		if (!c.ecx) {
			// No match; a terminator ends the search, as does a zero top
			// byte, which the sum leaves without its top bit.
			const uint32_t z = (~x ^ (x + 0x7EFEFEFFu)) & 0x81010100u;
			if (!z) continue;
			if (z & 0x01010100u || !((x + 0x7EFEFEFFu) & 0x80000000u)) return 0;
			continue;
		}
		for (uint32_t k = 0; k < 4; ++k) {
			const uint8_t v = static_cast<uint8_t>(x >> 8 * k);
			if (v == b) return p - 4 + k;
			if (!v) return 0;
		}
	}
}

} // namespace

// The original's loops, for hand-written callers that keep the registers
// and frames their callees leave (the command line's, the time zone's): it
// pushes edi and goes on as strcat does from the end of its destination.
CIV3_CDECL(strcpy) {
	rc::wr32(c.mem, c.esp - 4, c.edi);
	return copy_string(c, A(0), c.edx);
}

// The same: it pushes edi, finds the destination's terminator and copies
// over it with strcpy's loop.
CIV3_CDECL(strcat) {
	rc::wr32(c.mem, c.esp - 4, c.edi);
	uint32_t edx = c.edx;
	const uint32_t end = string_end(c, A(0), edx);
	return copy_string(c, end, edx);
}

// At most `count` bytes of the source after the destination's string, and a
// terminator. The original pushes edi, and unless the count is 0 esi and ebx;
// it copies bytes until the source is aligned, then dwords as strcat does,
// with the count in ecx a dword at a time (its bytes beyond them in ebx),
// then the bytes left. The terminator it writes is the source's (the copy
// stops there, as far as the dword with it) or, when the count runs out
// first, a 0 of its own. Forwards, like strcat.
CIV3_CDECL(strncat) {
	const uint32_t dst = A(0), src = A(1);
	uint32_t ecx = A(2), edx = c.edx;
	rc::wr32(c.mem, c.esp - 4, c.edi);
	uint32_t d, s = src, ebx = 0;
	if (!ecx) goto done;
	rc::wr32(c.mem, c.esp - 8, c.esi);
	rc::wr32(c.mem, c.esp - 12, c.ebx);
	d = string_end(c, dst, edx);
	while (s & 3) {
		const uint8_t b = rc::rd8(c.mem, s++);
		edx = (edx & ~0xFFu) | b;
		rc::wr8(c.mem, d, b);
		if (!b) goto done;
		++d;
		if (!--ecx) goto terminate;
	}
	ebx = ecx;
	ecx >>= 2;
	for (; ecx; d += 4) {
		edx = rc::rd32(c.mem, s);
		s += 4;
		if (maybe_zero(edx) && !(edx & 0xFF000000u && edx & 0xFF0000 && edx & 0xFF00 && edx & 0xFF)) {
			if (!(edx & 0xFF))
				rc::wr8(c.mem, d, 0);
			else if (!(edx & 0xFF00))
				rc::wr16(c.mem, d, static_cast<uint16_t>(edx));
			else if (!(edx & 0xFF0000)) {
				rc::wr16(c.mem, d, static_cast<uint16_t>(edx));
				edx = 0;
				rc::wr8(c.mem, d + 2, 0);
			} else
				rc::wr32(c.mem, d, edx);
			goto done;
		}
		rc::wr32(c.mem, d, edx);
		--ecx;
	}
	for (ecx = ebx & 3; ecx; --ecx) {
		const uint8_t b = rc::rd8(c.mem, s++);
		edx = (edx & ~0xFFu) | b;
		rc::wr8(c.mem, d++, b);
		if (!b) goto done;
	}
terminate:
	rc::wr8(c.mem, d, 0);
done:
	c.ecx = ecx;
	c.edx = edx;
	return dst;
}

// The original's loop, for strstr, which shares it, and callers that keep
// their frames (strchr_from).
CIV3_CDECL(strchr) { return strchr_from(c, A(1) & 0xFF); }

// The original's search, which strchr finishes for a needle of one
// character (strstr jumps into it): for each place where the needle's first
// two characters match it compares the rest two at a time, and after a
// mismatch it goes on from the place's second character. It pushes edi, ebx
// and esi, and leaves the needle's first two bytes in dl and dh and the
// needle, as far as it has compared two at a time, in ecx. An empty needle
// matches at the start.
CIV3_CDECL(strstr) {
	const uint32_t needle = A(1);
	rc::wr32(c.mem, c.esp - 4, c.edi);
	rc::wr32(c.mem, c.esp - 8, c.ebx);
	rc::wr32(c.mem, c.esp - 12, c.esi);
	c.ecx = needle;
	const uint8_t first = rc::rd8(c.mem, needle);
	c.edx = (c.edx & ~0xFFu) | first;
	uint32_t at = A(0);
	if (!first) return at;
	const uint8_t second = rc::rd8(c.mem, needle + 1);
	c.edx = (c.edx & ~0xFF00u) | uint32_t{second} << 8;
	if (!second) return strchr_from(c, first);
	uint32_t p;
	uint8_t x;
	for (;;) {
		// A place where the first two characters match: `at` is the second.
		p = at;
		c.ecx = needle;
		x = rc::rd8(c.mem, at);
		++p;
		for (;;) {
			if (x == first) {
				x = rc::rd8(c.mem, p++);
				if (x == second) break;
				continue;
			}
			if (!x) return 0;
			x = rc::rd8(c.mem, p++);
		}
		at = p - 1;
		for (;;) {
			const uint8_t n2 = rc::rd8(c.mem, c.ecx + 2);
			if (!n2) return at - 1;
			x = rc::rd8(c.mem, p);
			p += 2;
			if (x != n2) break;
			const uint8_t n3 = rc::rd8(c.mem, c.ecx + 3);
			if (!n3) return at - 1;
			x = rc::rd8(c.mem, p - 1);
			c.ecx += 2;
			if (n3 != x) break;
		}
	}
}

// In the C locale (civ3/crt/c_locale.h), as _strnicmp: folds ASCII letters
// to lower case and compares the bytes as unsigned, giving -1, 0 or 1. The
// original pushes ebp, edi, esi and ebx, and leaves in cl what folding the
// first string's byte of the last pair that differed gave (0x20 for an
// upper-case letter, else 0).
CIV3_CDECL(_stricmp) {
	rc::wr32(c.mem, c.esp - 4, c.ebp);
	rc::wr32(c.mem, c.esp - 8, c.edi);
	rc::wr32(c.mem, c.esp - 12, c.esi);
	rc::wr32(c.mem, c.esp - 16, c.ebx);
	uint32_t a = A(0), b = A(1);
	uint8_t cl = static_cast<uint8_t>(c.ecx);
	const auto fold = [&](uint8_t v) {
		cl = static_cast<uint8_t>(v - 'A') < 26 ? 0x20 : 0;
		return static_cast<uint8_t>(v + cl);
	};
	uint32_t r = 0;
	for (;;) {
		const uint8_t y = rc::rd8(c.mem, b++), x = rc::rd8(c.mem, a++);
		if (x == y) {
			if (!y) break;
			continue;
		}
		const uint8_t fy = fold(y), fx = fold(x);
		if (fx != fy) {
			r = fx < fy ? 0xFFFFFFFFu : 1;
			break;
		}
	}
	c.ecx = (c.ecx & ~0xFFu) | cl;
	return r;
}

// The original pushes ebp and edi and searches backwards with `std; repne
// scasb` from the terminator, with a count of the length plus one, and ends
// with `cld`: the direction flag is clear on return, as on entry. The count
// it leaves in ecx is the index of the character it found, or 0.
CIV3_CDECL(strrchr) {
	pushed(c, {c.ebp, c.edi});
	const char* s = civ3::ptr(c, A(0));
	const char* p = std::strrchr(s, static_cast<char>(A(1)));
	c.ecx = p ? static_cast<uint32_t>(p - s) : 0;
	return p ? civ3::addr(c, p) : 0;
}

// The original's loops: it pushes ebx, and edi once there are whole dwords
// to search. It compares bytes until the buffer is aligned, then dwords
// xored with the byte in each of their bytes (found to hold a zero byte as
// strlen finds it, and then looked at byte by byte), then the rest by
// bytes. ecx holds the last byte or bytes it compared, xored with the byte,
// and edx the position past them.
CIV3_CDECL(memchr) {
	const uint32_t ch = A(1) & 0xFF;
	uint32_t n = A(2);
	pushed(c, {c.ebx});
	if (!n) return 0;
	c.edx = A(0);
	// Compares the byte at edx and moves past it.
	const auto byte_found = [&] {
		c.ecx = (c.ecx & ~0xFFu) | (rc::rd8(c.mem, c.edx++) ^ ch);
		return !(c.ecx & 0xFF);
	};
	for (; c.edx & 3; --n) {
		if (byte_found()) return c.edx - 1;
		if (n == 1) return 0;
	}
	if (n >= 4) {
		rc::wr32(c.mem, c.esp - 8, c.edi);
		const uint32_t pattern = ch * 0x01010101u;
		for (n -= 4;; n -= 4) {
			const uint32_t x = rc::rd32(c.mem, c.edx) ^ pattern;
			c.edx += 4;
			c.ecx = (~x ^ (x + 0x7EFEFEFFu)) & 0x81010100u;
			if (c.ecx) {
				c.ecx = rc::rd32(c.mem, c.edx - 4) ^ ch;
				if (!(c.ecx & 0xFF)) return c.edx - 4;
				c.ecx ^= ch << 8;
				if (!(c.ecx & 0xFF00)) return c.edx - 3;
				c.ecx = (c.ecx >> 16) ^ ch;
				if (!(c.ecx & 0xFF)) return c.edx - 2;
				c.ecx ^= ch << 8;
				if (!(c.ecx & 0xFF00)) return c.edx - 1;
			}
			if (n < 4) break;
		}
	}
	for (; n; --n)
		if (byte_found()) return c.edx - 1;
	return 0;
}

// The original pushes ebp and esi, then the 32 bytes of a bitmap of the
// characters of the set, which stays in its frame. It leaves the set's
// terminator in edx and the result in ecx too.
CIV3_CDECL(strcspn) {
	const uint32_t s = A(0), set = A(1), bitmap = c.esp - 0x28;
	pushed(c, {c.ebp, c.esi, 0, 0, 0, 0, 0, 0, 0, 0});
	for (c.edx = set; const uint8_t ch = rc::rd8(c.mem, c.edx); ++c.edx)
		rc::wr8(c.mem, bitmap + ch / 8, rc::rd8(c.mem, bitmap + ch / 8) | 1 << ch % 8);
	c.ecx = static_cast<uint32_t>(std::strcspn(civ3::ptr(c, s), civ3::ptr(c, set)));
	return c.ecx;
}

// Counts 16-bit units, which the original reads two bytes at a time at any
// alignment. It leaves the string in ecx and, once it has read past the
// first unit, the terminator in dx.
CIV3_CDECL(wcslen) {
	const uint32_t s = A(0);
	uint32_t n = 0;
	while (rc::rd16(c.mem, s + 2 * n)) ++n;
	c.ecx = s;
	if (n) c.edx &= 0xFFFF0000u;
	return n;
}

// In the C locale (civ3/crt/c_locale.h): ASCII letters only, and like the
// original it writes only those. Returns the string. The original pushes
// ebp, ecx twice (two locals, the second of which it clears), esi and edi,
// and leaves the terminator in edx and the last character in cl.
CIV3_CDECL(_strupr) {
	const uint32_t s = A(0);
	pushed(c, {c.ebp, c.ecx, 0, c.esi, c.edi});
	for (c.edx = s; const uint8_t ch = rc::rd8(c.mem, c.edx); ++c.edx) {
		const uint8_t u = static_cast<uint8_t>(civ3::crt::to_upper(ch));
		if (u != ch) rc::wr8(c.mem, c.edx, u);
		c.ecx = (c.ecx & ~0xFFu) | u;
	}
	return s;
}

// In the C locale (civ3/crt/c_locale.h): folds ASCII letters to lower case
// and compares the bytes as unsigned, giving -1, 0 or 1. The original
// pushes ebp, edi, esi and ebx, leaves the result in ecx too and, for a
// count, the case difference 0x20 in dh.
CIV3_CDECL(_strnicmp) {
	const uint8_t* a = civ3::ptr<uint8_t>(c, A(0));
	const uint8_t* b = civ3::ptr<uint8_t>(c, A(1));
	const uint32_t n = A(2);
	pushed(c, {c.ebp, c.edi, c.esi, c.ebx});
	c.ecx = 0;
	if (n) c.edx = (c.edx & 0xFFFF00FFu) | 0x2000;
	for (uint32_t k = 0; k < n; ++k) {
		const uint32_t x = civ3::crt::to_lower(a[k]), y = civ3::crt::to_lower(b[k]);
		if (x != y) {
			c.ecx = x < y ? 0xFFFFFFFFu : 1;
			break;
		}
		if (!x) break;
	}
	return c.ecx;
}

namespace {

constexpr uint32_t token = 0x18; // strtok's position, in the thread's data block

} // namespace

// The position in the string stays where the original keeps it, in the
// thread's data block, so that each thread tokenizes its own string. The
// original's loops: it marks the delimiters, and the terminator, in a bitmap
// of 32 bytes in its frame, skips the characters it marks, then looks for
// the next one, whose byte of the bitmap it leaves in ecx, with the new
// position in edx.
CIV3_CDECL(strtok) {
	constexpr uint32_t self = civ3::entries::strtok;
	const uint32_t string = A(0), delims = A(1), esp = c.esp, ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t bitmap = c.ebp - 0x20;
	c.esp = bitmap;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = delims;
	civ3::push(c, c.edi);
	const uint32_t ptd = civ3::call(c, civ3__getptd, {}, self + 0x11);
	// The original keeps the block in its argument slot of the delimiters,
	// which the caller sees, and gets 8 and 7 into ecx and edi with
	// `push n; pop r`.
	rc::wr32(c.mem, c.ebp + 0xc, ptd);
	rc::wr32(c.mem, c.esp - 4, 7);
	for (uint32_t k = 0; k < 0x20; k += 4) rc::wr32(c.mem, bitmap + k, 0);
	// Whether the bitmap marks `ch`, whose byte of it it leaves in ecx. The
	// original gets 1 into a register with `push 1; pop r` first.
	const auto marked = [&](uint8_t ch) {
		rc::wr32(c.mem, c.esp - 4, 1);
		c.ecx = rc::rd8(c.mem, bitmap + ch / 8);
		return c.ecx >> ch % 8 & 1;
	};
	uint8_t ch;
	do {
		ch = rc::rd8(c.mem, c.esi++);
		rc::wr8(c.mem, bitmap + ch / 8, rc::rd8(c.mem, bitmap + ch / 8) | 1 << ch % 8);
	} while (ch);
	c.edx = string ? string : rc::rd32(c.mem, ptd + token);
	while (marked(ch = rc::rd8(c.mem, c.edx)) && ch) ++c.edx;
	const uint32_t start = c.edx;
	for (; (ch = rc::rd8(c.mem, c.edx)); ++c.edx) {
		if (marked(ch)) {
			rc::wr8(c.mem, c.edx++, 0);
			break;
		}
	}
	rc::wr32(c.mem, ptd + token, c.edx);
	c.ebx = ebx;
	c.esi = esi;
	c.edi = edi;
	c.ebp = ebp;
	c.esp = esp;
	return start == c.edx ? 0 : start;
}
