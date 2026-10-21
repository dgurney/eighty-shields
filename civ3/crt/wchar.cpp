// The C runtime's conversions between wide and multibyte characters
// (MSVC 6's wctomb.c and mbtowc.c), which printf's %C, %S and %lc and
// scanf's wide conversions use, in the C locale only (c_locale.h): there a
// wide character up to 0xFF is its byte, any other is EILSEQ, and a byte
// is its wide character.
//
// wctomb and mbtowc take the locale's read lock as the originals do,
// counting themselves in __unguarded_readlc_active with InterlockedIncrement
// and, while setlocale is running (__setlc_active, which nothing sets: it
// is not linked), the locale lock as well. They leave nothing below the
// stack or in ecx and edx that later code reads (tools/recomp/data/kept.json)
// but what their callees do.

#include "c_locale.h"

CIV3_HAND_WRITTEN(_wctomb_lk);
CIV3_HAND_WRITTEN(_mbtowc_lk);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_errno);

namespace {

// The locale lock (_SETLOCALE_LOCK) and EILSEQ.
constexpr uint32_t setlocale_lock = 0x13, eilseq = 0x2A;

// `convert` under the locale's read lock, its result kept in the argument
// slot at `result_slot` above the return address, as the original keeps it.
// The original makes its calls below its ebp frame and three saved
// registers; _unlock saves the ebp of that frame where later code reads it.
uint32_t locked(rc::Cpu& c, rc::HostFn convert, std::initializer_list<uint32_t> args, uint32_t result_slot) {
	constexpr uint32_t depth = 0x10;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t active = civ3::globals::__unguarded_readlc_active;
	civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::InterlockedIncrement), {active});
	const uint32_t decrement = rc::rd32(c.mem, civ3::imports::InterlockedDecrement);
	const bool setting = rc::rd32(c.mem, civ3::globals::__setlc_active);
	if (setting) {
		civ3::call_indirect_at(c, depth, decrement, {active});
		civ3::call_at(c, depth, civ3__lock, {setlocale_lock});
	}
	const uint32_t r = civ3::call_at(c, depth, convert, args);
	rc::wr32(c.mem, c.esp + result_slot, r);
	if (setting) civ3::call_at(c, depth, civ3__unlock, {setlocale_lock});
	else civ3::call_indirect_at(c, depth, decrement, {active});
	return r;
}

} // namespace

// wctomb(s, wchar): the multibyte character of wchar at s; its length, or
// -1 (EILSEQ). The result goes through the slot of wchar.
CIV3_CDECL(wctomb) { return locked(c, civ3__wctomb_lk, {A(0), A(1)}, 8); }

// The C locale's: a byte for a wide character up to 0xFF; 0 for a null s.
CIV3_CDECL(_wctomb_lk) {
	const uint32_t s = A(0);
	if (!s) return 0;
	const uint16_t wc = static_cast<uint16_t>(A(1));
	if (wc <= 0xFF) {
		rc::wr8(c.mem, s, static_cast<uint8_t>(wc));
		return 1;
	}
	// The original calls it below its ebp, which the allocator that _errno
	// may reach saves where later code reads it.
	const civ3::Holding ebp = civ3::frame_pointer(c);
	rc::wr32(c.mem, civ3::call_at(c, 4, civ3__errno), eilseq);
	return 0xFFFFFFFFu;
}

// mbtowc(pwc, s, n): the wide character of the multibyte one at s at pwc;
// its length, 0 for a null character, null s or n of 0. The result goes
// through the slot of n.
CIV3_CDECL(mbtowc) { return locked(c, civ3__mbtowc_lk, {A(0), A(1), A(2)}, 0xC); }

// The C locale's: a byte is its wide character.
CIV3_CDECL(_mbtowc_lk) {
	const uint32_t pwc = A(0), s = A(1);
	if (!s || !A(2)) return 0;
	const uint8_t b = rc::rd8(c.mem, s);
	if (pwc) rc::wr16(c.mem, pwc, b);
	return b ? 1 : 0;
}
