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
// Later code reads nothing these leave below the stack or in ecx and edx
// (tools/recomp/data/kept.json), but they make their calls where the
// originals do, below their frames, as later code reads what their callees
// leave there: setSBUpLow's locals, whose addresses its calls take, are
// 0x514 bytes of the stack, and they run at startup, among the first code
// the game runs.

#include "civ3/override.h"

#include <cstring>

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
// GetCPInfo's CPINFO: MaxCharSize, DefaultChar[2] and LeadByte[12], pairs of
// bytes that end at one of 0.
constexpr uint32_t cp_max_char_size = 0, cp_lead_byte = 6;
// _mbctype and _mbcasemap have an entry for each byte, _mbctype after EOF's.
constexpr uint32_t bytes = 0x100;

// The byte's entry of _mbctype.
uint32_t mbctype(uint32_t b) { return civ3::globals::_mbctype + 1 + b; }
void set_flags(rc::Cpu& c, uint32_t b, uint8_t f) { wr8(c, mbctype(b), rd8(c, mbctype(b)) | f); }

// The single-byte tables' start: no flags, as the originals clear _mbctype
// (with EOF's entry) with `rep stosd` and a `stosb`.
void clear_mbctype(rc::Cpu& c) { std::memset(civ3::ptr(c, civ3::globals::_mbctype), 0, bytes + 1); }

// _unlock of the tables at `depth` below the entry esp of a function with an
// ebp frame: _unlock saves ebp where later code reads it.
void unlock_at(rc::Cpu& c, uint32_t depth) {
	const uint32_t ebp = c.ebp;
	c.ebp = c.esp - 4;
	civ3::call_at(c, depth, civ3__unlock, {mb_cp_lock});
	c.ebp = ebp;
}

uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args) {
	return civ3::call_indirect_at(c, depth, rd32(c, slot), args);
}

} // namespace

// Whether the byte c is a lead byte of the code page: _ismbbtype(c, 0, _M1).
CIV3_CDECL(_ismbblead) { return civ3::call(c, civ3__ismbbtype, {A(0), 0, m1}); }

// 1 if the byte (the low byte of c) has a flag of bmask (a byte) in
// _mbctype, or (with cmask) a class of cmask in the ctype table, else 0.
CIV3_CDECL(_ismbbtype) {
	const uint32_t ch = A(0) & 0xFF, cmask = A(1);
	if (rd8(c, mbctype(ch)) & static_cast<uint8_t>(A(2))) return 1;
	return cmask && rd16(c, civ3::globals::_ctype + 2 + 2 * ch) & cmask ? 1 : 0;
}

// The code page _setmbcp means: Windows' OEM or ANSI code page for
// _MB_CP_OEM and _MB_CP_ANSI, which it tail-jumps to, the locale's for
// _MB_CP_LOCALE, any other as it is. fSystemSet says whether it was one of
// those.
CIV3_CDECL(getSystemCP) {
	const uint32_t cp = A(0);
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
		wr32(c, civ3::globals::fSystemSet, 1);
		return rd32(c, civ3::globals::__lc_codepage);
	}
	return cp;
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
	clear_mbctype(c);
	wr32(c, civ3::globals::__mbcodepage, 0);
	wr32(c, civ3::globals::__ismbcodepage, 0);
	wr32(c, civ3::globals::__mblcid, 0);
	std::memset(civ3::ptr(c, civ3::globals::__mbulinfo), 0, 12);
	return 0;
}

