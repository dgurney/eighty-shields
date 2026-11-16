// The stack audit (docs/ARCHITECTURE.md, "Testing aids"): a build option
// (CIV3_STACK_AUDIT, which defines RC_STACK_AUDIT) that finds where
// recompiled code reads stack memory nothing has written since it was freed,
// and scratch registers that a returned function left.
//
// Each byte of a guest stack has a kind: live (written since it was last
// below esp), dead (below esp at some time since), or stale (a push of a
// register that a returned function left, as MSVC reserves a local with
// `push ecx`). The kinds are in the shadow, a byte per guest address that
// is 0 where the audit has nothing to say, so that a guest access checks or
// clears it inline and calls the audit only where it is not 0. With a log
// (CIV3R_STACK_AUDIT) each stack byte also has its detail: the instruction
// that wrote it last and the frame it did so in, the one at which it died,
// and for a push of such a register, its writer. The recompiled code
// (`recomp --stack-audit`) gives its accesses and hooks the address of their
// instruction (the helpers of rc/guest.h take it from insn_ip), holds the register parts it writes in its locals until it
// tells them (flush) before a call, a return or a jump out of the function,
// and tells every time esp may have risen; guest memory accesses
// (rc/guest.h) check and update the shadow. Each register part is in a mask
// by the frame that wrote it, relative to the frame on top (Thread), so a
// read of a part that a callee left is noted too, and with a log, one that
// was in the register before a call that kept it. The HLE's code runs as "host":
// its reads are not checked, and what it writes through the accessors, or
// tells of with hle::written, is live.
//
// The heap audit, in the same build, finds where code reads bytes of the
// C runtime's heap blocks that nothing wrote since malloc, operator new or
// realloc returned them, or since free (CIV3R_HEAP_AUDIT, docs/re/heap.md).
// The recompiler gives the exe's heap functions a HeapScope, which marks
// what each one hands out or takes back in the same shadow, a state per
// byte; writes clear it, `rep movs` copies it, and reads of marked bytes are
// noted.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <vector>

namespace rc {
struct Cpu;
}

