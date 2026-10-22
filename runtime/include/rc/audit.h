// The stack audit (docs/ARCHITECTURE.md, "Testing aids"): a build option
// (CIV3_STACK_AUDIT, which defines RC_STACK_AUDIT) that finds where
// recompiled code reads stack memory nothing has written since it was freed,
// and scratch registers that a returned function left.
//
// Each guest stack has a shadow with a state per byte: live (written since
// it was last below esp), dead (below esp at some time since), or stale (a
// push of a register that a returned function left, as MSVC reserves a local
// with `push ecx`), with the instruction that wrote it last, the one at
// which it died, and for a push of such a register, its writer. The recompiled code (`recomp --stack-audit`) tells the
// audit the instruction it runs and the registers it reads and writes, and
// every time esp may have risen; guest memory accesses (rc/guest.h) check
// and update the shadow. Each register's parts carry the frame that wrote
// them, so a read of a part that a callee left, or that was in the register
// before a call that kept it, is noted too. The HLE's code runs as "host":
// its reads are not checked, and what it writes through the accessors, or
// tells of with hle::written, is live.
//
// The heap audit, in the same build, finds where code reads bytes of the
// C runtime's heap blocks that nothing wrote since malloc, operator new or
// realloc returned them, or since free (CIV3R_HEAP_AUDIT, docs/re/heap.md).
// The recompiler gives the exe's heap functions a HeapScope, which marks
// what each one hands out or takes back in a shadow of the address space,
// a state per byte; writes clear it, `rep movs` copies it, and reads of
// marked bytes are noted.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace rc {
struct Cpu;
}

