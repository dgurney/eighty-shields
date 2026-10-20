// The stack audit (docs/ARCHITECTURE.md, "Testing aids"): a build option
// (CIV3_STACK_AUDIT, which defines RC_STACK_AUDIT) that finds where
// recompiled code reads stack memory nothing has written since it was freed,
// and scratch registers that a returned function left.
//
// Each guest stack has a shadow with a state per byte: live (written since
// it was last below esp), dead (below esp at some time since), or stale (a
// push of a register that a returned function left, as MSVC reserves a local
// with `push ecx`), with the instruction that wrote it last and the one at
// which it died. The recompiled code (`recomp --stack-audit`) tells the
// audit the instruction it runs and the registers it reads and writes, and
// every time esp may have risen; guest memory accesses (rc/guest.h) check
// and update the shadow. Each register's parts carry the frame that wrote
// them, so a read of a part that a callee left, or that was in the register
// before a call that kept it, is noted too. The HLE's code runs as "host":
// its reads are not checked, and what it writes is live.
#pragma once

#include <cstdint>
#include <vector>

namespace rc::audit {

// A byte's state: its kind in the top two bits, and the instruction that
// wrote it (or, stale, the one that left the pushed register) below.
inline constexpr uint32_t live = 0, dead = 1u << 30, stale = 2u << 30, kind_mask = 3u << 30;
// The writer of a byte nothing has written, and the flag of a register
// part an import or other host code left (with the call's address); guest
// code is below 0x20000000.
inline constexpr uint32_t never = 0x1FFFFFFF, host = 1u << 29;

struct Frame {
	uint64_t serial; // frames that start later have larger serials
	uint32_t entry_esp;
	uint32_t entry;
};

struct Thread {
	uint32_t lo = 0, size = 0;       // the stack, [lo, lo + size)
	std::vector<uint32_t> state;     // per byte: kind | writer
	std::vector<uint32_t> death;     // per byte: the instruction at which it died
	uint32_t live_lo = 0;            // no byte below it is live
	uint32_t ip = 0;                 // the recompiled instruction that runs, 0 in host code
	uint32_t call = 0;               // the last call, whose callee may be host code
	bool quiet = false;              // a pop of a stale slot, which is noted as the register's
	uint64_t next_serial = 1;
	std::vector<Frame> frames;
	// Per register part (eax, ecx, edx; low byte, high byte, upper half):
	// the serial of the frame that wrote it, the instruction (or host |
	// call), and the call it lived through unwritten, if any.
	uint64_t reg_serial[9] = {};
	uint32_t reg_writer[9] = {}, reg_through[9] = {};
};

extern thread_local Thread* t;
// Up to four guest addresses whose writers the audit notes
// (CIV3R_STACK_AUDIT_WATCH); unused entries are 0.
extern uint32_t watched[4];

void attach(uint32_t lo, uint32_t size);
void detach();
void read_slow(Thread& s, uint32_t a, uint32_t n);
void reg_read(Thread& s, uint32_t parts, bool push);
void kill(Thread& s, uint32_t esp);
void watch_hit(uint32_t addr);

// Guest memory accesses (rc/guest.h).
inline void on_read(uint32_t a, uint32_t n) {
	Thread* s = t;
	if (!s || !s->ip) return;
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
	Thread* s = t;
	if (!s) return;
	for (uint32_t w : watched)
		if (w - a < n) watch_hit(w);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	for (uint32_t k = 0; k < n && off + k < s->size; ++k) s->state[off + k] = s->ip;
	if (a < s->live_lo) s->live_lo = a;
}

// The recompiled code's hooks (tools/recomp/lift.py). `rd`, `rp` and `wr`
// are the register parts the instruction reads as values, pushes and
// writes (tools/recomp/registers.py, instruction_masks).
inline void insn(uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr) {
	Thread* s = t;
	if (!s) return;
	s->ip = ip;
	const uint64_t cur = s->frames.empty() ? 0 : s->frames.back().serial;
	for (uint32_t m = rd | rp; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		if (s->reg_serial[p] > cur || s->reg_through[p]) {
			if (rd) reg_read(*s, rd, false);
			if (rp) reg_read(*s, rp, true);
			break;
		}
	}
	for (uint32_t m = wr; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		s->reg_serial[p] = cur;
		s->reg_writer[p] = ip;
		s->reg_through[p] = 0;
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
// `push r32` of eax, ecx or edx: the slot at esp is stale where the parts
// pushed were left by a returned function.
void pushed(uint32_t esp, uint32_t parts);
// Before `pop r32` from the slot at esp: a stale slot leaves its producer
// as the writer of the register's parts.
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
// A buffer further up the stack that the host code fills stays dead, and so
// does a byte it writes with the value it had.
class HostCall {
public:
	explicit HostCall(uint32_t esp);
	~HostCall();
	HostCall(const HostCall&) = delete;
	HostCall& operator=(const HostCall&) = delete;

private:
	std::vector<std::pair<uint32_t, uint8_t>> dead_;
};

// The frame of a recompiled function, from its entry to its return.
struct Scope {
	explicit Scope(uint32_t esp, uint32_t entry) {
		if (Thread* s = t) s->frames.push_back({s->next_serial++, esp, entry});
	}
	~Scope() {
		if (Thread* s = t) s->frames.pop_back();
	}
	Scope(const Scope&) = delete;
	Scope& operator=(const Scope&) = delete;
};

} // namespace rc::audit
