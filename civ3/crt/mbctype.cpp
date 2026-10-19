// The C runtime's code page tables (MSVC 6, multithreaded): _setmbcp and its
// helpers, which __initmbctable runs at startup for the ANSI code page, the
// lead-byte tests on the tables, and the two multibyte string functions the
// runtime itself calls, _mbschr and _mbsnbicoll.
//
// _setmbcp fills _mbctype (each byte's lead-byte and case flags), the case
// map, __mbcodepage, __ismbcodepage, __mblcid and __mbulinfo: from the
// runtime's own table of the four East Asian code pages it knows, from
// GetCPInfo for any other, and with no lead bytes for a single-byte one.
// What it finds depends on the code page Windows (the HLE) reports. Nothing
// in the game calls _setmbcp other than __initmbctable.
//
// Like the rest of the runtime these keep the original's frames and
// registers (civ3::push in civ3/include/civ3/override.h): they run at
// startup, among the first code the game runs, and setSBUpLow's locals are
// 0x514 bytes of the stack that later code finds there.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(strchr);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(getSystemCP);
CIV3_HAND_WRITTEN(CPtoLCID);
CIV3_HAND_WRITTEN(setSBCS);
CIV3_HAND_WRITTEN(setSBUpLow);
CIV3_HAND_WRITTEN(_setmbcp);
CIV3_HAND_WRITTEN(_ismbbtype);
CIV3_HAND_WRITTEN(__crtLCMapStringA);
CIV3_HAND_WRITTEN(__crtGetStringTypeA);
CIV3_HAND_WRITTEN(__crtCompareStringA);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint16_t rd16(const rc::Cpu& c, uint32_t a) { return rc::rd16(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void set_low_byte(uint32_t& r, uint8_t v) { r = (r & 0xFFFFFF00u) | v; }
void set_low_word(uint32_t& r, uint16_t v) { r = (r & 0xFFFF0000u) | v; }

// What the original's `push n; pop reg` leaves below esp, besides the
// register.
uint32_t push_pop(rc::Cpu& c, uint32_t v) {
	wr32(c, c.esp - 4, v);
	return v;
}

// Pushes cdecl arguments right to left, for a call whose arguments stay on
// the stack under the next call's.
void push_args(rc::Cpu& c, std::initializer_list<uint32_t> args) {
	for (auto it = args.end(); it != args.begin();) civ3::push(c, *--it);
}

// The C runtime's lock of the code page tables, _MB_CP_LOCK.
constexpr uint32_t mb_cp_lock = 0x19;
// _setmbcp's pseudo code pages: the OEM's, the ANSI one and the locale's.
constexpr uint32_t mb_cp_oem = 0xFFFFFFFEu, mb_cp_ansi = 0xFFFFFFFDu, mb_cp_locale = 0xFFFFFFFCu;
// _mbctype's flags: _M1 (a lead byte) and _M2 (a trail byte), _SBUP and
// _SBLOW (a single-byte upper- or lower-case letter).
constexpr uint8_t m1 = 4, m2 = 8, sbup = 0x10, sblow = 0x20;
// __rgcpinfo: five entries of the code page, its __mbulinfo (three dwords)
// and four ranges of up to four byte pairs each, which end at a pair of 0.
constexpr uint32_t cpinfo_entries = 5, cpinfo_size = 0x30, cpinfo_mbulinfo = 4, cpinfo_ranges = 0x10,
                   cpinfo_range_count = 4, cpinfo_range_size = 8;
// GetCPInfo's CPINFO: MaxCharSize, DefaultChar[2] and LeadByte[12].
constexpr uint32_t cp_max_char_size = 0, cp_lead_byte = 6;
// _mbctype and _mbcasemap have an entry for each byte, _mbctype after EOF's.
constexpr uint32_t bytes = 0x100;

} // namespace

// Whether the byte c is a lead byte of the code page: _ismbbtype(c, 0, _M1).
CIV3_CDECL(_ismbblead) {
	const uint32_t ch = A(0);
	civ3::push(c, m1);
	civ3::push(c, 0);
	civ3::push(c, ch);
	civ3::call(c, civ3__ismbbtype, {}, civ3::entries::_ismbblead + 0xd);
	c.esp += 0xc;
	return c.eax;
}

// 1 if the byte (the low byte of c) has a flag of bmask in _mbctype, or
// (with cmask) a class of cmask in the ctype table, else 0. bmask is a byte
// in cl.
CIV3_CDECL(_ismbbtype) {
	const uint32_t ch = A(0) & 0xFF, cmask = A(1);
	set_low_byte(c.ecx, static_cast<uint8_t>(A(2)));
	if (rd8(c, civ3::globals::_mbctype + 1 + ch) & static_cast<uint8_t>(c.ecx)) return push_pop(c, 1);
	const uint32_t r = cmask ? rd16(c, civ3::globals::_ctype + 2 + 2 * ch) & cmask : 0;
	return r ? push_pop(c, 1) : 0;
}

// The code page _setmbcp means: Windows' OEM or ANSI code page for
// _MB_CP_OEM and _MB_CP_ANSI, which it tail-jumps to, the locale's for
// _MB_CP_LOCALE, any other as it is. fSystemSet says whether it was one of
// those.
CIV3_CDECL(getSystemCP) {
	const uint32_t cp = c.eax = A(0);
	wr32(c, civ3::globals::fSystemSet, 0);
	if (cp == mb_cp_oem || cp == mb_cp_ansi) {
		wr32(c, civ3::globals::fSystemSet, 1);
		// The import returns to getSystemCP's caller.
		const uint32_t esp = c.esp;
		rc::call_indirect(c, rd32(c, cp == mb_cp_oem ? civ3::imports::GetOEMCP : civ3::imports::GetACP));
		c.esp = esp;
		return c.eax;
	}
	if (cp == mb_cp_locale) {
		c.eax = rd32(c, civ3::globals::__lc_codepage);
		wr32(c, civ3::globals::fSystemSet, 1);
	}
	return c.eax;
}

// The locale of the East Asian code pages: Japanese, Simplified Chinese,
// Korean and Traditional Chinese; 0 for any other.
CIV3_CDECL(CPtoLCID) {
	switch (A(0)) {
	case 932: return 0x411;
	case 936: return 0x804;
	case 949: return 0x412;
	case 950: return 0x404;
	default: return 0;
	}
}

// The single-byte code page of no code page: no flags, no case map
// information, no locale.
CIV3_CDECL(setSBCS) {
	civ3::push(c, c.edi);
	c.ecx = push_pop(c, bytes / 4);
	std::memset(civ3::ptr(c, civ3::globals::_mbctype), 0, bytes + 1);
	c.ecx = 0;
	c.eax = 0;
	wr32(c, civ3::globals::__mbcodepage, 0);
	wr32(c, civ3::globals::__ismbcodepage, 0);
	wr32(c, civ3::globals::__mblcid, 0);
	std::memset(civ3::ptr(c, civ3::globals::__mbulinfo), 0, 12);
	c.edi = civ3::pop(c);
	return c.eax;
}

// The case flags and case map of the code page's single-byte characters: by
// GetStringTypeA, LCMapStringA's lower and upper case of every byte (lead
// bytes as spaces) where GetCPInfo knows the code page, else of ASCII.
CIV3_CDECL(setSBUpLow) {
	constexpr uint32_t self = civ3::entries::setSBUpLow;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x514;
	const uint32_t types = c.ebp - 0x514, upper = c.ebp - 0x314, lower = c.ebp - 0x214, chars = c.ebp - 0x114,
	               info = c.ebp - 0x14;
	c.eax = info;
	civ3::push(c, c.esi);
	c.eax = civ3::call_import(c, civ3::imports::GetCPInfo, {rd32(c, civ3::globals::__mbcodepage), info}, self + 0x1a);
	if (c.eax == 1) {
		c.esi = bytes;
		for (c.eax = 0; c.eax < c.esi; ++c.eax) wr8(c, chars + c.eax, static_cast<uint8_t>(c.eax));
		set_low_byte(c.eax, rd8(c, info + cp_lead_byte));
		wr8(c, chars, ' ');
		if (static_cast<uint8_t>(c.eax)) {
			civ3::push(c, c.ebx);
			civ3::push(c, c.edi);
			c.edx = info + cp_lead_byte + 1;
			do {
				c.ecx = rd8(c, c.edx);
				c.eax &= 0xFF;
				if (c.eax <= c.ecx) {
					// rep stosd and rep stosb of spaces over the range.
					c.ecx = c.ecx - c.eax + 1;
					c.edi = chars + c.eax;
					c.eax = 0x20202020u;
					c.ebx = c.ecx;
					std::memset(civ3::ptr(c, c.edi), ' ', c.ecx);
					c.edi += c.ecx;
					c.ecx = 0;
				}
				c.edx += 2;
				set_low_byte(c.eax, rd8(c, c.edx - 1));
			} while (static_cast<uint8_t>(c.eax));
			c.edi = civ3::pop(c);
			c.ebx = civ3::pop(c);
		}
		const uint32_t cp = rd32(c, civ3::globals::__mbcodepage), lcid = rd32(c, civ3::globals::__mblcid);
		// The three calls' arguments stay on the stack until all are made.
		// eax holds the bytes' address at each call.
		push_args(c, {1, chars, c.esi, types, cp, lcid, 0});
		c.eax = chars;
		civ3::call(c, civ3___crtGetStringTypeA, {}, self + 0x9f);
		push_args(c, {lcid, c.esi, chars, c.esi, lower, c.esi, cp, 0});
		c.eax = chars;
		civ3::call(c, civ3___crtLCMapStringA, {}, self + 0xc3);
		push_args(c, {lcid, 0x200, chars, c.esi, upper, c.esi, cp, 0});
		c.eax = chars;
		civ3::call(c, civ3___crtLCMapStringA, {}, self + 0xeb);
		c.esp += 0x5c;
		c.ecx = types;
		for (c.eax = 0; c.eax < c.esi; ++c.eax, c.ecx += 2) {
			set_low_word(c.edx, rd16(c, c.ecx));
			if (c.edx & 1) {
				wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | sbup);
				set_low_byte(c.edx, rd8(c, lower + c.eax));
				wr8(c, civ3::globals::_mbcasemap + c.eax, static_cast<uint8_t>(c.edx));
			} else if (c.edx & 2) {
				wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | sblow);
				set_low_byte(c.edx, rd8(c, upper + c.eax));
				wr8(c, civ3::globals::_mbcasemap + c.eax, static_cast<uint8_t>(c.edx));
			} else {
				wr8(c, civ3::globals::_mbcasemap + c.eax, 0);
			}
		}
	} else {
		c.esi = bytes;
		for (c.eax = 0; c.eax < c.esi; ++c.eax) {
			if (c.eax >= 'A' && c.eax <= 'Z') {
				wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | sbup);
				set_low_byte(c.ecx, static_cast<uint8_t>(c.eax + 0x20));
				wr8(c, civ3::globals::_mbcasemap + c.eax, static_cast<uint8_t>(c.ecx));
			} else if (c.eax >= 'a' && c.eax <= 'z') {
				wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | sblow);
				set_low_byte(c.ecx, static_cast<uint8_t>(c.eax - 0x20));
				wr8(c, civ3::globals::_mbcasemap + c.eax, static_cast<uint8_t>(c.ecx));
			} else {
				wr8(c, civ3::globals::_mbcasemap + c.eax, 0);
			}
		}
	}
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// Sets up the tables for the code page cp (or _MB_CP_OEM, _MB_CP_ANSI,
// _MB_CP_LOCALE): 0, or -1 for a code page GetCPInfo does not know, unless
// it was Windows' own, which gets the single-byte tables. cp's argument slot
// gets the code page it meant.
CIV3_CDECL(_setmbcp) {
	constexpr uint32_t self = civ3::entries::_setmbcp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x18;
	const uint32_t cp_at = c.ebp + 8, info = c.ebp - 0x18, range = c.ebp - 4;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	civ3::push(c, mb_cp_lock);
	civ3::call(c, civ3__lock, {}, self + 0x10);
	civ3::push(c, rd32(c, cp_at));
	c.ebx = civ3::call(c, civ3_getSystemCP, {}, self + 0x18);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	wr32(c, cp_at, c.ebx);
	// setSBUpLow, after the tables are set, and the result 0.
	const auto up_low = [&] {
		civ3::call(c, civ3_setSBUpLow, {}, self + 0x196);
		c.esi = 0;
	};
	if (c.ebx == rd32(c, civ3::globals::__mbcodepage)) {
		c.esi = 0;
	} else if (c.ebx == 0) {
		civ3::call(c, civ3_setSBCS, {}, self + 0x191);
		up_low();
	} else {
		c.edx = 0;
		c.eax = civ3::globals::__rgcpinfo;
		for (; c.eax < civ3::globals::__rgcpinfo + cpinfo_entries * cpinfo_size; c.eax += cpinfo_size, ++c.edx)
			if (rd32(c, c.eax) == c.ebx) break;
		if (c.eax < civ3::globals::__rgcpinfo + cpinfo_entries * cpinfo_size) {
			// One of the runtime's own: its ranges of each kind, with their
			// flags from __rgctypeflag.
			wr32(c, range, 0);
			c.ecx = push_pop(c, bytes / 4);
			c.eax = 0;
			c.esi = c.edx * 3 * 16;
			std::memset(civ3::ptr(c, civ3::globals::_mbctype), 0, bytes + 1);
			c.edi = civ3::globals::_mbctype + bytes + 1;
			c.ecx = 0;
			c.ebx = c.esi + civ3::globals::__rgcpinfo + cpinfo_ranges;
			do {
				c.ecx = c.ebx;
				while (rd8(c, c.ecx)) {
					set_low_byte(c.edx, rd8(c, c.ecx + 1));
					if (!static_cast<uint8_t>(c.edx)) break;
					c.eax = rd8(c, c.ecx);
					c.edi = static_cast<uint8_t>(c.edx);
					if (c.eax <= c.edi) {
						c.edx = rd32(c, range);
						set_low_byte(c.edx, rd8(c, c.edx + civ3::globals::__rgctypeflag));
						do {
							wr8(c, civ3::globals::_mbctype + 1 + c.eax,
							    rd8(c, civ3::globals::_mbctype + 1 + c.eax) | static_cast<uint8_t>(c.edx));
							++c.eax;
						} while (c.eax <= c.edi);
					}
					c.ecx += 2;
				}
				wr32(c, range, rd32(c, range) + 1);
				c.ebx += cpinfo_range_size;
			} while (rd32(c, range) < cpinfo_range_count);
			c.eax = rd32(c, cp_at);
			wr32(c, civ3::globals::__ismbcodepage, 1);
			civ3::push(c, c.eax);
			wr32(c, civ3::globals::__mbcodepage, c.eax);
			c.eax = civ3::call(c, civ3_CPtoLCID, {}, self + 0x129);
			c.esi = c.esi + civ3::globals::__rgcpinfo + cpinfo_mbulinfo;
			c.edi = civ3::globals::__mbulinfo;
			for (int k = 0; k < 3; ++k, c.esi += 4, c.edi += 4) wr32(c, c.edi, rd32(c, c.esi));
			c.ecx = civ3::pop(c);
			wr32(c, civ3::globals::__mblcid, c.eax);
			up_low();
		} else {
			c.eax = info;
			c.eax = civ3::call_import(c, civ3::imports::GetCPInfo, {c.ebx, info}, self + 0x57);
			c.esi = push_pop(c, 1);
			if (c.eax == c.esi) {
				c.ecx = push_pop(c, bytes / 4);
				wr32(c, civ3::globals::__mblcid, 0);
				c.eax = 0;
				std::memset(civ3::ptr(c, civ3::globals::_mbctype), 0, bytes + 1);
				c.edi = civ3::globals::_mbctype + bytes + 1;
				c.ecx = 0;
				wr32(c, civ3::globals::__mbcodepage, c.ebx);
				if (rd32(c, info + cp_max_char_size) > c.esi) {
					// The lead bytes' ranges, then every byte from 1 to 0xFE
					// may trail.
					if (rd8(c, info + cp_lead_byte)) {
						c.ecx = info + cp_lead_byte + 1;
						for (;;) {
							set_low_byte(c.edx, rd8(c, c.ecx));
							if (!static_cast<uint8_t>(c.edx)) break;
							c.eax = rd8(c, c.ecx - 1);
							c.edx &= 0xFF;
							for (; c.eax <= c.edx; ++c.eax)
								wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | m1);
							c.ecx += 2;
							if (!rd8(c, c.ecx - 1)) break;
						}
					}
					for (c.eax = c.esi; c.eax < 0xFF; ++c.eax)
						wr8(c, civ3::globals::_mbctype + 1 + c.eax, rd8(c, civ3::globals::_mbctype + 1 + c.eax) | m2);
					civ3::push(c, c.ebx);
					c.eax = civ3::call(c, civ3_CPtoLCID, {}, self + 0x162);
					c.ecx = civ3::pop(c);
					wr32(c, civ3::globals::__mblcid, c.eax);
					wr32(c, civ3::globals::__ismbcodepage, c.esi);
				} else {
					wr32(c, civ3::globals::__ismbcodepage, 0);
				}
				c.eax = 0;
				std::memset(civ3::ptr(c, civ3::globals::__mbulinfo), 0, 12);
				c.edi = civ3::globals::__mbulinfo + 12;
				up_low();
			} else if (rd32(c, civ3::globals::fSystemSet)) {
				civ3::call(c, civ3_setSBCS, {}, self + 0x191);
				up_low();
			} else {
				c.esi = 0xFFFFFFFFu;
			}
		}
	}
	civ3::push(c, mb_cp_lock);
	civ3::call(c, civ3__unlock, {}, self + 0x1a5);
	c.ecx = civ3::pop(c);
	c.eax = c.esi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The code page tables for the ANSI code page, once: the C runtime's
