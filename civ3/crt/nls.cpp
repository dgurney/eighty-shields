// The C runtime's wrappers of Windows' national language support (MSVC 6):
// __crtLCMapStringA, __crtGetStringTypeA and __crtCompareStringA, and
// strncnt, which they count with.
//
// Each wrapper asks Windows once whether the wide API works (it does not on
// Windows 95) and remembers the answer in a global of its own: 1 the wide
// one, 2 the ANSI one. With the wide one it converts the strings with
// MultiByteToWideChar into buffers it allocates on the stack (_alloca, which
// probes the stack through _chkstk). The original puts those allocations in
// a __try whose __except, entered only on a stack overflow, makes the buffer
// null. Guest exceptions are never dispatched, so it cannot run, and the
// __try is gone (docs/ARCHITECTURE.md, "Hand-written functions"); the frame
// keeps the original's exception registration, linked into fs:[0], and the
// try level the original writes around each allocation.
//
// The game reaches them only through setSBUpLow at startup, and through
// getenv's _mbsnbicoll for the time zone; the C locale's character functions
// never take the locale's path that calls them (civ3/crt/c_locale.h). Like
// the rest of the runtime they keep the original's frames and registers.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(_chkstk);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(strncnt);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// Which API works: not known yet, the wide one, the ANSI one.
constexpr uint32_t use_unknown = 0, use_w = 1, use_a = 2;
// MultiByteToWideChar's MB_PRECOMPOSED, and MB_ERR_INVALID_CHARS with it.
constexpr uint32_t mb_precomposed = 1, mb_precomposed_err = 9;
// LCMapString's LCMAP_SORTKEY (in the flags' second byte) and
// WideCharToMultiByte's WC_COMPOSITECHECK | WC_SEPCHARS.
constexpr uint8_t lcmap_sortkey_byte = 4;
constexpr uint32_t wc_flags = 0x220;
// CompareString's results.
constexpr uint32_t cstr_less_than = 1, cstr_equal = 2, cstr_greater_than = 3;
// GetCPInfo's CPINFO: MaxCharSize, DefaultChar[2] and LeadByte[12].
constexpr uint32_t cp_max_char_size = 0, cp_lead_byte = 6;
// The try level outside every __try, and the frame's places, below ebp: the
// try level, the scope table, the handler, the previous registration, and
// the esp the __except would restore.
constexpr uint32_t outside = 0xFFFFFFFFu;
constexpr uint32_t try_level = 4, previous = 0x10, saved_esp = 0x18;

// The frame of a function with a __try (MSVC's _except_handler3 frame):
// ebp, the registration linked into fs:[0], `locals` bytes and the saved
// ebx, esi and edi, with saved_esp holding the esp after them.
void enter_seh(rc::Cpu& c, uint32_t scopetable, uint32_t locals) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, outside);
	civ3::push(c, scopetable);
	civ3::push(c, civ3::entries::_except_handler3);
	c.eax = rd32(c, c.fs_base);
	civ3::push(c, c.eax);
	wr32(c, c.fs_base, c.esp);
	c.esp -= locals;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	wr32(c, c.ebp - saved_esp, c.esp);
}

// Its epilogue: the registration unlinked, through ecx.
uint32_t leave_seh(rc::Cpu& c, uint32_t locals, uint32_t r) {
	c.esp = c.ebp - previous - locals - 0xc;
	c.ecx = rd32(c, c.ebp - previous);
	wr32(c, c.fs_base, c.ecx);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// _alloca(size) in a __try of its own: the try level 0 or 1 while _chkstk
// moves esp down past the bytes, called from `ret`. Returns the buffer, at
// the new esp, which saved_esp holds too.
uint32_t stack_alloc(rc::Cpu& c, uint32_t level, uint32_t size, uint32_t ret) {
	wr32(c, c.ebp - try_level, level);
	c.eax = size;
	civ3::push(c, ret);
	civ3__chkstk(c);
	wr32(c, c.ebp - saved_esp, c.esp);
	return c.esp;
}

// The flags MultiByteToWideChar converts with: invalid characters are an
// error with bError.
uint32_t mb_flags(uint32_t error) { return error ? mb_precomposed_err : mb_precomposed; }

// The words of `n` units, rounded up to a dword as _alloca rounds them
// (`add eax, 3; and al, 0FCh`).
uint32_t wide_bytes(uint32_t n) { return (2 * n + 3) & ~3u; }

} // namespace

