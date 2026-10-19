// The C runtime's qsort (MSVC 6) and its helpers: a quicksort with the
// middle element as pivot, a selection sort for partitions below 8
// elements, and an explicit stack of partitions instead of recursion.
//
// It is not stable: equal elements end up in an order that depends on the
// exact sequence of comparisons and swaps, which the game's comparators see
// too. So this is the original's algorithm step for step, with the same
// calls of the comparator (a guest function) in the same order.
//
// The game's comparators run on the stack below these functions' frames and
// see their registers, which they may push, so the three keep the
// originals' frames and registers (override.h, civ3::push): each works in
// the registers the original keeps its variables in, and qsort and
// shortsort call each other as the originals do, with their return
// addresses. None of the three returns anything, but each leaves a value in
// eax that a caller could see, as the originals leave it.

#include "civ3/override.h"

namespace {

// Partitions of up to this many elements go to shortsort.
constexpr uint32_t cutoff = 8;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The comparator's result for the elements `a` and `b`, called as the
// original does from the instruction before `ret`; `pop ecx` twice leaves
// the slot of `b` in ecx.
int32_t compare(rc::Cpu& c, uint32_t comp, uint32_t a, uint32_t b, uint32_t ret) {
	const auto r = static_cast<int32_t>(civ3::call_indirect(c, comp, {a, b}, ret));
	civ3::pop_ecx(c);
	return r;
}

} // namespace

// Swaps `width` bytes a byte at a time, forwards, as the original does, so
// that overlapping elements come out the same. The original pushes esi, and
// ebx when it swaps, and leaves its pointers past the elements in eax and
// ecx, the count less one with the first element's last byte in edx.
CIV3_CDECL(swap) {
	const uint32_t a = A(0), b = A(1), width = A(2);
	wr(c, c.esp - 4, c.esi);
	c.eax = a;
	c.ecx = b;
	if (a == b) return c.eax;
	c.edx = width - 1;
	if (!width) return c.eax;
	wr(c, c.esp - 8, c.ebx);
	for (uint32_t k = 0; k < width; ++k) {
		const uint8_t x = rc::rd8(c.mem, c.ecx), y = rc::rd8(c.mem, c.eax);
		rc::wr8(c.mem, c.eax++, x);
		rc::wr8(c.mem, c.ecx++, y);
		c.edx = (c.edx & ~0xFFu) | y;
	}
	return c.eax;
}

// Sorts the elements from `lo` to `hi` (the last one, not one past it) by
// moving the largest to the end, then the largest of the rest, and so on;
// of equal ones the first is the largest. The original keeps the largest in
// ebx, the one it compares in esi and the end in edi, and its first pointer
// (lo + width) in the argument slot of `hi` when there is anything to sort,
// which the caller sees. It leaves what the last swap leaves, or `lo` if
// there is nothing to sort.
CIV3_CDECL(shortsort) {
	constexpr uint32_t self = civ3::entries::shortsort;
	const uint32_t esp = c.esp, ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t lo = rd(c, c.ebp + 8), first = c.ebp + 0xc, width = c.ebp + 0x10, comp = c.ebp + 0x14;
	c.eax = lo;
	civ3::push(c, c.edi);
	c.edi = rd(c, first);
	if (c.edi > c.eax) {
		c.ecx = rd(c, width);
		civ3::push(c, c.ebx);
		c.eax += c.ecx;
		civ3::push(c, c.esi);
		wr(c, first, c.eax);
		do {
			c.ebx = rd(c, c.ebp + 8);
			for (c.esi = rd(c, first); c.esi <= c.edi; c.esi += rd(c, width))
				if (compare(c, rd(c, comp), c.esi, c.ebx, self + 0x27) > 0) c.ebx = c.esi;
			civ3::call(c, civ3_swap, {c.ebx, c.edi, rd(c, width)}, self + 0x3e);
			c.edi -= rd(c, width);
		} while (c.edi > rd(c, c.ebp + 8));
	}
	c.ebx = ebx;
	c.esi = esi;
	c.edi = edi;
	c.ebp = ebp;
	c.esp = esp;
	return c.eax;
}

