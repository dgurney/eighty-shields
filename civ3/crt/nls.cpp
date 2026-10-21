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
// __try is gone (docs/ARCHITECTURE.md, "Hand-written functions"), with the
// exception registration that the original links into fs:[0] while it runs.
//
// The game reaches them only through setSBUpLow at startup, and through
// getenv's _mbsnbicoll for the time zone; the C locale's character functions
// never take the locale's path that calls them (civ3/crt/c_locale.h). They
// make their calls where the originals do, below their frames and buffers:
// later code reads an argument of __crtLCMapStringA's last call there
// (tools/recomp/data/kept.json).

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
// LCMapString's LCMAP_LOWERCASE and LCMAP_SORTKEY, and WideCharToMultiByte's
// WC_COMPOSITECHECK | WC_SEPCHARS.
constexpr uint32_t lcmap_lowercase = 0x100, lcmap_sortkey = 0x400, wc_flags = 0x220;
// CompareString's results.
constexpr uint32_t cstr_less_than = 1, cstr_equal = 2, cstr_greater_than = 3;
// GetCPInfo's CPINFO: MaxCharSize, DefaultChar[2] and LeadByte[12].
constexpr uint32_t cp_max_char_size = 0, cp_lead_byte = 6;
// The original's frame below its ebp: the try level, the scope table, the
// handler and the previous registration, then its locals and the saved
// ebx, esi and edi. Its calls are below those.
constexpr uint32_t frame_depth(uint32_t locals) { return 4 + 0x10 + locals + 0xC; }

uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args) {
	return civ3::call_indirect_at(c, depth, rd32(c, slot), args);
}

// _alloca(size) from `depth` below the entry esp: _chkstk probes the stack
// and moves esp down past the bytes, which the call's return address goes
// below. Returns the new depth, where the buffer starts.
uint32_t stack_alloc(rc::Cpu& c, uint32_t depth, uint32_t size) {
	const uint32_t esp = c.esp;
	c.esp -= depth;
	c.eax = size;
	civ3::push(c, rc::return_to_host);
	civ3__chkstk(c);
	const uint32_t buffer = c.esp;
	c.esp = esp;
	return esp - buffer;
}

// The flags MultiByteToWideChar converts with: invalid characters are an
// error with bError.
uint32_t mb_flags(uint32_t error) { return error ? mb_precomposed_err : mb_precomposed; }

// The words of `n` units, rounded up to a dword as _alloca rounds them
// (`add eax, 3; and al, 0FCh`).
uint32_t wide_bytes(uint32_t n) { return (2 * n + 3) & ~3u; }

// The code page at the argument slot `at`, which gets the locale's for 0.
uint32_t code_page(rc::Cpu& c, uint32_t at) {
	if (!rd32(c, at)) wr32(c, at, rd32(c, civ3::globals::__lc_codepage));
	return rd32(c, at);
}

// A count of bytes at the argument slot `at` of the string `s`: a positive
// one counts no further than the terminator, and the slot gets that.
uint32_t count(rc::Cpu& c, uint32_t depth, uint32_t s, uint32_t at) {
	if (s32(rd32(c, at)) > 0) wr32(c, at, civ3::call_at(c, depth, civ3_strncnt, {s, rd32(c, at)}));
	return rd32(c, at);
}

} // namespace

// The bytes of the string s before its terminator, or n if it has none in
// its first n bytes.
CIV3_CDECL(strncnt) {
	const uint32_t s = A(0), n = A(1);
	uint32_t k = 0;
	while (k < n && rd8(c, s + k)) ++k;
	// The original reads the byte it stops at, also the one past the count.
	static_cast<void>(rd8(c, s + k));
	return k;
}