namespace rc::audit {

// A byte's state: its kind in the top two bits, and the instruction that
// wrote it below.
inline constexpr uint32_t live = 0, dead = 1u << 30, stale = 2u << 30, kind_mask = 3u << 30;
// The writer of a byte nothing has written, and the flag of a register
// part an import or other host code left (with the call's address); guest
// code is below 0x20000000.
inline constexpr uint32_t never = 0x1FFFFFFF, host = 1u << 29;
// A pushed byte's source: the register pushed, 1 + its number (eax, ecx,
// edx), above the writer of its part.
inline constexpr uint32_t source_register = 30;

struct Frame {
	uint64_t serial; // frames that start later have larger serials
	uint32_t entry_esp;
	uint32_t entry;
	bool heap; // a function of the heap or a wrapper of it (HeapScope)
};

struct Thread {
	uint32_t lo = 0, size = 0;       // the stack, [lo, lo + size)
	std::vector<uint32_t> state;     // per byte: kind | writer
	std::vector<uint32_t> death;     // per byte: the instruction at which it died
	std::vector<int32_t> place;      // per byte: its offset from the writing frame's entry esp
	std::vector<uint32_t> source;    // per byte: a push's register (source_register) | its part's writer, or 0
	uint32_t frame_esp = 0;          // the entry esp of the frame on top
	uint32_t live_lo = 0;            // no byte below it is live
	uint32_t ip = 0;                 // the recompiled instruction that runs, 0 in host code
	uint32_t call = 0;               // the last call, whose callee may be host code
	bool quiet = false;              // a pop of a stale slot, which is noted as the register's
	uint64_t next_serial = 1;
	std::vector<Frame> frames;
	// Per register part (eax, ecx, edx; low byte, high byte, upper half):
	// the serial of the frame that wrote it, the instruction (or host |
	// call), and the calls it lived through unwritten, each of which kept it.
	uint64_t reg_serial[9] = {};
	uint32_t reg_writer[9] = {};
	std::vector<uint32_t> reg_through[9];
	uint32_t reg_used = 0; // the parts a returned function left that the code has read since
	uint32_t in_heap = 0;  // the heap's frames on the stack, whose reads the heap audit leaves out
};

extern thread_local Thread* t;
// Up to four guest addresses whose writers the audit notes
// (CIV3R_STACK_AUDIT_WATCH); unused entries are 0.
extern uint32_t watched[4];
// What the poison option (CIV3R_STACK_AUDIT_POISON) gives the reads it
// changes, or -1: the reads of dead stack, and the merges: the first reads
// of the parts of a register that a returned function left, above a part
// the code replaced itself (`mov cx, [m]; add eax, ecx`); only by the
// instructions in [poison_from, poison_to) (CIV3R_STACK_AUDIT_POISON_AT, all
// by default).
extern int poison_stack, poison_registers;
extern uint32_t poison_from, poison_to;

// The heap audit's shadow, a byte per guest address (heap_unset, heap_freed,
// with heap_copied for what `rep movs` copied), or null when it is off.
inline constexpr uint8_t heap_unset = 1, heap_freed = 2, heap_copied = 4;
extern uint8_t* heap_shadow;

void attach(uint32_t lo, uint32_t size);
void detach();
void read_slow(Thread& s, uint32_t a, uint32_t n);
uint32_t reg_read(Thread& s, uint32_t parts, uint32_t merges, bool push);
void kill(Thread& s, uint32_t esp);
void watch_hit(uint32_t addr);
void poison(uint32_t ip, uint32_t& eax, uint32_t& ecx, uint32_t& edx, uint32_t merges);
void heap_read(Thread& s, uint32_t a, uint32_t n, bool host);
void heap_copy(uint32_t dst, uint32_t src, uint32_t n);
// The heap's blocks, a line each of `base size site live` in hex, and the
// pieces of freed ones that no later block took, as `start size site freed`.
void write_heap_blocks(std::FILE* f);

// Whether any of n bytes at a has a state in the heap's shadow.
inline bool heap_marked(uint32_t a, uint32_t n) {
	const uint8_t* p = heap_shadow + a;
	if (n > 0x100000000ull - a) n = static_cast<uint32_t>(0x100000000ull - a);
	for (; n >= 8; p += 8, n -= 8) {
		uint64_t w;
		std::memcpy(&w, p, 8);
		if (w) return true;
	}
	for (; n; ++p, --n)
		if (*p) return true;
	return false;
}

// Guest memory accesses (rc/guest.h).
inline void on_read(uint32_t a, uint32_t n) {
	Thread* s = t;
	if (!s || !s->ip) return;
	if (heap_shadow && !s->in_heap && heap_marked(a, n)) heap_read(*s, a, n, false);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	for (uint32_t k = 0; k < n && off + k < s->size; ++k)
		if (s->state[off + k] & kind_mask) {
			read_slow(*s, a, n);
			break;
		}
	s->quiet = false;
}
inline void on_write(uint32_t a, uint32_t n) {
	if (heap_shadow && heap_marked(a, n))
		std::memset(heap_shadow + a, 0, n > 0x100000000ull - a ? static_cast<size_t>(0x100000000ull - a) : n);
	Thread* s = t;
	if (!s) return;
	for (uint32_t w : watched)
		if (w - a < n) watch_hit(w);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	for (uint32_t k = 0; k < n && off + k < s->size; ++k) {
		s->state[off + k] = s->ip;
		s->place[off + k] = static_cast<int32_t>(a + k - s->frame_esp);
		s->source[off + k] = 0;
	}
	if (a < s->live_lo) s->live_lo = a;
}

// `rep movs`: a read and a write, but for the heap's shadow, which goes
// with the bytes instead of noting the read (a copy of a structure with
// unset padding), as the reads of what was copied are what matter.
inline void on_copy(uint32_t dst, uint32_t src, uint32_t n) {
	Thread* s = t;
	const uint32_t in_heap = s ? s->in_heap : 0;
	const bool marked = heap_shadow && heap_marked(src, n);
	if (s && marked) ++s->in_heap;
	on_read(src, n);
	if (s && marked) s->in_heap = in_heap;
	on_write(dst, n);
	if (marked) heap_copy(dst, src, n);
}
// What host code reads of guest memory past the accessors (WriteFile's
// buffer), which the heap audit notes as the host's reads (hle::reading).
inline void on_host_read(uint32_t a, uint32_t n) {
	Thread* s = t;
	if (s && heap_shadow && heap_marked(a, n)) heap_read(*s, a, n, true);
}

// The recompiled code's hooks (tools/recomp/lift.py). `rd`, `rp` and `wr`
// are the register parts the instruction reads as values, pushes and
// writes, `keep` those it changes bit by bit (and, or, xor, not), whose
// values stay what they were derived from, and `merges` those it reads that
// can merge with a part below (tools/recomp/registers.py).
inline void insn(uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep, uint32_t merges) {
	Thread* s = t;
	if (!s) return;
	s->ip = ip;
	const uint64_t cur = s->frames.empty() ? 0 : s->frames.back().serial;
	uint32_t left = 0, through = 0;
	for (uint32_t m = rd | rp; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		if (s->reg_serial[p] > cur) left |= 1u << p;
		else if (!s->reg_through[p].empty()) through |= 1u << p;
	}
	if (left | through) {
		// A merged part stays the leftover it was: a later read merges it too.
		uint32_t merged = 0;
		if (rd) merged |= reg_read(*s, rd, merges, false);
		if (rp) merged |= reg_read(*s, rp, merges, true);
		s->reg_used |= left & ~merged;
	}
	for (uint32_t m = wr; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		// A part that the instruction changes bit by bit from what a returned
		// function left (`and al, 0FEh` after the call) is still that
		// function's.
		if (keep >> p & 1 && s->reg_serial[p] > cur) continue;
		s->reg_serial[p] = cur;
		s->reg_writer[p] = ip;
		s->reg_through[p].clear();
		s->reg_used &= ~(1u << p);
	}
}
// After an instruction that may raise esp: what is below it is dead.
inline void freed(uint32_t esp) {
	Thread* s = t;
	if (s && s->live_lo < esp) kill(*s, esp);
}
// Before a call: the callee may be host code.
inline void calling() {
	if (Thread* s = t) {
		s->call = s->ip;
		s->ip = 0;
	}
}
// After a call at `call` returns: what is below esp is dead, and a register
// part that the callee kept is noted as kept through it. `by_host` for an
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
// Before `pop r32` from the slot at esp: a stale slot leaves the register's
// parts to the writer of what was pushed.
void pop(uint32_t esp, uint32_t parts);
// A return: the function's frame is dead and the code that runs next may
// be the host's.
inline void ret(uint32_t esp) {
	freed(esp);
	if (Thread* s = t) s->ip = 0;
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
	std::vector<std::pair<uint32_t, uint8_t>> dead_;
};

// The frame of a recompiled function, from its entry to its return; `heap`
// for a function of the heap or a wrapper of it, which the heap audit
// passes over to find who allocated a block, and whose reads it leaves out.
struct Scope {
	explicit Scope(uint32_t esp, uint32_t entry, bool heap = false) {
		if (Thread* s = t) {
			s->frames.push_back({s->next_serial++, esp, entry, heap});
			outer_ = s->frame_esp;
			s->frame_esp = esp;
			s->in_heap += heap;
		}
	}
	~Scope() {
		if (Thread* s = t) {
			s->in_heap -= s->frames.back().heap;
			s->frames.pop_back();
			s->frame_esp = outer_;
		}
	}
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
// `rep movs` does. The recompiler gives each of the exe's a HeapScope after its
// Scope (tools/recomp/lift.py). The poison option (CIV3R_HEAP_AUDIT_POISON)
// fills what they hand out and what free takes back.
enum class HeapRole { alloc, calloc, realloc, free, copy };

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
