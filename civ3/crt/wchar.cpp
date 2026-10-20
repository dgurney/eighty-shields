// The C runtime's conversions between wide and multibyte characters
// (MSVC 6's wctomb.c and mbtowc.c), which printf's %C, %S and %lc and
// scanf's wide conversions use, in the C locale only (c_locale.h): there a
// wide character up to 0xFF is its byte, any other is EILSEQ, and a byte
// is its wide character.
//
// wctomb and mbtowc take the locale's read lock as the originals do,
// counting themselves in __unguarded_readlc_active with InterlockedIncrement
// and, while setlocale is running (__setlc_active, which nothing sets: it
// is not linked), the locale lock as well. They keep the originals' frames
// and registers (override.h, civ3::push).

#include "c_locale.h"

CIV3_HAND_WRITTEN(_wctomb_lk);
CIV3_HAND_WRITTEN(_mbtowc_lk);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_errno);

namespace {

// The locale lock (_SETLOCALE_LOCK) and EILSEQ.
constexpr uint32_t setlocale_lock = 0x13, eilseq = 0x2A;

// The locale's read lock around `convert` (which reads the slots), with
// its result kept in the slot at ebp + result_slot; the return addresses
// are the originals' offsets after each call.
struct Offsets {
	uint32_t increment, decrement_early, lock, convert, unlock, decrement;
};

uint32_t locked(rc::Cpu& c, uint32_t self, const Offsets& at, std::initializer_list<uint32_t> args,
                rc::HostFn convert, uint32_t result_slot, bool pops_ecx) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = civ3::globals::__unguarded_readlc_active;
	civ3::push(c, c.edi);
	civ3::call_import(c, civ3::imports::InterlockedIncrement, {c.esi}, self + at.increment);
	c.edi = rc::rd32(c.mem, civ3::imports::InterlockedDecrement);
	c.ebx = 0;
	if (rc::rd32(c.mem, civ3::globals::__setlc_active)) {
		civ3::call_indirect(c, c.edi, {c.esi}, self + at.decrement_early);
		civ3::call(c, civ3__lock, {setlocale_lock}, self + at.lock);
		civ3::pop_ecx(c);
		c.ebx = 1;
		civ3::push(c, c.ebx);
		civ3::pop(c);
	}
	c.eax = civ3::call(c, convert, args, self + at.convert);
	if (pops_ecx) c.ecx = rc::rd32(c.mem, c.esp - 4 * static_cast<uint32_t>(args.size()) + 4);
	rc::wr32(c.mem, c.ebp + result_slot, c.eax);
	if (c.ebx) {
		civ3::call(c, civ3__unlock, {setlocale_lock}, self + at.unlock);
		civ3::pop_ecx(c);
	} else {
		civ3::call_indirect(c, c.edi, {c.esi}, self + at.decrement);
	}
	c.eax = rc::rd32(c.mem, c.ebp + result_slot);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

} // namespace

// wctomb(s, wchar): the multibyte character of wchar at s; its length, or
// -1 (EILSEQ). The result goes through the slot of wchar.
CIV3_CDECL(wctomb) {
	return locked(c, civ3::entries::wctomb, {0x12, 0x25, 0x2c, 0x3b, 0x4b, 0x51}, {A(0), A(1)}, civ3__wctomb_lk,
	              0xC, true);
}

// The C locale's: a byte for a wide character up to 0xFF; 0 for a null s.
CIV3_CDECL(_wctomb_lk) {
	constexpr uint32_t self = civ3::entries::_wctomb_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.eax = rc::rd32(c.mem, c.ebp + 8);
	if (c.eax) {
		c.ecx = (c.ecx & 0xFFFF0000u) | rc::rd16(c.mem, c.ebp + 0xC);
		if ((c.ecx & 0xFFFF) <= 0xFF) {
			civ3::push(c, 1);
			rc::wr8(c.mem, c.eax, static_cast<uint8_t>(c.ecx));
			c.eax = civ3::pop(c);
		} else {
			c.eax = civ3::call(c, civ3__errno, {}, self + 0x5e);
			rc::wr32(c.mem, c.eax, eilseq);
			c.eax = 0xFFFFFFFFu;
		}
	}
	c.ebp = civ3::pop(c);
	return c.eax;
}

// mbtowc(pwc, s, n): the wide character of the multibyte one at s at pwc;
// its length, 0 for a null character, null s or n of 0. The result goes
// through the slot of n.
CIV3_CDECL(mbtowc) {
	return locked(c, civ3::entries::mbtowc, {0x12, 0x25, 0x2c, 0x3e, 0x4f, 0x55}, {A(0), A(1), A(2)},
	              civ3__mbtowc_lk, 0x10, false);
}

// The C locale's: a byte is its wide character.
CIV3_CDECL(_mbtowc_lk) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, c.ebp + 0xC);
	c.ebx = 0;
	const uint32_t pwc = rc::rd32(c.mem, c.ebp + 8);
	if (c.esi && rc::rd32(c.mem, c.ebp + 0x10)) {
		c.eax = (c.eax & 0xFFFFFF00u) | rc::rd8(c.mem, c.esi);
		if (c.eax & 0xFF) {
			c.ecx = pwc;
			if (c.ecx) {
				c.eax &= 0xFFFF00FFu;
				rc::wr16(c.mem, c.ecx, static_cast<uint16_t>(c.eax));
			}
			civ3::push(c, 1);
			c.eax = civ3::pop(c);
			goto out;
		}
		c.eax = pwc;
		if (c.eax) rc::wr16(c.mem, c.eax, 0);
	}
	c.eax = 0;
out:
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}