// The case flags and case map of the code page's single-byte characters: by
// GetStringTypeA, LCMapStringA's lower and upper case of every byte (lead
// bytes as spaces) where GetCPInfo knows the code page, else of ASCII.
// Returns the number of bytes, where its loops leave eax.
CIV3_CDECL(setSBUpLow) {
	// The original's locals, whose addresses its calls take, below its ebp;
	// it makes its calls below them and esi.
	const uint32_t ebp = c.esp - 4;
	const uint32_t types = ebp - 0x514, upper = ebp - 0x314, lower = ebp - 0x214, chars = ebp - 0x114,
	               info = ebp - 0x14;
	constexpr uint32_t depth = 4 + 0x514 + 4;
	if (import_at(c, depth, civ3::imports::GetCPInfo, {rd32(c, civ3::globals::__mbcodepage), info}) != 1) {
		for (uint32_t b = 0; b < bytes; ++b) {
			if (b >= 'A' && b <= 'Z') {
				set_flags(c, b, sbup);
				wr8(c, civ3::globals::_mbcasemap + b, static_cast<uint8_t>(b + 0x20));
			} else if (b >= 'a' && b <= 'z') {
				set_flags(c, b, sblow);
				wr8(c, civ3::globals::_mbcasemap + b, static_cast<uint8_t>(b - 0x20));
			} else {
				wr8(c, civ3::globals::_mbcasemap + b, 0);
			}
		}
		return bytes;
	}
	for (uint32_t b = 0; b < bytes; ++b) wr8(c, chars + b, static_cast<uint8_t>(b));
	wr8(c, chars, ' ');
	// The lead bytes' ranges become spaces, until one that starts at 0.
	for (uint32_t p = info + cp_lead_byte; const uint8_t lo = rd8(c, p); p += 2)
		if (const uint8_t hi = rd8(c, p + 1); lo <= hi) std::memset(civ3::ptr(c, chars + lo), ' ', hi - lo + 1u);
	// The three calls' arguments stay on the stack until all are made, each
	// call's below the one before.
	civ3::call_at(c, depth, civ3___crtGetStringTypeA,
	              {1, chars, bytes, types, rd32(c, civ3::globals::__mbcodepage), rd32(c, civ3::globals::__mblcid), 0});
	civ3::call_at(c, depth + 0x1c, civ3___crtLCMapStringA,
	              {rd32(c, civ3::globals::__mblcid), 0x100, chars, bytes, lower, bytes,
	               rd32(c, civ3::globals::__mbcodepage), 0});
	civ3::call_at(c, depth + 0x3c, civ3___crtLCMapStringA,
	              {rd32(c, civ3::globals::__mblcid), 0x200, chars, bytes, upper, bytes,
	               rd32(c, civ3::globals::__mbcodepage), 0});
	for (uint32_t b = 0; b < bytes; ++b) {
		const uint16_t t = rd16(c, types + 2 * b);
		if (t & 1) {
			set_flags(c, b, sbup);
			wr8(c, civ3::globals::_mbcasemap + b, rd8(c, lower + b));
		} else if (t & 2) {
			set_flags(c, b, sblow);
			wr8(c, civ3::globals::_mbcasemap + b, rd8(c, upper + b));
		} else {
			wr8(c, civ3::globals::_mbcasemap + b, 0);
		}
	}
	return bytes;
}