namespace rc::audit {

// A stack byte's kind as the log gives it.
inline constexpr uint32_t live = 0, dead = 1u << 30, stale = 2u << 30;
// The writer of a byte nothing has written, and the flag of a register
// part an import or other host code left (with the call's address); guest
// code is below 0x20000000.
inline constexpr uint32_t never = 0x1FFFFFFF, host = 1u << 29;
// A pushed byte's source: the register pushed, 1 + its number (eax, ecx,
// edx), above the writer of its part.
inline constexpr uint32_t source_register = 30;

struct Frame {
	uint32_t entry_esp;
	uint32_t entry;
	// The caller's Thread::left and Thread::own when the frame started.
	uint32_t left, own;
	bool heap; // a function of the heap or a wrapper of it (HeapScope)
};

// The register parts' bits (eax, ecx, edx; low byte, high byte, upper half).
inline constexpr uint32_t all_parts = 0x1FF;

struct Thread {
	uint32_t lo = 0, size = 0;       // the stack, [lo, lo + size)
	// Per byte, with a log only (the detail): the writer, and above it the
	// entry esp of the frame that wrote it, whose offset from it the log
	// gives (for a byte nothing wrote, its own address); and the instruction
	// at which it last went from another kind to dead.
	std::vector<uint64_t> wrote;
	std::vector<uint32_t> death;
	// Per byte, where the shadow has stack_sourced: a push's register
	// (source_register) | its part's writer. Kept without a log too, as pop
	// gives the register that writer.
	std::vector<uint32_t> source;
	// The bytes HostCalls on the stack took to be dead or stale, with their
	// values, as a stack of their own.
	std::vector<std::pair<uint32_t, uint8_t>> host_dead;
	uint32_t call = 0;               // the last call, whose callee may be host code
	bool quiet = false;              // a pop of a stale slot, which is noted as the register's
	std::vector<Frame> frames;
	// Who wrote each register part, as masks of the parts, relative to the
	// frame on top (or, with none, to the thread's start):
	// - forever: host code (an import's call, which may have written any)
	//   or the pop of a stale slot, which leaves the part to the pushed
	//   value's writer; a leftover in every frame until a write;
	// - left: a frame that started after the one on top and has returned,
	//   a callee of it or a callee's callee;
	// - own: the frame on top;
	// - none of them: a frame further down, or an earlier callee of one,
	//   which the frame on top got the part from.
	// They are disjoint. This is the order of the frames' starts: give each
	// frame a serial, larger for a later start, and each part the serial of
	// its writer's frame (the largest for forever); then left | forever are
	// the parts whose serial is above the top frame's, own those whose
	// serial is the top frame's, and the rest those below it, which are the
	// only comparisons the audit makes. A write makes the part own. A frame
	// that starts has the largest serial: no part is left or own in it, and
	// it saves the caller's left and own. When it returns, a part it or its
	// callees wrote (its own | left) has a serial at least its own, above
	// the caller's: the caller's left, unless forever since. Any other part
	// has the serial it had at the frame's start, and so the class it had
	// in the caller then: the saved left and own, less what is forever now.
	uint32_t suspect = 0; // left | forever | thru: the parts whose reads and writes take the hooks' slow paths
	uint32_t left = 0, forever = 0, own = all_parts;
	uint32_t thru = 0;     // the parts whose reg_through is not empty
	uint32_t reg_used = 0; // the parts a returned function left that the code has read since
	uint32_t in_heap = 0;  // the heap's frames on the stack, whose reads the heap audit leaves out
	// Per part: the instruction that wrote it (or host | call), read only
	// while the part is left or forever, and with a log, the calls it lived
	// through unwritten, each of which kept it (without one, thru stays 0).
	uint32_t reg_writer[9] = {};
	std::vector<uint32_t> reg_through[9];
};

// constinit, as is insn_ip, so that the recompiled code reads it without a
// test for an initialization it does not have.
extern constinit thread_local Thread* t;
// The instruction whose accesses the hooks of rc/guest.h's accessors with a
// plain address take them to be: 0 in host code, else the recompiled
// instruction that runs a helper of guest.h's that accesses memory (`rep
// movs`, an atomic), which tells it with at() first. The recompiled code's
// own accesses and hooks are given their instruction instead (rd32_at,
// freed), as a store at every instruction cost a tenth of the run.
extern constinit thread_local uint32_t insn_ip;
// Up to four guest addresses whose writers the audit notes
// (CIV3R_STACK_AUDIT_WATCH); unused entries are 0.
extern uint32_t watched[4];
// Whether any is set: a write checks them only then, or where it takes in
// address 0, which the unused entries are.
extern bool watching;
// What the poison option (CIV3R_STACK_AUDIT_POISON) gives the reads it
// changes, or -1: the reads of dead stack, and the merges: the first reads
// of the parts of a register that a returned function left, above a part
// the code replaced itself (`mov cx, [m]; add eax, ecx`); only by the
// instructions in [poison_from, poison_to) (CIV3R_STACK_AUDIT_POISON_AT, all
// by default).
extern int poison_stack, poison_registers;
extern uint32_t poison_from, poison_to;

// The shadow: a byte per guest address and 8 past the end, so that an access
// of up to 8 bytes reads its shadow as one load. The heap audit's states
// (heap_unset, heap_freed, heap_own, with heap_copied for what `rep movs` copied); a
// stack byte's kind (stack_dead, stack_stale, and stack_sourced where it has
// a push's source, which a stale byte that died keeps); and slow_write on
// the watched addresses (CIV3R_STACK_AUDIT_WATCH) and past the end, so that
// the writes there, and those that wrap around, take the out-of-line path.
// A stack byte's kind is set and read only by the thread whose stack it is
// in, as the audit follows each thread's own stack.
inline constexpr uint8_t heap_unset = 1, heap_freed = 2, heap_copied = 4, heap_bits = 7;
// A debug heap's own bytes of a live block, its header and guard
// (HeapRole::debug_alloc): the two states at once, which nothing else is.
inline constexpr uint8_t heap_own = heap_unset | heap_freed;
inline constexpr uint8_t stack_dead = 8, stack_stale = 16, stack_sourced = 32, stack_bits = 56;
inline constexpr uint8_t slow_write = 64;
// Mapped by memory_init.
extern constinit uint8_t* shadow;
// The shadow when the heap audit is on, else null.
extern uint8_t* heap_shadow;
// Whether the audit keeps the stack bytes' detail, for the log.
extern bool detail;

// What the inline hooks need of the thread, apart from Thread as insn_ip
// is: the stack bytes a write clears the kind of itself, [lo, lo + span)
// (none, and every address only goes by the shadow, before attach or while
// a watch is set without a log), whether the audit keeps the detail of
// those writes (with a log), live_lo, below which no byte of the stack is
// live, and the esp below which freed_by kills inline, lo + kill_span (none
// before attach). With a log, the stack's last 7 bytes have slow_write, so
// that every write from below lo + span is all in the stack and every other
// write to the stack is seen by write_hook; and the detail's arrays are here
// for the inline writes (wrote; while a watch is set, every stack byte has
// slow_write and span is 0) and kills (death).
struct Fast {
	uint32_t lo = 0, span = 0, live_lo = 0xFFFFFFFF;
	bool detail = false;
	uint32_t kill_span = 0;
	// The entry esp of the frame on top, 0 with none.
	uint32_t frame_esp = 0;
	// Thread::wrote and death, less lo elements, so that an address is their
	// index.
	uintptr_t wrote = 0, death = 0;
};
// The most that freed_by takes esp to rise by.
inline constexpr uint32_t max_freed_by = 32;
extern constinit thread_local Fast fast;

void map_shadow();
void attach(uint32_t lo, uint32_t size);
void detach();
// `ip` here and below: the instruction that runs, 0 in host code.
void read_slow(Thread& s, uint32_t a, uint32_t n, uint32_t ip);
uint32_t reg_read(Thread& s, uint32_t parts, uint32_t merges, bool push, uint32_t pending, uint32_t ip);
void kill(uint32_t esp, uint32_t ip);
void watch_hit(uint32_t addr, uint32_t ip);
// eax and ecx (in the upper half), and edx: in two registers, as a struct
// built in memory and read back whole would stall on the stores.
struct Registers {
	uint64_t eax_ecx;
	uint32_t edx;
};
Registers poison_regs(uint32_t ip, uint32_t eax, uint32_t ecx, uint32_t edx, uint32_t merges, uint32_t pending);
void heap_read(Thread& s, uint32_t a, uint32_t n, bool host, uint32_t ip);
void heap_copy(uint32_t dst, uint32_t src, uint32_t n);
// The heap's blocks, a line each of `base size site live` in hex, and the
// pieces of freed ones that no later block took, as `start size site freed`.
void write_heap_blocks(std::FILE* f);

// Whether any of n bytes at a has a state of the heap's.
inline bool heap_marked(uint32_t a, uint32_t n) {
	constexpr uint64_t bits = heap_bits * 0x0101010101010101ull;
	const uint8_t* p = shadow + a;
	// An access of up to 8 bytes (all but `rep movs`) as one load: the shadow
	// spans the address space, so the 8 bytes from a are in it.
	if (n <= 8 && a <= 0xFFFFFFF8u) {
		uint64_t w;
		std::memcpy(&w, p, 8);
		return (n == 8 ? w & bits : w & bits & ((uint64_t{1} << 8 * n) - 1)) != 0;
	}
	if (n > 0x100000000ull - a) n = static_cast<uint32_t>(0x100000000ull - a);
	for (; n >= 8; p += 8, n -= 8) {
		uint64_t w;
		std::memcpy(&w, p, 8);
		if (w & bits) return true;
	}
	for (; n; ++p, --n)
		if (*p & heap_bits) return true;
	return false;
}

// Guest memory accesses (rc/guest.h), out of line: what the hooks do where
// the shadow is not 0, or for an access of another size than 1, 2, 4 or 8.
void read_hook(uint32_t a, uint32_t n, uint32_t ip);
void write_hook(uint32_t a, uint32_t n, uint32_t ip);
// `rep movs`, by insn_ip.
void copy_hook(uint32_t dst, uint32_t src, uint32_t n);

#if defined(_MSC_VER) && !defined(__clang__)
#define RC_AUDIT_INLINE __forceinline
#else
#define RC_AUDIT_INLINE [[gnu::always_inline]] inline
#endif

// The n bytes of the shadow at a as one word, for n of 1, 2, 4 or 8.
template <uint32_t n> RC_AUDIT_INLINE auto shadow_word(uint32_t a) {
	using W = std::conditional_t<n == 1, uint8_t, std::conditional_t<n == 2, uint16_t,
	                             std::conditional_t<n == 4, uint32_t, uint64_t>>>;
	W w;
	std::memcpy(&w, shadow + a, n);
	return w;
}

// A read is the audit's only where its shadow has something: everything
// else it does to a read concerns a byte that has (a dead or stale stack
// byte, a marked heap byte), but for pop's quiet, which pop sets only before
// reading a stale byte, whose read clears it.
// By `ip`, or by insn_ip without it.
template <uint32_t n> RC_AUDIT_INLINE void read_n(uint32_t a, uint32_t ip) {
	if constexpr (n == 1 || n == 2 || n == 4 || n == 8) {
		if (shadow_word<n>(a)) [[unlikely]]
			read_hook(a, n, ip);
	} else {
		read_hook(a, n, ip);
	}
}
template <uint32_t n> RC_AUDIT_INLINE void read_n(uint32_t a) {
	if constexpr (n == 1 || n == 2 || n == 4 || n == 8) {
		if (shadow_word<n>(a)) [[unlikely]]
			read_hook(a, n, insn_ip);
	} else {
		read_hook(a, n, insn_ip);
	}
}

// A write to the thread's own stack makes the bytes live, which without a
// log is all the audit keeps of it (and live_lo); elsewhere, a write where
// the shadow is 0 changes nothing: it would clear the heap's states, and a
// stack byte it would make live is live already, and so above live_lo. By
// `ip`, or by insn_ip without it.
template <uint32_t n, class Ip> RC_AUDIT_INLINE void write_n_by(uint32_t a, Ip ip) {
	if constexpr (n == 1 || n == 2 || n == 4 || n == 8) {
		Fast& f = fast;
		if (a - f.lo < f.span) {
			if (f.detail) [[unlikely]] {
				// The writer and the frame: the same record for each byte, so
				// stored as pairs, which the compilers make one vector store.
				std::memset(shadow + a, 0, n);
				const uint64_t r = ip() | uint64_t{f.frame_esp} << 32;
				uint64_t* w = reinterpret_cast<uint64_t*>(f.wrote + uintptr_t{a} * 8);
				if constexpr (n == 1) {
					*w = r;
				} else {
					const uint64_t pair[2] = {r, r};
					for (uint32_t k = 0; k < n; k += 2) std::memcpy(w + k, pair, 16);
				}
				if (a < f.live_lo) f.live_lo = a;
				return;
			}
			std::memset(shadow + a, 0, n);
			if (a < f.live_lo) f.live_lo = a;
			return;
		}
		if (shadow_word<n>(a)) [[unlikely]]
			write_hook(a, n, ip());
	} else {
		write_hook(a, n, ip());
	}
}
template <uint32_t n> RC_AUDIT_INLINE void write_n(uint32_t a, uint32_t ip) {
	write_n_by<n>(a, [ip] { return ip; });
}
template <uint32_t n> RC_AUDIT_INLINE void write_n(uint32_t a) {
	write_n_by<n>(a, [] { return insn_ip; });
}

inline void on_read(uint32_t a, uint32_t n) { read_hook(a, n, insn_ip); }
inline void on_write(uint32_t a, uint32_t n) { write_hook(a, n, insn_ip); }

// `rep movs`: a read and a write, but for the heap's shadow, which goes
// with the bytes instead of noting the read (a copy of a structure with
// unset padding), as the reads of what was copied are what matter.
inline void on_copy(uint32_t dst, uint32_t src, uint32_t n) { copy_hook(dst, src, n); }
// What host code reads of guest memory past the accessors (WriteFile's
// buffer), which the heap audit notes as the host's reads (hle::reading).
inline void on_host_read(uint32_t a, uint32_t n) {
	Thread* s = t;
	if (s && heap_shadow && heap_marked(a, n)) heap_read(*s, a, n, true, 0);
}

// The recompiled code's hooks (tools/tester/crates/recomp/src/lift.rs). `rd`, `rp` and `wr`
// are the register parts the instruction reads as values, pushes and
// writes, `keep` those it changes bit by bit (and, or, xor, not), whose
// values stay what they were derived from, and `merges` those it reads that
// can merge with a part below (tools/tester/crates/recomp/src/registers.rs).
// A function of its own: inlined at every instruction, the whole hook makes
// the recompiled code's giant functions take several times the memory and
// time to compile, and even its common case alone (a test and the stores of
// an instruction that only writes) made them slower. The hooks that are
// inlined are tests whose taken side is rare or a few stores (the accesses,
// reads_in, flush, push_in, pop_in, freed_by), with what else they do out
// of line.
void insn(uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep, uint32_t merges);
// Before an instruction that accesses memory through a helper of rc/guest.h
// (insn_ip).
inline void at(uint32_t ip) { insn_ip = ip; }

// insn's work, split up for a recompiled body that holds in locals what of
// the registers' state changes only at its calls, returns and pops (lift.rs,
// audit_insn): `sus`, the thread's suspect as of its last load
// (suspect_of); `pend`, the parts the body has written since it last told
// the thread (flush), which are the frame's own; and `w`, the last writer of
// each of those. An instruction tests only its reads of the other parts,
// which merged() takes `pend` as the frame's for, and the writes are told
// at flush, before anything that looks at them. In the common case each is
// a test of locals, which the compiler folds where it knows `pend`.
RC_AUDIT_INLINE uint32_t suspect_of(const Thread* s) { return s ? s->suspect : 0; }
// The parts of `merges` above a part of their register in `merges & mine`
// (the high byte above the low one, the upper half above either): those
// that merged() may find merged, as it also asks that a part below be one
// the instruction reads that the frame has (`mine`).
RC_AUDIT_INLINE uint32_t merge_above(uint32_t merges, uint32_t mine) {
	const uint32_t low = merges & mine;
	return merges & ((low << 1 & 0222) | ((low << 1 | low << 2) & 0444));
}
// Whether anything reads what the register hooks find: the log, and the
// registers' poison, which reads merged(). Without either, the parts' state
// decides nothing: pushed() marks a slot stale that its push made live, and
// a stale byte differs from a live one only in the log (the stack poison
// changes dead bytes, and a stale byte dies as a live one does), as a pop
// of it only gives the register to the slot's writer. A body then holds no
// thread (reg_thread), and its register hooks do nothing.
extern bool track_registers;
RC_AUDIT_INLINE Thread* reg_thread() { return track_registers ? t : nullptr; }
void reads_suspect(Thread& s, uint32_t ip, uint32_t rd, uint32_t rp, uint32_t merges, uint32_t pending);
RC_AUDIT_INLINE void reads_in(Thread* s, uint32_t sus, uint32_t pend, uint32_t ip, uint32_t rd, uint32_t rp,
                              uint32_t merges) {
	if ((rd | rp) & ~pend & sus) [[unlikely]]
		reads_suspect(*s, ip, rd & ~pend, rp & ~pend, merges, pend);
}
// What a write changes of a part that is suspect, wrote and insn the rest:
// inlined, as the write of a part that a call left, the first after the
// call, is common enough that the call cost a tenth of the run; the calls
// it kept, which only a log has, apart.
void wrote_through(Thread& s, uint32_t parts);
RC_AUDIT_INLINE void wrote_suspect(Thread& s, uint32_t parts) {
	if (s.thru & parts) [[unlikely]]
		wrote_through(s, parts);
	s.left &= ~parts;
	s.forever &= ~parts;
	s.suspect &= ~parts;
}
// The body's writes of `pend`, with their writers, told to the thread, which
// then has nothing pending; `sus` is its suspect afterwards. With no thread,
// none of the hooks does anything.
RC_AUDIT_INLINE void flush(Thread* s, uint32_t& pend, uint32_t& sus, const uint32_t (&w)[9]) {
	if (!pend) return;
	if (s) [[likely]] {
		if (s->suspect & pend) [[unlikely]]
			wrote_suspect(*s, pend);
		s->own |= pend;
		s->reg_used &= ~pend;
		// Unrolled by hand: as a loop, GCC keeps it, and with it `w` in
		// memory, where the body's writes then store.
		if (pend & 0x001) s->reg_writer[0] = w[0];
		if (pend & 0x002) s->reg_writer[1] = w[1];
		if (pend & 0x004) s->reg_writer[2] = w[2];
		if (pend & 0x008) s->reg_writer[3] = w[3];
		if (pend & 0x010) s->reg_writer[4] = w[4];
		if (pend & 0x020) s->reg_writer[5] = w[5];
		if (pend & 0x040) s->reg_writer[6] = w[6];
		if (pend & 0x080) s->reg_writer[7] = w[7];
		if (pend & 0x100) s->reg_writer[8] = w[8];
		sus = s->suspect;
	}
	pend = 0;
}
// After an instruction at `ip` that may raise esp: what is below it is
// dead. (live_lo is above every address on a thread the audit does not
// follow.) Without `ip`, by insn_ip (host code, a resume's entry).
inline void freed(uint32_t esp, uint32_t ip) {
	if (fast.live_lo < esp) kill(esp, ip);
}
inline void freed(uint32_t esp) {
	if (fast.live_lo < esp) kill(esp, insn_ip);
}
// freed after an instruction that raised esp by n, from old = esp - n (pop,
// `add esp, n`, a return), up to max_freed_by: mostly live_lo is old (the
// push's or the last kill's), and kill's work is that of the n bytes, which
// is inlined without a log. Where live_lo is above old, the bytes from old
// to it are dead already, which kill leaves as they are; and so where it is
// at or above esp, in which case freed kills nothing, and live_lo, lowered
// to esp, is still below no live byte.
template <uint32_t n> RC_AUDIT_INLINE void freed_by(uint32_t esp, uint32_t ip) {
	static_assert(n > 0 && n <= max_freed_by);
	Fast& f = fast;
	const uint32_t old = esp - n;
	if (f.live_lo >= old && old - f.lo < f.kill_span) [[likely]] {
		// As kill does it: a byte that was not dead dies at ip; a stale byte
		// that dies keeps its source.
		uint8_t* p = shadow + old;
		if (f.detail) [[unlikely]] {
			uint32_t* d = reinterpret_cast<uint32_t*>(f.death + uintptr_t{old} * 4);
			for (uint32_t k = 0; k < n; ++k) {
				const uint32_t was = 0u - ((p[k] & stack_dead) != 0);
				d[k] = (d[k] & was) | (ip & ~was);
			}
		}
		const auto die = [&]<class W>(W, uint32_t k) {
			constexpr W stale_w = static_cast<W>(stack_stale * 0x0101010101010101ull);
			constexpr W dead_w = static_cast<W>(stack_dead * 0x0101010101010101ull);
			W w;
			std::memcpy(&w, p + k, sizeof(W));
			w = static_cast<W>((w & ~stale_w) | dead_w);
			std::memcpy(p + k, &w, sizeof(W));
		};
		uint32_t k = 0;
		for (; k + 8 <= n; k += 8) die(uint64_t{}, k);
		if (n - k >= 4) die(uint32_t{}, k), k += 4;
		if (n - k >= 2) die(uint16_t{}, k), k += 2;
		if (n - k >= 1) die(uint8_t{}, k);
		f.live_lo = esp;
		return;
	}
	freed(esp, ip);
}
// Before the call at `ip`: the callee may be host code.
inline void calling(uint32_t ip) {
	if (Thread* s = t) s->call = ip;
	insn_ip = 0;
}
// After a call at `call` returns: what is below esp is dead, and with a log,
// a register part that the callee kept is noted as kept through it. `by_host` for an
// import or a hand-written function, whose writes to the registers the audit
// does not see, so that all of them are taken to be the callee's. (A host
// function that an indirect call reaches tells rc::call_indirect.)
void returned(uint32_t esp, uint32_t call, bool by_host);
// After a host function that the recompiled call at `call` reached through
// a pointer returns (rc::call_indirect).
void host_returned(uint32_t call);
// After `push r32` of eax, ecx or edx: the slot at esp is stale where the
// parts pushed were left by a returned function, whose writer it notes.
void pushed(uint32_t esp, uint32_t parts);
// pushed, of the parts not in `pend` (reads_in), with the test of whether
// any of them may be a returned function's inlined.
RC_AUDIT_INLINE void push_in(uint32_t sus, uint32_t pend, uint32_t esp, uint32_t parts) {
	if (parts & ~pend & sus) [[unlikely]]
		pushed(esp, parts & ~pend);
}
// Before `pop r32` from the slot at esp: a stale slot leaves the register's
// parts to the writer of what was pushed.
void pop(uint32_t esp, uint32_t parts);
// pop in a body (reads_in) that has put the pop's write of the register's
// `parts`, at `ip`, in `pend`: where the slot has no stale byte pop changes
// nothing; else pop_stale tells the thread that write and then pop's, and
// the parts are no longer pending.
uint32_t pop_stale(Thread& s, uint32_t esp, uint32_t parts, uint32_t ip);
RC_AUDIT_INLINE void pop_in(Thread* s, uint32_t& pend, uint32_t& sus, uint32_t esp, uint32_t parts, uint32_t ip) {
	if (s && shadow_word<4>(esp) & stack_stale * 0x01010101u) [[unlikely]] {
		pend &= ~pop_stale(*s, esp, parts, ip);
		sus = s->suspect;
	}
}
// Before an instruction that reads `merges`: the poison option's
// (CIV3R_STACK_AUDIT_POISON) merges of eax, ecx and edx. The registers go to
// poison_regs and back by value, as references would keep them in memory
// in the whole function, and the test of the option is inlined: called at
// every instruction that reads them, the call cost more than the rest of
// the hooks; so is, with the option, the test of whether a part above a
// register's low byte that the instruction reads is another frame's, above
// one it reads that the frame has (merge_above; `pending` as for reads):
// after a call, most reads are of a whole register the callee left.
RC_AUDIT_INLINE void poison(uint32_t ip, uint32_t& eax, uint32_t& ecx, uint32_t& edx, uint32_t merges,
                            uint32_t pending) {
	if (poison_registers < 0) [[likely]]
		return;
	const Thread* s = t;
	if (!s) return;
	const uint32_t others = s->left | s->forever;
	if (!(merge_above(merges, ~others | pending) & others & ~pending)) return;
	const Registers r = poison_regs(ip, eax, ecx, edx, merges, pending);
	eax = static_cast<uint32_t>(r.eax_ecx);
	ecx = static_cast<uint32_t>(r.eax_ecx >> 32);
	edx = r.edx;
}
// A return at `ip`: the function's frame is dead and the code that runs
// next may be the host's. ret_by for one that raised esp by n (freed_by).
inline void ret(uint32_t esp, uint32_t ip) {
	freed(esp, ip);
	insn_ip = 0;
}
template <uint32_t n> RC_AUDIT_INLINE void ret_by(uint32_t esp, uint32_t ip) {
	freed_by<n>(esp, ip);
	insn_ip = 0;
}

// A call of host code (an import, or a host function that rc::call_indirect
// reaches) from the recompiled function on top of the stack: the host code
// writes guest memory past rc/guest.h too (ReadFile reads into it), so the
// dead and stale bytes of the caller's frame, and of the 0x40 bytes above it
// where its arguments mostly are, that the call changes are live afterwards.
// Further up the stack, only what the HLE tells of (hle::written) is, and a
// byte it writes with the value it had stays dead.
class HostCall {
public:
	explicit HostCall(uint32_t esp);
	~HostCall();
	HostCall(const HostCall&) = delete;
	HostCall& operator=(const HostCall&) = delete;

private:
	// The call's entries in Thread::host_dead, [from_, to_); none without a
	// frame on the stack.
	bool active_ = false;
	uint32_t from_ = 0, to_ = 0;
};

// The frame of a recompiled function, from its entry to its return; `heap`
// for a function of the heap or a wrapper of it, which the heap audit
// passes over to find who allocated a block, and whose reads it leaves out.
struct Scope {
	explicit Scope(uint32_t esp, uint32_t entry, bool heap = false);
	~Scope();
	Scope(const Scope&) = delete;
	Scope& operator=(const Scope&) = delete;

private:
	uint32_t outer_ = 0;
};

// What a heap function does to the blocks it is called with and returns
// (cdecl arguments, the result in eax): `alloc` (_heap_alloc) hands out
// `size` unset bytes, `calloc` count * size written ones, `realloc` moves a
// block's states with it and hands out the rest unset, and `free` takes a
// block back; `copy` (memcpy, memmove) copies the states with the bytes, as
// `rep movs` does. jgl.dll's debug C runtime has its own two:
// `debug_alloc` (_heap_alloc_dbg) hands out `size` unset bytes after its
// fill, between its header of debug_header bytes and its guard of
// debug_guard, which are the heap's own; `debug_free` (_free_dbg) takes a
// block back, header and guard too, once the runtime has filled it and
// handed it to HeapFree, which is when the bytes stop being written. The
// recompiler gives each of the modules' a HeapScope after its Scope
// (tools/tester/crates/recomp/src/lift.rs). The poison option
// (CIV3R_HEAP_AUDIT_POISON) fills what they hand out, the debug runtime's
// over its own fill (0xCD), and what free takes back; not what debug_free
// does, whose fill (0xDD) the runtime writes after the scope begins, and
// whose block HeapFree's links are in by its end (docs/re/heap.md).
enum class HeapRole { alloc, calloc, realloc, free, copy, debug_alloc, debug_free };
inline constexpr uint32_t debug_header = 0x20, debug_guard = 4;

class HeapScope {
public:
	HeapScope(const Cpu& c, HeapRole role);
	~HeapScope();
	HeapScope(const HeapScope&) = delete;
	HeapScope& operator=(const HeapScope&) = delete;

private:
	const Cpu& c_;
	HeapRole role_;
	uint32_t block_ = 0, size_ = 0; // the arguments
	uint32_t old_size_ = 0;         // realloc's block's size
	std::vector<uint8_t> old_;      // and its states, or those of copy's source
};

} // namespace rc::audit