// LCMapStringA(lcid, flags, src, cchSrc, dst, cchDst) in the code page cp
// (0: the locale's), through LCMapStringW where that works: the bytes or
// characters written, or needed with cchDst 0; 0 on failure. A positive
// cchSrc counts no further than the terminator.
CIV3_CDECL(__crtLCMapStringA) {
	const uint32_t lcid = A(0), flags = A(1), src = A(2), dst = A(4), cch_dst = A(5), error = A(7);
	uint32_t depth = frame_depth(0x1c);
	if (rd32(c, civ3::globals::lcmap_use) == use_unknown) {
		// The lower case of an empty string, which either API maps.
		if (import_at(c, depth, civ3::imports::LCMapStringW, {0, lcmap_lowercase, civ3::globals::wide_empty, 1, 0, 0}))
			wr32(c, civ3::globals::lcmap_use, use_w);
		else if (import_at(c, depth, civ3::imports::LCMapStringA,
		                   {0, lcmap_lowercase, civ3::globals::ansi_empty, 1, 0, 0}))
			wr32(c, civ3::globals::lcmap_use, use_a);
		else
			return 0;
	}
	const uint32_t cch = count(c, depth, src, c.esp + 0x10);
	const uint32_t use = rd32(c, civ3::globals::lcmap_use);
	if (use == use_a) return import_at(c, depth, civ3::imports::LCMapStringA, {lcid, flags, src, cch, dst, cch_dst});
	if (use != use_w) return 0;
	const uint32_t cp = code_page(c, c.esp + 0x1c);
	const uint32_t wide_count =
		import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_flags(error), src, cch, 0, 0});
	if (!wide_count) return 0;
	depth = stack_alloc(c, depth, wide_bytes(wide_count));
	const uint32_t wide = c.esp - depth;
	if (!import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, src, cch, wide, wide_count}))
		return 0;
	const uint32_t mapped_count = import_at(c, depth, civ3::imports::LCMapStringW, {lcid, flags, wide, wide_count, 0, 0});
	if (!mapped_count) return 0;
	if (flags & lcmap_sortkey) {
		// A sort key is bytes: mapped into the destination as they are.
		if (!cch_dst) return mapped_count;
		if (s32(mapped_count) > s32(cch_dst)) return 0;
		return import_at(c, depth, civ3::imports::LCMapStringW, {lcid, flags, wide, wide_count, dst, cch_dst})
		           ? mapped_count
		           : 0;
	}
	depth = stack_alloc(c, depth, wide_bytes(mapped_count));
	const uint32_t mapped = c.esp - depth;
	if (!import_at(c, depth, civ3::imports::LCMapStringW, {lcid, flags, wide, wide_count, mapped, mapped_count}))
		return 0;
	// The characters back in the code page, or the bytes they need.
	return import_at(c, depth, civ3::imports::WideCharToMultiByte,
	                 {cp, wc_flags, mapped, mapped_count, cch_dst ? dst : 0, cch_dst, 0, 0});
}

// GetStringTypeA(lcid, info, src, cch, types) in the code page cp (0: the
// locale's), through GetStringTypeW where that works: nonzero on success.
// With GetStringTypeA the lcid is the locale's for 0.
CIV3_CDECL(__crtGetStringTypeA) {
	const uint32_t info = A(0), src = A(1), cch = A(2), types = A(3), lcid = A(5), error = A(6);
	uint32_t depth = frame_depth(0x18);
	uint32_t use = rd32(c, civ3::globals::stringtype_use);
	if (use == use_unknown) {
		// CT_CTYPE1 of an empty string, which either API classifies, into a
		// local of the original's frame.
		const uint32_t probe = c.esp - 4 - 0x1c;
		if (import_at(c, depth, civ3::imports::GetStringTypeW, {1, civ3::globals::wide_empty, 1, probe}))
			use = use_w;
		else if (import_at(c, depth, civ3::imports::GetStringTypeA, {0, 1, civ3::globals::ansi_empty, 1, probe}))
			use = use_a;
		else
			return 0;
		wr32(c, civ3::globals::stringtype_use, use);
	}
	if (use == use_a)
		return import_at(c, depth, civ3::imports::GetStringTypeA,
		                 {lcid ? lcid : rd32(c, civ3::globals::__lc_handle + 8), info, src, cch, types});
	if (use != use_w) return 0;
	const uint32_t cp = code_page(c, c.esp + 0x14);
	const uint32_t wide_count =
		import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_flags(error), src, cch, 0, 0});
	if (!wide_count) return 0;
	depth = stack_alloc(c, depth, wide_bytes(wide_count));
	const uint32_t wide = c.esp - depth;
	civ3::call_at(c, depth, civ3_memset, {wide, 0, 2 * wide_count});
	const uint32_t n =
		import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, src, cch, wide, wide_count});
	if (!n) return 0;
	return import_at(c, depth, civ3::imports::GetStringTypeW, {info, wide, n, types});
}