// The bytes of the string s before its terminator, or n if it has none in
// its first n bytes.
CIV3_CDECL(strncnt) {
	const uint32_t s = A(0), n = A(1);
	c.edx = n;
	c.eax = s;
	civ3::push(c, c.esi);
	c.ecx = n - 1;
	if (n) {
		while (rd8(c, c.eax)) {
			++c.eax;
			c.esi = c.ecx--;
			if (!c.esi) break;
		}
	}
	const bool ended = !rd8(c, c.eax);
	c.esi = civ3::pop(c);
	return ended ? c.eax - s : c.edx;
}

// LCMapStringA(lcid, flags, src, cchSrc, dst, cchDst) in the code page cp
// (0: the locale's), through LCMapStringW where that works: the bytes or
// characters written, or needed with cchDst 0; 0 on failure. A positive
// cchSrc counts no further than the terminator.
CIV3_CDECL(__crtLCMapStringA) {
	constexpr uint32_t self = civ3::entries::__crtLCMapStringA;
	constexpr uint32_t locals = 0x1c;
	enter_seh(c, civ3::globals::lcmap_scopetable, locals);
	const uint32_t f = c.ebp;
	const uint32_t lcid = rd32(c, f + 8), flags = rd32(c, f + 0xc), src = rd32(c, f + 0x10), cch_at = f + 0x14,
	               dst = rd32(c, f + 0x18), cch_dst = rd32(c, f + 0x1c), cp_at = f + 0x20,
	               error = rd32(c, f + 0x24);
	const uint32_t wide_count = f - 0x1c, wide = f - 0x24, mapped_count = f - 0x28, mapped = f - 0x20;
	const auto done = [&](uint32_t r) { return leave_seh(c, locals, r); };
	c.edi = 0;
	if (rd32(c, civ3::globals::lcmap_use) == use_unknown) {
		// LCMAP_LOWERCASE of an empty string, which either API maps.
		c.ebx = 1;
		c.esi = 0x100;
		c.eax = civ3::call_import(c, civ3::imports::LCMapStringW, {0, c.esi, civ3::globals::wide_empty, c.ebx, 0, 0},
		                          self + 0x48);
		if (c.eax) {
			wr32(c, civ3::globals::lcmap_use, c.ebx);
		} else {
			c.eax = civ3::call_import(c, civ3::imports::LCMapStringA, {0, c.esi, civ3::globals::ansi_empty, c.ebx, 0, 0},
			                          self + 0x64);
			if (!c.eax) return done(0);
			wr32(c, civ3::globals::lcmap_use, use_a);
		}
	}
	if (s32(rd32(c, cch_at)) > 0) {
		c.eax = civ3::call(c, civ3_strncnt, {src, rd32(c, cch_at)}, self + 0x86);
		civ3::pop_ecx(c);
		wr32(c, cch_at, c.eax);
	}
	const uint32_t cch = rd32(c, cch_at);
	c.eax = rd32(c, civ3::globals::lcmap_use);
	if (c.eax == use_a)
		return done(civ3::call_import(c, civ3::imports::LCMapStringA, {lcid, flags, src, cch, dst, cch_dst}, self + 0xad));
	if (c.eax != use_w) return done(0);
	if (!rd32(c, cp_at)) wr32(c, cp_at, c.eax = rd32(c, civ3::globals::__lc_codepage));
	const uint32_t cp = rd32(c, cp_at);
	c.eax = mb_flags(error);
	c.ebx = civ3::call_import(c, civ3::imports::MultiByteToWideChar, {cp, c.eax, src, cch, 0, 0}, self + 0xe5);
	wr32(c, wide_count, c.ebx);
	if (!c.ebx) return done(0);
	c.eax = stack_alloc(c, 0, wide_bytes(c.ebx), self + 0x102);
	wr32(c, wide, c.eax);
	wr32(c, f - try_level, outside);
	if (!rd32(c, wide)) return done(0);
	c.eax = civ3::call_import(c, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, src, cch, rd32(c, wide), c.ebx},
	                          self + 0x13d);
	if (!c.eax) return done(0);
	c.esi = civ3::call_import(c, civ3::imports::LCMapStringW, {lcid, flags, rd32(c, wide), c.ebx, 0, 0}, self + 0x153);
	wr32(c, mapped_count, c.esi);
	if (!c.esi) return done(0);
	if (rd8(c, f + 0xd) & lcmap_sortkey_byte) {
		// A sort key is bytes: mapped into the destination as they are.
		if (!cch_dst) return done(c.esi);
		if (s32(c.esi) > s32(cch_dst)) return done(0);
		c.eax = civ3::call_import(c, civ3::imports::LCMapStringW, {lcid, flags, rd32(c, wide), c.ebx, dst, cch_dst},
		                          self + 0x186);
		return done(c.eax ? c.esi : 0);
	}
	c.ebx = stack_alloc(c, 1, wide_bytes(c.esi), self + 0x1b6);
	wr32(c, mapped, c.ebx);
	wr32(c, f - try_level, outside);
	if (!c.ebx) return done(0);
	c.eax = civ3::call_import(c, civ3::imports::LCMapStringW, {lcid, flags, rd32(c, wide), rd32(c, wide_count), c.ebx,
	                                                           c.esi},
	                          self + 0x1ee);
	if (!c.eax) return done(0);
	// The characters back in the code page, or the bytes they need.
	c.esi = civ3::call_import(c, civ3::imports::WideCharToMultiByte,
	                          {cp, wc_flags, c.ebx, c.esi, cch_dst ? dst : 0, cch_dst, 0, 0}, self + 0x213);
	return done(c.esi);
}

