// The C runtime's abort and signals (MSVC 6, multithreaded): raise, with
// the actions of the signals that are not exceptions in globals and those
// of the exceptions in the thread's data block's action table.
//
// Only the C++ runtime's terminate calls abort, and nothing else reaches
// these, so in the game they never run.
//
// Like the rest of the runtime's hand-written functions these keep the
// original's frames (civ3::push): their saved registers, return addresses
// (the entry plus the offset after each call), the registers their callees
// see and what they leave in ecx.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_getptd);
CIV3_HAND_WRITTEN(_exit);
CIV3_HAND_WRITTEN(_NMSG_WRITE);
CIV3_HAND_WRITTEN(raise);
CIV3_HAND_WRITTEN(siglookup);

namespace {

// The signal actions' lock (_SIGNAL_LOCK), and abort's runtime error
// (_RT_ABORT).
constexpr uint32_t signal_lock = 1, rt_abort = 0xa;
// Signals and their actions (signal.h), and the thread's data block's
// action table, exception pointers and FPE code, which raise sets to
// _FPE_EXPLICITGEN for a SIGFPE it raises.
constexpr uint32_t sigint = 2, sigill = 4, sigfpe = 8, sigsegv = 11, sigterm = 15, sigbreak = 21, sigabrt = 22;
constexpr uint32_t sig_dfl = 0, sig_ign = 1;
constexpr uint32_t ptd_xcptacttab = 0x50, ptd_tpxcptinfoptrs = 0x54, ptd_tfpecode = 0x58, fpe_explicitgen = 0x8c;
// The exception action table's entries {xcptnum, sigdes, action}.
constexpr uint32_t act_size = 12, act_sigdes = 4, act_action = 8;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

} // namespace

// The message, SIGABRT, then _exit(3).
CIV3_CDECL(abort) {
	constexpr uint32_t self = civ3::entries::abort;
	civ3::push(c, rt_abort);
	civ3::call(c, civ3__NMSG_WRITE, {}, self + 7);
	civ3::push(c, sigabrt);
	civ3::call(c, civ3_raise, {}, self + 0xe);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	civ3::call(c, civ3__exit, {3}, self + 0x17);
	rc::trap(c, self + 0x17, "_exit returned");
}