// Sets up the tables for the code page cp (or _MB_CP_OEM, _MB_CP_ANSI,
// _MB_CP_LOCALE): 0, or -1 for a code page GetCPInfo does not know, unless
// it was Windows' own, which gets the single-byte tables. cp's argument slot
// gets the code page it meant.
CIV3_CDECL(_setmbcp) {
	// The original's CPINFO, whose address GetCPInfo gets, below its ebp; it
	// makes its calls below its locals and three saved registers.
	const uint32_t info = c.esp - 4 - 0x18;
	constexpr uint32_t depth = 0x28;
	civ3::call_at(c, depth, civ3__lock, {mb_cp_lock});
	// Below the lock's argument, which stays on the stack.
	const uint32_t cp = civ3::call_at(c, depth + 4, civ3_getSystemCP, {A(0)});
	wr32(c, c.esp + 4, cp);
	// setSBUpLow, after the tables are set.
	const auto up_low = [&] { civ3::call_at(c, depth, civ3_setSBUpLow); };
	uint32_t r = 0;
	uint32_t entry = civ3::globals::__rgcpinfo;
	const uint32_t entries_end = civ3::globals::__rgcpinfo + cpinfo_entries * cpinfo_size;
	if (cp == rd32(c, civ3::globals::__mbcodepage)) {
	} else if (!cp) {
		civ3::call_at(c, depth, civ3_setSBCS);
		up_low();
	} else {
		while (entry < entries_end && rd32(c, entry) != cp) entry += cpinfo_size;
		if (entry < entries_end) {
			// One of the runtime's own: its ranges of each kind, with their
			// flags from __rgctypeflag.
			clear_mbctype(c);
			for (uint32_t range = 0; range < cpinfo_range_count; ++range) {
				const uint8_t f = rd8(c, civ3::globals::__rgctypeflag + range);
				for (uint32_t p = entry + cpinfo_ranges + range * cpinfo_range_size; rd8(c, p) && rd8(c, p + 1); p += 2)
					for (uint32_t b = rd8(c, p); b <= rd8(c, p + 1); ++b) set_flags(c, b, f);
			}
			wr32(c, civ3::globals::__ismbcodepage, 1);
			wr32(c, civ3::globals::__mbcodepage, cp);
			const uint32_t lcid = civ3::call_at(c, depth, civ3_CPtoLCID, {cp});
			for (uint32_t k = 0; k < 12; k += 4)
				wr32(c, civ3::globals::__mbulinfo + k, rd32(c, entry + cpinfo_mbulinfo + k));
			wr32(c, civ3::globals::__mblcid, lcid);
			up_low();
		} else if (import_at(c, depth, civ3::imports::GetCPInfo, {cp, info}) == 1) {
			wr32(c, civ3::globals::__mblcid, 0);
			clear_mbctype(c);
			wr32(c, civ3::globals::__mbcodepage, cp);
			if (rd32(c, info + cp_max_char_size) > 1) {
				// The lead bytes' ranges, then every byte from 1 to 0xFE
				// may trail.
				for (uint32_t p = info + cp_lead_byte; rd8(c, p) && rd8(c, p + 1); p += 2)
					for (uint32_t b = rd8(c, p); b <= rd8(c, p + 1); ++b) set_flags(c, b, m1);
				for (uint32_t b = 1; b < 0xFF; ++b) set_flags(c, b, m2);
				wr32(c, civ3::globals::__mblcid, civ3::call_at(c, depth, civ3_CPtoLCID, {cp}));
				wr32(c, civ3::globals::__ismbcodepage, 1);
			} else {
				wr32(c, civ3::globals::__ismbcodepage, 0);
			}
			std::memset(civ3::ptr(c, civ3::globals::__mbulinfo), 0, 12);
			up_low();
		} else if (rd32(c, civ3::globals::fSystemSet)) {
			civ3::call_at(c, depth, civ3_setSBCS);
			up_low();
		} else {
			r = 0xFFFFFFFFu;
		}
	}
	unlock_at(c, depth);
	return r;
}

// The code page tables for the ANSI code page, once: the C runtime's
// initialiser (in __xi), and the command line's and the environment's first
// use.
CIV3_CDECL(__initmbctable) {
	if (rd32(c, civ3::globals::__mbctype_initialized)) return c.eax;
	const uint32_t r = civ3::call(c, civ3__setmbcp, {mb_cp_ansi});
	wr32(c, civ3::globals::__mbctype_initialized, 1);
	return r;
}

// The first occurrence of the character c in the string s (a double-byte
// one as lead << 8 | trail), its terminator for c 0, or null; strchr's
// where the code page has no lead bytes. A lead byte before the terminator
// ends the search with null.
CIV3_CDECL(_mbschr) {
	const uint32_t s = A(0), ch = A(1);
	// Below its ebp frame, ebx and esi.
	constexpr uint32_t depth = 0xC;
	if (!rd32(c, civ3::globals::__ismbcodepage)) return civ3::call_at(c, depth, civ3_strchr, {s, ch});
	civ3::call_at(c, depth, civ3__lock, {mb_cp_lock});
	uint32_t r, p = s;
	for (;; ++p) {
		const uint8_t b = rd8(c, p);
		if (!b) {
			r = ch ? 0 : p;
			break;
		}
		if (rd8(c, mbctype(b)) & m1) {
			const uint8_t trail = rd8(c, ++p);
			if (!trail) {
				r = 0;
				break;
			}
			if (ch == (uint32_t{b} << 8 | trail)) {
				r = p - 1;
				break;
			}
		} else if (ch == b) {
			r = p;
			break;
		}
	}
	unlock_at(c, depth);
	return r;
}

// Compares the first n bytes of s1 and s2 without case, by the locale of the
// code page: below 0, 0 or above 0, or INT_MAX when the comparison fails.
CIV3_CDECL(_mbsnbicoll) {
	const uint32_t s1 = A(0), s2 = A(1), n = A(2);
	if (!n) return 0;
	// NORM_IGNORECASE, below the original's ebp.
	const uint32_t r = civ3::call_at(c, 4, civ3___crtCompareStringA,
	                                 {rd32(c, civ3::globals::__mblcid), 1, s1, n, s2, n,
	                                  rd32(c, civ3::globals::__mbcodepage)});
	return r ? r - 2 : 0x7FFFFFFFu;
}
