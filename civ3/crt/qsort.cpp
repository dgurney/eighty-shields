// The C runtime's qsort (MSVC 6) and its helpers: a quicksort with the
// middle element as pivot, a selection sort for partitions below 8
// elements, and an explicit stack of partitions instead of recursion.
//
// It is not stable: equal elements end up in an order that depends on the
// exact sequence of comparisons and swaps, which the game's comparators see
// too. So this is the original's algorithm step for step, with the same
// calls of the comparator (a guest function) in the same order.
//
// The calls are made at the originals' depths, with the values the
// originals keep in ebx, esi and edi, which the callees save: later code
// reads some of what swap and shortsort save (tools/recomp/data/kept.json),
// and the game's comparators save them too. None of the three returns
// anything, but each leaves a value in eax that a caller could see, as the
// originals leave it.

#include "civ3/override.h"

namespace {

// Partitions of up to this many elements go to shortsort.
constexpr uint32_t cutoff = 8;

// What the original holds in ebx, esi and edi at a call.
struct Registers {
	uint32_t ebx, esi, edi;
};

// Puts `regs` in ebx, esi and edi for the duration of a call.
class With {
public:
	With(rc::Cpu& c, const Registers& regs) : c_(c), saved_{c.ebx, c.esi, c.edi} {
		c.ebx = regs.ebx;
		c.esi = regs.esi;
		c.edi = regs.edi;
	}
	~With() {
		c_.ebx = saved_.ebx;
		c_.esi = saved_.esi;
		c_.edi = saved_.edi;
	}
	With(const With&) = delete;
	With& operator=(const With&) = delete;

private:
	rc::Cpu& c_;
	const Registers saved_;
};

// A call of the hand-written `fn` at `depth` below the entry esp with
// `regs`, and the comparator's result for the elements `a` and `b`.
uint32_t call(rc::Cpu& c, const Registers& regs, uint32_t depth, rc::HostFn fn, std::initializer_list<uint32_t> args,
              uint32_t ret = rc::return_to_host) {
	const With with(c, regs);
	return civ3::call_at(c, depth, fn, args, ret);
}
int32_t compare(rc::Cpu& c, const Registers& regs, uint32_t depth, uint32_t comp, uint32_t a, uint32_t b) {
	const With with(c, regs);
	return static_cast<int32_t>(civ3::call_indirect_at(c, depth, comp, {a, b}));
}

} // namespace

// Swaps `width` bytes a byte at a time, forwards, as the original does, so
// that overlapping elements come out the same. GOG's later code reads the
// registers it saves: esi, and ebx when it swaps. It leaves its pointer
// past the first element in eax.
CIV3_CDECL(swap) {
	const uint32_t a = A(0), b = A(1), width = A(2);
	civ3::leave(c, -4, c.esi);
	if (a == b || !width) return a;
	civ3::leave(c, -8, c.ebx);
	for (uint32_t k = 0; k < width; ++k) {
		const uint8_t x = rc::rd8(c.mem, b + k), y = rc::rd8(c.mem, a + k);
		rc::wr8(c.mem, a + k, x);
		rc::wr8(c.mem, b + k, y);
	}
	return a + width;
}

// Sorts the elements from `lo` to `hi` (the last one, not one past it) by
// moving the largest to the end, then the largest of the rest, and so on;
// of equal ones the first is the largest. The original keeps the largest in
// ebx, the one it compares in esi and the end in edi, and its first pointer
// (lo + width) in the argument slot of `hi` when there is anything to sort,
// which the caller sees. It leaves what the last swap leaves, or `lo` if
// there is nothing to sort. GOG's later code reads edi, which it saves, and
// what the last call of swap leaves on the stack, its return address
// included.
CIV3_CDECL(shortsort) {
	const uint32_t lo = A(0), width = A(2), comp = A(3);
	uint32_t end = A(1);
	civ3::leave(c, -8, c.edi);
	if (end <= lo) return lo;
	const uint32_t first = lo + width;
	rc::wr32(c.mem, c.esp + 8, first);
	// Below its ebp frame and three saved registers.
	constexpr uint32_t depth = 0x10;
	uint32_t left;
	do {
		uint32_t largest = lo, p = first;
		for (; p <= end; p += width)
			if (compare(c, {largest, p, end}, depth, comp, p, largest) > 0) largest = p;
		left = call(c, {largest, p, end}, depth, civ3_swap, {largest, end, width}, civ3::entries::shortsort + 0x3e);
		end -= width;
	} while (end > lo);
	return left;
}

// The original keeps lo in ebx, hi in esi and the width or the upper
// partition's pointer in edi, the stacks of the partitions still to sort in
// its frame, and its pointers to their tops in the argument slots of `base`
// and `num`, which the caller sees: once the stacks are empty they point one
// entry below them.
CIV3_CDECL(qsort) {
	const uint32_t base = A(0), num = A(1), width = A(2), comp = A(3);
	uint32_t left = c.eax;
	if (num < 2 || !width) return left;
	// Below its ebp frame, 0xF8 bytes of locals and three saved registers;
	// the stacks of highs and lows are at -0x80 and -0xF8 from its ebp.
	constexpr uint32_t depth = 0x108;
	const uint32_t ebp = c.esp - 4;
	uint32_t lows[30], highs[30];
	int32_t top = 0;
	uint32_t lo = base, hi = base + (num - 1) * width;
	for (;;) {
		const uint32_t size = (hi - lo) / width + 1;
		// Whether the partition from lo to hi is done, so that the next one
		// comes off the stacks.
		bool done = true;
		if (size <= cutoff) {
			left = call(c, {lo, hi, width}, depth, civ3_shortsort, {lo, hi, width, comp});
		} else {
			// The middle element is the pivot, swapped to the front.
			left = call(c, {lo, hi, width}, depth, civ3_swap, {lo + (size >> 1) * width, lo, width});
			uint32_t loguy = lo, higuy = hi + width;
			for (;;) {
				for (;;) {
					left = loguy += width;
					if (loguy > hi) break;
					left = static_cast<uint32_t>(compare(c, {lo, hi, higuy}, depth, comp, loguy, lo));
					if (static_cast<int32_t>(left) > 0) break;
				}
				for (;;) {
					higuy -= width;
					if (higuy <= lo) break;
					left = static_cast<uint32_t>(compare(c, {lo, hi, higuy}, depth, comp, higuy, lo));
					if (static_cast<int32_t>(left) < 0) break;
				}
				if (higuy < loguy) break;
				left = call(c, {lo, hi, higuy}, depth, civ3_swap, {loguy, higuy, width});
			}
			call(c, {lo, hi, higuy}, depth, civ3_swap, {lo, higuy, width});
			left = loguy;
			// The parts' sizes as the original compares them, as signed
			// differences: the smaller part is sorted next, the other one
			// pushed.
			if (static_cast<int32_t>(higuy - lo - 1) >= static_cast<int32_t>(hi - loguy)) {
				if (lo + width < higuy) {
					lows[top] = lo;
					highs[top++] = higuy - width;
				}
				if (loguy < hi) {
					lo = loguy;
					done = false;
				}
			} else {
				if (loguy < hi) {
					lows[top] = loguy;
					highs[top++] = hi;
				}
				left = lo + width;
				if (left < higuy) {
					hi = higuy - width;
					done = false;
				}
			}
		}
		if (!done) continue;
		if (--top < 0) break;
		lo = lows[top];
		hi = highs[top];
	}
	rc::wr32(c.mem, c.esp + 4, ebp - 0x80 - 4);
	rc::wr32(c.mem, c.esp + 8, ebp - 0xF8 - 4);
	return left;
}