// The original keeps lo in ebx and hi in esi, its frame pointer 4 below the
// esp of its entry, the stack pointer at -4 from it, the stack of highs at
// -0x80 and that of lows at -0xF8, and its pointers to their tops in the
// argument slots of `base` and `num`, which the caller sees: once the stack
// is empty they point one entry below the stacks.
CIV3_CDECL(qsort) {
	constexpr uint32_t self = civ3::entries::qsort;
	const uint32_t esp = c.esp, ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t highs = c.ebp + 8, lows = c.ebp + 0xc, width = c.ebp + 0x10, comp = c.ebp + 0x14;
	const uint32_t stkptr = c.ebp - 4, loguy = c.ebp - 8;
	c.esp -= 0xF8;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rd(c, lows);
	civ3::push(c, c.edi);
	if (c.esi >= 2 && rd(c, width)) {
		wr(c, stkptr, 0);
		c.esi = (c.esi - 1) * rd(c, width);
		c.ebx = rd(c, highs);
		wr(c, highs, c.ebp - 0x80);
		c.esi += c.ebx;
		wr(c, lows, c.ebp - 0xF8);
		for (;;) {
			// The partition from ebx to esi.
			c.edi = rd(c, width);
			c.eax = (c.esi - c.ebx) / c.edi + 1;
			c.edx = (c.esi - c.ebx) % c.edi;
			bool pop = true;
			if (c.eax <= cutoff) {
				c.eax = civ3::call(c, civ3_shortsort, {c.ebx, c.esi, c.edi, rd(c, comp)}, self + 0x5b);
			} else {
				// The middle element is the pivot, swapped to the front.
				c.eax = civ3::call(c, civ3_swap, {(c.eax >> 1) * c.edi + c.ebx, c.ebx, c.edi}, self + 0x8e);
				wr(c, loguy, c.ebx);
				c.edi += c.esi;
				for (;;) {
					do {
						c.eax = rd(c, loguy) + rd(c, width);
						wr(c, loguy, c.eax);
					} while (c.eax <= c.esi && compare(c, rd(c, comp), c.eax, c.ebx, self + 0xa8) <= 0);
					do c.edi -= rd(c, width);
					while (c.edi > c.ebx && compare(c, rd(c, comp), c.edi, c.ebx, self + 0xba) >= 0);
					if (c.edi < rd(c, loguy)) break;
					c.eax = civ3::call(c, civ3_swap, {rd(c, loguy), c.edi, rd(c, width)}, self + 0xd1);
				}
				civ3::call(c, civ3_swap, {c.ebx, c.edi, rd(c, width)}, self + 0xdc);
				c.eax = rd(c, loguy);
				// The sizes of the parts as the original compares them, as
				// signed differences.
				c.ecx = c.edi - c.ebx - 1;
				c.edx = c.esi - c.eax;
				if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) {
					c.ecx = rd(c, width);
					c.edx = c.ebx + c.ecx;
					if (c.edx < c.edi) {
						c.edx = rd(c, lows);
						wr(c, lows, c.edx + 4);
						c.edi -= c.ecx;
						c.ecx = rd(c, highs);
						wr(c, stkptr, rd(c, stkptr) + 1);
						wr(c, highs, c.ecx + 4);
						wr(c, c.edx, c.ebx);
						wr(c, c.ecx, c.edi);
					}
					if (c.eax < c.esi) {
						c.ebx = c.eax;
						pop = false;
					}
				} else {
					if (c.eax < c.esi) {
						c.ecx = rd(c, lows);
						wr(c, stkptr, rd(c, stkptr) + 1);
						wr(c, lows, c.ecx + 4);
						wr(c, c.ecx, c.eax);
						c.eax = rd(c, highs);
						wr(c, highs, c.eax + 4);
						wr(c, c.eax, c.esi);
					}
					c.eax = rd(c, width) + c.ebx;
					if (c.eax < c.edi) {
						c.edi -= rd(c, width);
						c.esi = c.edi;
						pop = false;
					}
				}
			}
			if (!pop) continue;
			wr(c, stkptr, rd(c, stkptr) - 1);
			wr(c, lows, rd(c, lows) - 4);
			wr(c, highs, rd(c, highs) - 4);
			if (static_cast<int32_t>(rd(c, stkptr)) < 0) break;
			c.ebx = rd(c, rd(c, lows));
			c.esi = rd(c, rd(c, highs));
		}
	}
	c.ebx = ebx;
	c.esi = esi;
	c.edi = edi;
	c.ebp = ebp;
	c.esp = esp;
	return c.eax;
}
