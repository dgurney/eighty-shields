// The C runtime's abort and signals (MSVC 6, multithreaded): raise, with
// the actions of the signals that are not exceptions in globals and those
// of the exceptions in the thread's data block's action table.
//
// Only the C++ runtime's terminate calls abort, and nothing else reaches
// these, so in the game they never run.
//
// Later code reads nothing of their frames, but they call at the original's
// depths, with the frame pointer and registers that their callees save
// there.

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

// The address of the global action of a signal that is not an exception, or
// 0.
uint32_t global_action(uint32_t sig) {
	switch (sig) {
	case sigint: return civ3::globals::ctrlc_action;
	case sigbreak: return civ3::globals::ctrlbreak_action;
	case sigabrt: return civ3::globals::abort_action;
	case sigterm: return civ3::globals::term_action;
	default: return 0;
	}
}

// raise's work, which calls from below the original's frame (0xc bytes of
// locals under ebp, then ebx, esi and edi). Where the lock's first
// allocation and the handler save them, the original holds the handler in
// ebx, the signal (global actions) or the thread's data (exceptions) in esi
// and the action's address in edi.
uint32_t raise_signal(rc::Cpu& c, uint32_t sig) {
	constexpr uint32_t depth = 0x1c;
	const bool exception = sig == sigill || sig == sigfpe || sig == sigsegv;
	uint32_t action = global_action(sig);
	if (!action && !exception) return 0xFFFFFFFFu;
	const uint32_t caller_edi = c.edi;
	const civ3::Holding ebx(c, &rc::Cpu::ebx, c.ebx), esi(c, &rc::Cpu::esi, c.esi), edi(c, &rc::Cpu::edi, c.edi);
	// The global actions change under the signal lock; the exceptions' are
	// the thread's.
	const bool locked = action != 0;
	uint32_t ptd = 0;
	uint32_t handler;
	if (locked) {
		handler = c.ebx = rd(c, action);
		c.edi = action;
		civ3::call_at(c, depth, civ3__lock, {signal_lock});
		c.esi = sig;
	} else {
		ptd = c.esi = civ3::call_at(c, depth, civ3__getptd);
		action = c.edi = civ3::call_at(c, depth, civ3_siglookup, {sig, rd(c, ptd + ptd_xcptacttab)}) + act_action;
		handler = c.ebx = rd(c, action);
	}
	const auto unlock = [&] {
		if (locked) civ3::call_at(c, depth, civ3__unlock, {signal_lock});
	};
	if (handler == sig_ign) {
		unlock();
		return 0;
	}
	if (handler == sig_dfl) {
		unlock();
		civ3::call_at(c, depth, civ3__exit, {3});
		rc::trap(c, civ3::entries::raise + 0xcd, "_exit returned");
	}
	uint32_t saved_pointers = 0, saved_fpecode = 0;
	if (exception) {
		saved_pointers = rd(c, ptd + ptd_tpxcptinfoptrs);
		rc::wr32(c.mem, ptd + ptd_tpxcptinfoptrs, 0);
		if (sig == sigfpe) {
			saved_fpecode = rd(c, ptd + ptd_tfpecode);
			rc::wr32(c.mem, ptd + ptd_tfpecode, fpe_explicitgen);
		}
	}
	if (sig == sigfpe) {
		// Every floating-point action back to SIG_DFL; the original reads the
		// range again at each step, into edi.
		for (auto i = static_cast<int32_t>(rd(c, civ3::globals::_First_FPE_Indx));
		     i < static_cast<int32_t>(rd(c, civ3::globals::_First_FPE_Indx) + rd(c, civ3::globals::_Num_FPE)); ++i) {
			rc::wr32(c.mem, rd(c, ptd + ptd_xcptacttab) + static_cast<uint32_t>(i) * act_size + act_action, sig_dfl);
			c.edi = rd(c, civ3::globals::_First_FPE_Indx) + rd(c, civ3::globals::_Num_FPE);
		}
	} else {
		rc::wr32(c.mem, action, sig_dfl);
	}
	unlock();
	if (sig == sigfpe) {
		civ3::call_indirect_at(c, depth, handler, {sigfpe, rd(c, ptd + ptd_tfpecode)});
	} else {
		// The edi that the original saves is above the one argument, where
		// the tester's stub of a handler, which takes two as SIGFPE's does,
		// reads its second.
		civ3::leave(c, -depth, caller_edi);
		civ3::call_indirect_at(c, depth, handler, {sig});
	}
	if (exception) {
		rc::wr32(c.mem, ptd + ptd_tpxcptinfoptrs, saved_pointers);
		if (sig == sigfpe) rc::wr32(c.mem, ptd + ptd_tfpecode, saved_fpecode);
	}
	return 0;
}

} // namespace

// The message, SIGABRT, then _exit(3).
CIV3_CDECL(abort) {
	civ3::call(c, civ3__NMSG_WRITE, {rt_abort});
	// The original raises with _NMSG_WRITE's argument still pushed.
	civ3::call_at(c, 4, civ3_raise, {sigabrt});
	civ3::call(c, civ3__exit, {3});
	rc::trap(c, civ3::entries::abort + 0x17, "_exit returned");
}

// The entry of the action table `table` for signal `sig`, or 0: the first
// entry is compared before the count is.
CIV3_CDECL(siglookup) {
	const uint32_t sig = A(0), table = A(1);
	const uint32_t end = table + rd(c, civ3::globals::_XcptActTabCount) * act_size;
	uint32_t e = table;
	if (rd(c, e + act_sigdes) != sig) {
		do e += act_size;
		while (e < end && rd(c, e + act_sigdes) != sig);
	}
	return e < end && rd(c, e + act_sigdes) == sig ? e : 0;
}

// Raises signal `sig`: SIGINT, SIGBREAK, SIGABRT and SIGTERM by their
// global actions, under the signal lock, SIGILL, SIGFPE and SIGSEGV by the
// thread's action table. SIG_IGN does nothing, SIG_DFL ends the process with
// _exit(3), and a handler is reset to SIG_DFL (for SIGFPE, every
// floating-point action) and called, for the exceptions with the thread's
// exception pointers cleared and SIGFPE with _FPE_EXPLICITGEN. Returns 0, or
// -1 for a signal it does not know.
CIV3_CDECL(raise) {
	// Its callees save ebp, the original's frame pointer.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4);
	return raise_signal(c, A(0));
}