// initialiser (in __xi), and the command line's and the environment's first
// use.
CIV3_CDECL(__initmbctable) {
	if (!rd32(c, civ3::globals::__mbctype_initialized)) {
		civ3::call(c, civ3__setmbcp, {mb_cp_ansi}, civ3::entries::__initmbctable + 0x10);
		civ3::pop_ecx(c);
		wr32(c, civ3::globals::__mbctype_initialized, 1);
	}
	return c.eax;
}

// The first occurrence of the character c in the string s (a double-byte
// one as lead << 8 | trail), its terminator for c 0, or null; strchr's
// where the code page has no lead bytes. A lead byte before the terminator
// ends the search with null.
CIV3_CDECL(_mbschr) {
	constexpr uint32_t self = civ3::entries::_mbschr;
	const uint32_t s = A(0), ch = A(1);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const bool mb = rd32(c, civ3::globals::__ismbcodepage);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	const auto done = [&](uint32_t r) {
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		c.ebp = civ3::pop(c);
		return r;
	};
	if (!mb) {
		const uint32_t r = civ3::call(c, civ3_strchr, {s, ch}, self + 0x19);
		civ3::pop_ecx(c);
		return done(r);
	}
	civ3::push(c, mb_cp_lock);
	civ3::call(c, civ3__lock, {}, self + 0x24);
	c.esi = s;
	c.ecx = civ3::pop(c);
	const auto unlock = [&](uint32_t ret) {
		civ3::push(c, mb_cp_lock);
		civ3::call(c, civ3__unlock, {}, self + ret);
	};
	for (;;) {
		set_low_word(c.ebx, rd8(c, c.esi));
		if (!static_cast<uint16_t>(c.ebx)) break;
		c.eax = static_cast<uint8_t>(c.ebx);
		if (rd8(c, civ3::globals::_mbctype + 1 + c.eax) & m1) {
			set_low_byte(c.eax, rd8(c, c.esi + 1));
			++c.esi;
			if (!static_cast<uint8_t>(c.eax)) {
				unlock(0x69);
				c.ecx = civ3::pop(c);
				return done(0);
			}
			c.ecx = static_cast<uint16_t>(c.ebx) << 8 | static_cast<uint8_t>(c.eax);
			c.eax &= 0xFF;
			if (ch == c.ecx) {
				unlock(0x75);
				c.ecx = civ3::pop(c);
				return done(c.esi - 1);
			}
		} else {
			c.eax = static_cast<uint16_t>(c.ebx);
			if (ch == c.eax) break;
		}
		++c.esi;
	}
	unlock(0x82);
	c.eax = ch;
	c.ecx = civ3::pop(c);
	c.ecx = static_cast<uint16_t>(c.ebx);
	return done(c.eax == c.ecx ? c.esi : 0);
}

// Compares the first n bytes of s1 and s2 without case, by the locale of the
// code page: below 0, 0 or above 0, or INT_MAX when the comparison fails.
CIV3_CDECL(_mbsnbicoll) {
	const uint32_t s1 = A(0), s2 = A(1), n = A(2);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	uint32_t r = 0;
	if (n) {
		// NORM_IGNORECASE.
		push_args(c, {rd32(c, civ3::globals::__mblcid), 1, s1, n, s2, n, rd32(c, civ3::globals::__mbcodepage)});
		r = civ3::call(c, civ3___crtCompareStringA, {}, civ3::entries::_mbsnbicoll + 0x2c);
		c.esp += 0x1c;
		r = r ? r - 2 : 0x7FFFFFFFu;
	}
	c.ebp = civ3::pop(c);
	return r;
}