// GetStringTypeA(lcid, info, src, cch, types) in the code page cp (0: the
// locale's), through GetStringTypeW where that works: nonzero on success.
// With GetStringTypeA the lcid is the locale's for 0.
CIV3_CDECL(__crtGetStringTypeA) {
	constexpr uint32_t self = civ3::entries::__crtGetStringTypeA;
	constexpr uint32_t locals = 0x18;
	enter_seh(c, civ3::globals::stringtype_scopetable, locals);
	const uint32_t f = c.ebp;
	const uint32_t info = rd32(c, f + 8), src = rd32(c, f + 0xc), cch = rd32(c, f + 0x10), types = rd32(c, f + 0x14),
	               cp_at = f + 0x18, lcid = rd32(c, f + 0x1c), error = rd32(c, f + 0x20);
	const uint32_t probe = f - 0x1c, wide_count = f - 0x20, wide = f - 0x24;
	const auto done = [&](uint32_t r) { return leave_seh(c, locals, r); };
	c.eax = rd32(c, civ3::globals::stringtype_use);
	c.ebx = 0;
	if (c.eax == use_unknown) {
		// CT_CTYPE1 of an empty string, which either API classifies.
		c.eax = probe;
		c.esi = 1;
		if (civ3::call_import(c, civ3::imports::GetStringTypeW, {c.esi, civ3::globals::wide_empty, c.esi, probe},
		                      self + 0x45)) {
			c.eax = c.esi;
		} else {
			c.eax = probe;
			if (!civ3::call_import(c, civ3::imports::GetStringTypeA, {c.ebx, c.esi, civ3::globals::ansi_empty, c.esi, probe},
			                       self + 0x5f))
				return done(0);
			wr32(c, c.esp - 4, use_a);
			c.eax = use_a;
		}
		wr32(c, civ3::globals::stringtype_use, c.eax);
	}
	if (c.eax == use_a) {
		c.eax = lcid ? lcid : rd32(c, civ3::globals::__lc_handle + 8);
		return done(civ3::call_import(c, civ3::imports::GetStringTypeA, {c.eax, info, src, cch, types}, self + 0x93));
	}
	if (c.eax != use_w) return done(0);
	if (!rd32(c, cp_at)) wr32(c, cp_at, c.eax = rd32(c, civ3::globals::__lc_codepage));
	const uint32_t cp = rd32(c, cp_at);
	c.eax = mb_flags(error);
	c.eax = civ3::call_import(c, civ3::imports::MultiByteToWideChar, {cp, c.eax, src, cch, 0, 0}, self + 0xcb);
	wr32(c, wide_count, c.eax);
	if (!c.eax) return done(0);
	c.edi = 2 * c.eax;
	c.esi = stack_alloc(c, 0, (c.edi + 3) & ~3u, self + 0xe4);
	wr32(c, wide, c.esi);
	civ3::call(c, civ3_memset, {c.esi, c.ebx, c.edi}, self + 0xf4);
	wr32(c, f - try_level, outside);
	if (!c.esi) return done(0);
	c.eax = civ3::call_import(c, civ3::imports::MultiByteToWideChar,
	                          {cp, mb_precomposed, src, cch, c.esi, rd32(c, wide_count)}, self + 0x121);
	if (!c.eax) return done(0);
	return done(civ3::call_import(c, civ3::imports::GetStringTypeW, {info, c.esi, c.eax, types}, self + 0x133));
}