// The entry of the action table `table` for signal `sig`, or 0. The original
// leaves the table's end in ecx and the table in edx.
CIV3_CDECL(siglookup) {
	const uint32_t sig = A(0), table = A(1);
	c.edx = table;
	c.ecx = rd(c, civ3::globals::_XcptActTabCount);
	civ3::push(c, c.esi);
	c.esi = sig;
	const bool first = rd(c, c.edx + act_sigdes) == c.esi;
	civ3::push(c, c.edi);
	c.eax = c.edx;
	if (!first) {
		c.edi = c.edx + c.ecx * act_size;
		do c.eax += act_size;
		while (c.eax < c.edi && rd(c, c.eax + act_sigdes) != c.esi);
	}
	c.ecx = c.edx + c.ecx * act_size;
	const uint32_t r = c.eax < c.ecx && rd(c, c.eax + act_sigdes) == c.esi ? c.eax : 0;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// Raises signal `sig`: SIGINT, SIGBREAK, SIGABRT and SIGTERM by their
// global actions, under the signal lock, SIGILL, SIGFPE and SIGSEGV by the
// thread's action table. SIG_IGN does nothing, SIG_DFL ends the process with
// _exit(3), and a handler is reset to SIG_DFL (for SIGFPE, every
// floating-point action) and called, for the exceptions with the thread's
// exception pointers cleared and SIGFPE with _FPE_EXPLICITGEN. Returns 0, or
// -1 for a signal it does not know.
CIV3_CDECL(raise) {
	constexpr uint32_t self = civ3::entries::raise;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xc;
	const uint32_t sig_slot = c.ebp + 8, locked = c.ebp - 4, saved_pointers = c.ebp - 8, saved_fpecode = c.ebp - 0xc;
	const uint32_t sig = rd(c, sig_slot);
	rc::wr32(c.mem, locked, 0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	uint32_t action = 0;
	switch (sig) {
	case sigint: action = civ3::globals::ctrlc_action; break;
	case sigbreak: action = civ3::globals::ctrlbreak_action; break;
	case sigabrt: action = civ3::globals::abort_action; break;
	case sigterm: action = civ3::globals::term_action; break;
	case sigill:
	case sigfpe:
	case sigsegv: break;
	default: {
		// What the comparisons' dec and sub leave, then or eax, -1.
		const uint32_t r = 0xFFFFFFFFu;
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		c.ebx = civ3::pop(c);
		c.esp = c.ebp;
		c.ebp = civ3::pop(c);
		return r;
	}
	}
	if (action) {
		c.eax = 0;
		c.ebx = rd(c, action);
		c.edi = action;
		civ3::push(c, signal_lock);
		rc::wr32(c.mem, locked, 1);
		civ3::call(c, civ3__lock, {}, self + 0x94);
		c.esi = rd(c, sig_slot);
		c.ecx = civ3::pop(c);
	} else {
		c.esi = civ3::call(c, civ3__getptd, {}, self + 0x63);
		c.edi = civ3::call(c, civ3_siglookup, {rd(c, sig_slot), rd(c, c.esi + ptd_xcptacttab)}, self + 0x70);
		civ3::pop_ecx(c);
		c.edi += act_action;
		c.ebx = rd(c, c.edi);
	}
	const auto unlock = [&](uint32_t ret) {
		if (!rd(c, locked)) return;
		civ3::call(c, civ3__unlock, {signal_lock}, ret);
		civ3::pop_ecx(c);
	};
	if (c.ebx == sig_ign) {
		unlock(self + 0xad);
	} else if (c.ebx == sig_dfl) {
		c.ecx = 0;
		unlock(self + 0xc5);
		civ3::call(c, civ3__exit, {3}, self + 0xcd);
		rc::trap(c, self + 0xcd, "_exit returned");
	} else {
		c.ecx = 0;
		c.eax = rd(c, sig_slot);
		if (c.eax == sigfpe || c.eax == sigsegv || c.eax == sigill) {
			c.edx = rd(c, c.esi + ptd_tpxcptinfoptrs);
			rc::wr32(c.mem, saved_pointers, c.edx);
			rc::wr32(c.mem, c.esi + ptd_tpxcptinfoptrs, c.ecx);
			if (c.eax == sigfpe) {
				c.edx = rd(c, c.esi + ptd_tfpecode);
				rc::wr32(c.mem, c.esi + ptd_tfpecode, fpe_explicitgen);
				rc::wr32(c.mem, saved_fpecode, c.edx);
			}
		}
		if (c.eax == sigfpe) {
			// Every floating-point action back to SIG_DFL.
			c.ecx = rd(c, civ3::globals::_First_FPE_Indx);
			c.eax = rd(c, civ3::globals::_Num_FPE) + c.ecx;
			if (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.eax)) {
				do {
					c.eax = c.ecx * act_size + act_size;
					c.edx = rd(c, c.esi + ptd_xcptacttab);
					rc::wr32(c.mem, c.edx + c.eax - 4, sig_dfl);
					c.edx = rd(c, civ3::globals::_First_FPE_Indx);
					c.edi = rd(c, civ3::globals::_Num_FPE);
					++c.ecx;
					c.edi += c.edx;
				} while (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(c.edi));
			}
		} else {
			rc::wr32(c.mem, c.edi, sig_dfl);
		}
		unlock(self + 0x145);
		bool restore = true;
		if (rd(c, sig_slot) == sigfpe) {
			civ3::call_indirect(c, c.ebx, {sigfpe, rd(c, c.esi + ptd_tfpecode)}, self + 0x153);
			civ3::pop_ecx(c);
		} else {
			civ3::call_indirect(c, c.ebx, {rd(c, sig_slot)}, self + 0x15c);
			restore = rd(c, sig_slot) == sigsegv || rd(c, sig_slot) == sigill;
			civ3::pop_ecx(c);
		}
		if (restore) {
			c.eax = rd(c, saved_pointers);
			rc::wr32(c.mem, c.esi + ptd_tpxcptinfoptrs, c.eax);
			if (rd(c, sig_slot) == sigfpe) {
				c.eax = rd(c, saved_fpecode);
				rc::wr32(c.mem, c.esi + ptd_tfpecode, c.eax);
			}
		}
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return 0;
}