// CompareStringA(lcid, flags, s1, n1, s2, n2) in the code page cp (0: the
// locale's), through CompareStringW where that works: CSTR_LESS_THAN,
// CSTR_EQUAL or CSTR_GREATER_THAN, or 0 on failure. Positive counts count no
// further than the terminators. With the wide API, strings of at most one
// byte are compared here: an empty one before any other, and a lone lead
// byte of a double-byte code page equal to anything.
CIV3_CDECL(__crtCompareStringA) {
	const uint32_t lcid = A(0), flags = A(1), s1 = A(2), s2 = A(4);
	uint32_t depth = frame_depth(0x30);
	if (rd32(c, civ3::globals::comparestring_use) == use_unknown) {
		// Two empty strings, which either API compares.
		const uint32_t w = civ3::globals::wide_empty, a = civ3::globals::ansi_empty;
		if (import_at(c, depth, civ3::imports::CompareStringW, {0, 0, w, 1, w, 1}))
			wr32(c, civ3::globals::comparestring_use, use_w);
		else if (import_at(c, depth, civ3::imports::CompareStringA, {0, 0, a, 1, a, 1}))
			wr32(c, civ3::globals::comparestring_use, use_a);
		else
			return 0;
	}
	const uint32_t n1 = count(c, depth, s1, c.esp + 0x10), n2 = count(c, depth, s2, c.esp + 0x18);
	const uint32_t use = rd32(c, civ3::globals::comparestring_use);
	if (use == use_a) return import_at(c, depth, civ3::imports::CompareStringA, {lcid, flags, s1, n1, s2, n2});
	if (use != use_w) return 0;
	const uint32_t cp = code_page(c, c.esp + 0x1c);
	if (!n1 || !n2) {
		if (n1 == n2) return cstr_equal;
		if (s32(n2) > 1) return cstr_less_than;
		if (s32(n1) > 1) return cstr_greater_than;
		// The original's CPINFO, a local of its frame.
		const uint32_t info = c.esp - 4 - 0x3c;
		if (!import_at(c, depth, civ3::imports::GetCPInfo, {cp, info})) return 0;
		// Whether the first byte of the string at `s` is a lead byte by the
		// CPINFO's ranges.
		const auto lead = [&](uint32_t s) {
			if (rd32(c, info + cp_max_char_size) < 2) return false;
			for (uint32_t p = info + cp_lead_byte; rd8(c, p); p += 2) {
				const uint8_t hi = rd8(c, p + 1);
				if (!hi) return false;
				const uint8_t b = rd8(c, s);
				if (b >= rd8(c, p) && b <= hi) return true;
			}
			return false;
		};
		if (s32(n1) > 0) return lead(s1) ? cstr_equal : cstr_greater_than;
		if (s32(n2) > 0) return lead(s2) ? cstr_equal : cstr_less_than;
	}
	const uint32_t wide1_count =
		import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed_err, s1, n1, 0, 0});
	if (!wide1_count) return 0;
	depth = stack_alloc(c, depth, wide_bytes(wide1_count));
	const uint32_t wide1 = c.esp - depth;
	if (!import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, s1, n1, wide1, wide1_count}))
		return 0;
	const uint32_t wide2_count =
		import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed_err, s2, n2, 0, 0});
	if (!wide2_count) return 0;
	depth = stack_alloc(c, depth, wide_bytes(wide2_count));
	const uint32_t wide2 = c.esp - depth;
	if (!import_at(c, depth, civ3::imports::MultiByteToWideChar, {cp, mb_precomposed, s2, n2, wide2, wide2_count}))
		return 0;
	return import_at(c, depth, civ3::imports::CompareStringW, {lcid, flags, wide1, wide1_count, wide2, wide2_count});
}