// CompareStringA(lcid, flags, s1, n1, s2, n2) in the code page cp (0: the
// locale's), through CompareStringW where that works: CSTR_LESS_THAN,
// CSTR_EQUAL or CSTR_GREATER_THAN, or 0 on failure. Positive counts count no
// further than the terminators. With the wide API, strings of at most one
// byte are compared here: an empty one before any other, and a lone lead
// byte of a double-byte code page equal to anything.
CIV3_CDECL(__crtCompareStringA) {
	constexpr uint32_t self = civ3::entries::__crtCompareStringA;
	constexpr uint32_t locals = 0x30;
	enter_seh(c, civ3::globals::comparestring_scopetable, locals);
	const uint32_t f = c.ebp;
	const uint32_t lcid = rd32(c, f + 8), flags = rd32(c, f + 0xc), s1 = rd32(c, f + 0x10), n1_at = f + 0x14,
	               s2 = rd32(c, f + 0x18), n2_at = f + 0x1c, cp_at = f + 0x20;
	const uint32_t info = f - 0x3c, wide1_count = f - 0x1c, wide1 = f - 0x24, wide2_count = f - 0x20,
	               wide2 = f - 0x28;
	const auto done = [&](uint32_t r) { return leave_seh(c, locals, r); };
	// `push n; pop eax` for a result.
	const auto result = [&](uint32_t r) {
		wr32(c, c.esp - 4, r);
		return done(r);
	};
	c.ebx = 0;
	const bool unknown = rd32(c, civ3::globals::comparestring_use) == use_unknown;
	wr32(c, c.esp - 4, 1);
	c.edi = 1;
	if (unknown) {
		// Two empty strings, which either API compares.
		c.eax = civ3::globals::wide_empty;
		if (civ3::call_import(c, civ3::imports::CompareStringW, {c.ebx, c.ebx, c.eax, c.edi, c.eax, c.edi}, self + 0x44)) {
			wr32(c, civ3::globals::comparestring_use, c.edi);
		} else {
			c.eax = civ3::globals::ansi_empty;
			if (!civ3::call_import(c, civ3::imports::CompareStringA, {c.ebx, c.ebx, c.eax, c.edi, c.eax, c.edi},
			                       self + 0x61))
				return done(0);
			wr32(c, civ3::globals::comparestring_use, use_a);
		}
	}
	c.esi = rd32(c, n1_at);
	if (s32(c.esi) > 0) {
		c.esi = civ3::call(c, civ3_strncnt, {s1, c.esi}, self + 0x83);
		civ3::pop_ecx(c);
		wr32(c, n1_at, c.esi);
	}
	if (s32(rd32(c, n2_at)) > 0) {
		c.eax = civ3::call(c, civ3_strncnt, {s2, rd32(c, n2_at)}, self + 0x9a);
		civ3::pop_ecx(c);
		wr32(c, n2_at, c.eax);
	}
	const uint32_t n2 = rd32(c, n2_at);
	c.eax = rd32(c, civ3::globals::comparestring_use);
	if (c.eax == use_a)
		return done(civ3::call_import(c, civ3::imports::CompareStringA, {lcid, flags, s1, c.esi, s2, n2}, self + 0xbf));
	if (c.eax != c.edi) return done(0);
	if (!rd32(c, cp_at)) wr32(c, cp_at, c.eax = rd32(c, civ3::globals::__lc_codepage));
	const uint32_t cp = rd32(c, cp_at);
	// Whether the first byte of the string at `s` is a lead byte by the
	// CPINFO's ranges: with ecx and edx as the original's loop leaves them.
	const auto lead = [&](uint32_t s) {
		if (rd32(c, info + cp_max_char_size) < 2) return false;
		c.eax = info + cp_lead_byte;
		if (!rd8(c, c.eax)) return false;
		do {
			c.edx = (c.edx & 0xFFFFFF00u) | rd8(c, c.eax + 1);
			if (!static_cast<uint8_t>(c.edx)) return false;
			c.ecx = (s & 0xFFFFFF00u) | rd8(c, s);
			const uint8_t b = static_cast<uint8_t>(c.ecx);
			if (b >= rd8(c, c.eax) && b <= static_cast<uint8_t>(c.edx)) return true;
			c.eax += 2;
		} while (rd8(c, c.eax));
		return false;
	};
	if (c.esi == 0 || n2 == 0) {
		if (c.esi == n2) return result(cstr_equal);
		if (s32(n2) > s32(c.edi)) return done(c.eax = c.edi);
		if (s32(c.esi) > s32(c.edi)) return result(cstr_greater_than);
		c.eax = info;
		if (!civ3::call_import(c, civ3::imports::GetCPInfo, {cp, info}, self + 0x110)) return done(0);
		if (s32(c.esi) > 0) return result(lead(s1) ? cstr_equal : cstr_greater_than);
		if (s32(n2) > 0) {
			if (lead(s2)) return result(cstr_equal);
			return done(c.eax = c.edi);
		}
	}
	c.eax = civ3::call_import(c, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed_err, s1, c.esi, 0, 0},
	                          self + 0x18f);
	wr32(c, wide1_count, c.eax);
	if (!c.eax) return done(0);
	c.eax = stack_alloc(c, 0, wide_bytes(c.eax), self + 0x1a9);
	wr32(c, wide1, c.eax);
	wr32(c, f - try_level, outside);
	if (!rd32(c, wide1)) return done(0);
	const uint32_t n1 = c.esi;
	c.esi = rd32(c, civ3::imports::MultiByteToWideChar);
	c.eax = civ3::call_indirect(c, c.esi, {cp, c.edi, s1, n1, rd32(c, wide1), rd32(c, wide1_count)}, self + 0x1ec);
	if (!c.eax) return done(0);
	c.esi = civ3::call_indirect(c, c.esi, {cp, mb_precomposed_err, s2, n2, 0, 0}, self + 0x1ff);
	wr32(c, wide2_count, c.esi);
	if (!c.esi) return done(0);
	c.edi = stack_alloc(c, 1, wide_bytes(c.esi), self + 0x218);
	wr32(c, wide2, c.edi);
	wr32(c, f - try_level, outside);
	if (!c.edi) return done(0);
	c.eax = civ3::call_import(c, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, s2, n2, c.edi, c.esi},
	                          self + 0x24f);
	if (!c.eax) return done(0);
	return done(civ3::call_import(c, civ3::imports::CompareStringW,
	                              {lcid, flags, rd32(c, wide1), rd32(c, wide1_count), c.edi, c.esi}, self + 0x267));
}
