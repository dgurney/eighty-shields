// The C runtime's startup (MSVC 6, multithreaded): the entry, which the
// runtime starts the game with, its initialisers, the low-level I/O handles
// and the stdio streams, and the filter of its __try around WinMain.
//
// Like the rest of the runtime's hand-written functions these keep the
// original's frames and registers (civ3::push in
// civ3/include/civ3/override.h): the entry's frame stays under the whole
// game, and what the others leave on the stack is what later code finds.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(calloc);
CIV3_HAND_WRITTEN(_heap_init);
CIV3_RECOMPILED(WinMain);
CIV3_HAND_WRITTEN(_amsg_exit);
CIV3_HAND_WRITTEN(_initterm);
CIV3_HAND_WRITTEN(fast_error_exit);
CIV3_HAND_WRITTEN(exit);
CIV3_HAND_WRITTEN(_allmul);
CIV3_HAND_WRITTEN(_getptd);
CIV3_HAND_WRITTEN(xcptlookup);
CIV3_HAND_WRITTEN(_mtinit);
CIV3_HAND_WRITTEN(_ioinit);
CIV3_HAND_WRITTEN(__crtGetEnvironmentStringsA);
CIV3_HAND_WRITTEN(_setargv);
CIV3_HAND_WRITTEN(_setenvp);
CIV3_HAND_WRITTEN(_cinit);
CIV3_HAND_WRITTEN(_wincmdln);

namespace {

// Runtime errors for _amsg_exit and fast_error_exit: _RT_THREAD (no data
// block for the thread), _RT_STDIOINIT, _RT_LOWIOINIT and _RT_HEAPINIT.
constexpr uint32_t rt_thread = 0x10, rt_stdioinit = 0x1a, rt_lowioinit = 0x1b, rt_heapinit = 0x1c;

// The low-level I/O handles: blocks of 32 ioinfo entries of 0x24 bytes,
// {osfhnd, osfile, pipech, lockinitflag, lock}, and the most the runtime
// takes over from its parent (_NHANDLE_).
constexpr uint32_t ioinfo_size = 0x24, ioinfo_block = 32 * ioinfo_size, ioinfo_osfile = 4, ioinfo_pipech = 5,
                   ioinfo_lockinit = 8, max_handles = 0x800;
// osfile bits: FOPEN, FPIPE, FDEV, FTEXT.
constexpr uint8_t fopen = 0x01, fpipe = 0x08, fdev = 0x40, ftext = 0x80;
// GetFileType's FILE_TYPE_CHAR and FILE_TYPE_PIPE.
constexpr uint32_t file_type_char = 2, file_type_pipe = 3;
// STARTUPINFO: dwFlags (STARTF_USESHOWWINDOW), wShowWindow, cbReserved2 and
// lpReserved2, which a parent runtime passes its handles in.
constexpr uint32_t si_flags = 0x2c, si_show_window = 0x30, si_reserved2_size = 0x32, si_reserved2 = 0x34;
constexpr uint32_t startf_useshowwindow = 1, sw_showdefault = 10;

// The stdio streams: _iob's FILE entries of 0x20 bytes, _file at 0x10; the
// first three are stdin, stdout and stderr.
constexpr uint32_t file_size = 0x20, file_file = 0x10, iob_entries = 20, std_streams = 3;
// The pointers to streams __initstdio allocates: _NSTREAM_, and at least
// _IOB_ENTRIES.
constexpr uint32_t nstream_default = 0x200;

// The exception action table's entries {xcptnum, sigdes, action}, and the
// actions SIG_DFL, SIG_IGN and SIG_DIE; SIGFPE.
constexpr uint32_t act_size = 12, act_sigdes = 4, act_action = 8;
constexpr uint32_t sig_dfl = 0, sig_ign = 1, sig_die = 5, sigfpe = 8;
// The thread's data block: its action table, exception pointers and FPE code.
constexpr uint32_t ptd_xcptacttab = 0x50, ptd_tpxcptinfoptrs = 0x54, ptd_tfpecode = 0x58;

void initialize_ioinfo(rc::Cpu& c, uint32_t entry) {
	rc::wr8(c.mem, entry + ioinfo_osfile, 0);
	rc::wr32(c.mem, entry, 0xFFFFFFFFu);
	rc::wr32(c.mem, entry + ioinfo_lockinit, 0);
	rc::wr8(c.mem, entry + ioinfo_pipech, '\n');
}

uint32_t ioinfo(const rc::Cpu& c, uint32_t fh) {
	const uint32_t block = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(fh) >> 5));
	return block + (fh & 31) * ioinfo_size;
}

} // namespace

// The C initialisers: _FPinit (_fpmath) if the program uses floating point,
// then the C initialisers __xi_a.. and the C++ constructors __xc_a.. .
// Returns what the last _initterm leaves in eax.
CIV3_CDECL(_cinit) {
	constexpr uint32_t self = civ3::entries::_cinit;
	c.eax = rc::rd32(c.mem, civ3::globals::_FPinit);
	if (c.eax) civ3::call_indirect(c, c.eax, {}, self + 0xb);
	// Both pairs of arguments stay on the stack until the end.
	civ3::push(c, civ3::globals::__xi_z);
	civ3::push(c, civ3::globals::__xi_a);
	civ3::call(c, civ3__initterm, {}, self + 0x1a);
	civ3::push(c, civ3::globals::__xc_z);
	civ3::push(c, civ3::globals::__xc_a);
	const uint32_t r = civ3::call(c, civ3__initterm, {}, self + 0x29);
	c.esp += 0x10;
	return r;
}

// The time the program started, for clock(): the system time as a 64-bit
// count of 100 ns, its high dword multiplied out by _allmul as the original
// does. Returns it in edx:eax.
CIV3_CDECL(__inittime) {
	constexpr uint32_t self = civ3::entries::__inittime;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t time = c.ebp - 8; // a FILETIME, low dword first
	c.eax = time;
	civ3::push(c, c.esi);
	civ3::call_import(c, civ3::imports::GetSystemTimeAsFileTime, {time}, self + 0x10);
	const uint32_t high = rc::rd32(c.mem, time + 4);
	civ3::call(c, civ3__allmul, {high, 0, 0, 1}, self + 0x1e);
	c.ecx = rc::rd32(c.mem, time);
	const uint64_t start = (uint64_t{c.edx} << 32 | c.eax) + c.ecx;
	c.eax = static_cast<uint32_t>(start);
	c.edx = static_cast<uint32_t>(start >> 32);
	rc::wr32(c.mem, civ3::globals::_start_time, c.eax);
	rc::wr32(c.mem, civ3::globals::_start_time + 4, c.edx);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}

// The table of stdio streams (__piob) and the standard ones: stdin, stdout
// and stderr have no file handle (_file -1) where the low-level I/O has
// none. Returns what the original leaves in eax, stderr's OS handle.
CIV3_CDECL(__initstdio) {
	constexpr uint32_t self = civ3::entries::__initstdio;
	c.eax = rc::rd32(c.mem, civ3::globals::_nstream);
	civ3::push(c, c.esi);
	civ3::push(c, iob_entries);
	c.esi = civ3::pop(c);
	if (!c.eax) {
		c.eax = nstream_default;
		rc::wr32(c.mem, civ3::globals::_nstream, c.eax);
	} else if (static_cast<int32_t>(c.eax) < static_cast<int32_t>(c.esi)) {
		c.eax = c.esi;
		rc::wr32(c.mem, civ3::globals::_nstream, c.eax);
	}
	uint32_t piob = civ3::call(c, civ3_calloc, {c.eax, 4}, self + 0x27);
	civ3::pop_ecx(c);
	rc::wr32(c.mem, civ3::globals::__piob, piob);
	if (!piob) {
		rc::wr32(c.mem, civ3::globals::_nstream, c.esi);
		piob = civ3::call(c, civ3_calloc, {c.esi, 4}, self + 0x40);
		civ3::pop_ecx(c);
		rc::wr32(c.mem, civ3::globals::__piob, piob);
		if (!piob) {
			civ3::call(c, civ3__amsg_exit, {rt_stdioinit}, self + 0x52);
			civ3::pop_ecx(c);
		}
	}
	c.ecx = 0;
	c.eax = civ3::globals::_iob;
	do {
		c.edx = rc::rd32(c.mem, civ3::globals::__piob);
		rc::wr32(c.mem, c.ecx + c.edx, c.eax);
		c.eax += file_size;
		c.ecx += 4;
	} while (static_cast<int32_t>(c.eax) < static_cast<int32_t>(civ3::globals::_iob + iob_entries * file_size));
	c.ecx = 0;
	c.edx = civ3::globals::_iob + file_file;
	do {
		c.esi = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(c.ecx) >> 5));
		c.eax = rc::rd32(c.mem, c.esi + (c.ecx & 31) * ioinfo_size);
		if (c.eax == 0xFFFFFFFFu || c.eax == 0) rc::wr32(c.mem, c.edx, 0xFFFFFFFFu);
		c.edx += file_size;
		++c.ecx;
	} while (static_cast<int32_t>(c.edx) <
	         static_cast<int32_t>(civ3::globals::_iob + file_file + std_streams * file_size));
	c.esi = civ3::pop(c);
	return c.eax;
}

// The low-level I/O handles: the first block of them, those a parent
// runtime passed in the STARTUPINFO, and the standard handles where those
// did not have them. Returns what SetHandleCount returns.
CIV3_CDECL(_ioinit) {
	constexpr uint32_t self = civ3::entries::_ioinit;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x48;
	const uint32_t startup = c.ebp - 0x48, handle_at = c.ebp - 4;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.esi = civ3::call(c, civ3_malloc, {ioinfo_block}, self + 0x13);
	civ3::pop_ecx(c);
	if (!c.esi) {
		civ3::call(c, civ3__amsg_exit, {rt_lowioinit}, self + 0x21);
		civ3::pop_ecx(c);
	}
	rc::wr32(c.mem, civ3::globals::__pioinfo, c.esi);
	rc::wr32(c.mem, civ3::globals::_nhandle, 32);
	for (c.eax = c.esi + ioinfo_block; c.esi < c.eax;) {
		initialize_ioinfo(c, c.esi);
		c.eax = rc::rd32(c.mem, civ3::globals::__pioinfo) + ioinfo_block;
		c.esi += ioinfo_size;
	}

	c.eax = startup;
	civ3::call_import(c, civ3::imports::GetStartupInfoA, {startup}, self + 0x64);
	if (rc::rd16(c.mem, startup + si_reserved2_size) && (c.eax = rc::rd32(c.mem, startup + si_reserved2))) {
		// lpReserved2: the number of handles, a byte of osfile flags for
		// each, then the handles.
		c.edi = rc::rd32(c.mem, c.eax);
		c.ebx = c.eax + 4;
		rc::wr32(c.mem, handle_at, c.ebx + c.edi);
		c.eax = max_handles;
		if (static_cast<int32_t>(c.edi) >= static_cast<int32_t>(c.eax)) c.edi = c.eax;
		if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nhandle)) < static_cast<int32_t>(c.edi)) {
			c.esi = civ3::globals::__pioinfo + 4;
			for (;;) {
				c.eax = civ3::call(c, civ3_malloc, {ioinfo_block}, self + 0xa7);
				civ3::pop_ecx(c);
				if (!c.eax) {
					c.edi = rc::rd32(c.mem, civ3::globals::_nhandle);
					break;
				}
				rc::wr32(c.mem, civ3::globals::_nhandle, rc::rd32(c.mem, civ3::globals::_nhandle) + 32);
				rc::wr32(c.mem, c.esi, c.eax);
				for (c.ecx = c.eax + ioinfo_block; c.eax < c.ecx;) {
					initialize_ioinfo(c, c.eax);
					c.ecx = rc::rd32(c.mem, c.esi) + ioinfo_block;
					c.eax += ioinfo_size;
				}
				c.esi += 4;
				if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nhandle)) >= static_cast<int32_t>(c.edi))
					break;
			}
		}
		c.esi = 0;
		if (static_cast<int32_t>(c.edi) > 0) {
			do {
				c.eax = rc::rd32(c.mem, handle_at);
				c.ecx = rc::rd32(c.mem, c.eax);
				if (c.ecx != 0xFFFFFFFFu) {
					const uint8_t flags = rc::rd8(c.mem, c.ebx);
					c.eax = (c.eax & 0xFFFFFF00u) | flags;
					// Open, and a pipe or a device or a file that is still
					// there.
					if (flags & fopen &&
					    (flags & fpipe || civ3::call_import(c, civ3::imports::GetFileType, {c.ecx}, self + 0x10f))) {
						c.eax = ioinfo(c, c.esi);
						c.ecx = rc::rd32(c.mem, rc::rd32(c.mem, handle_at));
						rc::wr32(c.mem, c.eax, c.ecx);
						c.ecx = (c.ecx & 0xFFFFFF00u) | rc::rd8(c.mem, c.ebx);
						rc::wr8(c.mem, c.eax + ioinfo_osfile, static_cast<uint8_t>(c.ecx));
					}
				}
				rc::wr32(c.mem, handle_at, rc::rd32(c.mem, handle_at) + 4);
				++c.esi;
				++c.ebx;
			} while (static_cast<int32_t>(c.esi) < static_cast<int32_t>(c.edi));
		}
	}

	// stdin, stdout and stderr, unless they came from the parent.
	for (c.ebx = 0; c.ebx < std_streams; ++c.ebx) {
		c.ecx = rc::rd32(c.mem, civ3::globals::__pioinfo);
		c.eax = c.ebx * 9;
		c.esi = c.ecx + c.eax * 4;
		if (rc::rd32(c.mem, c.esi) != 0xFFFFFFFFu) {
			rc::wr8(c.mem, c.esi + ioinfo_osfile, rc::rd8(c.mem, c.esi + ioinfo_osfile) | ftext);
			continue;
		}
		rc::wr8(c.mem, c.esi + ioinfo_osfile, fopen | ftext);
		// STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE; the first as
		// push -10; pop eax.
		if (c.ebx == 0) {
			civ3::push(c, 0xFFFFFFF6u);
			c.eax = civ3::pop(c);
		} else {
			c.eax = c.ebx == 1 ? 0xFFFFFFF5u : 0xFFFFFFF4u;
		}
		c.edi = civ3::call_import(c, civ3::imports::GetStdHandle, {c.eax}, self + 0x172);
		uint8_t type = fdev;
		if (c.edi != 0xFFFFFFFFu && civ3::call_import(c, civ3::imports::GetFileType, {c.edi}, self + 0x180)) {
			c.eax &= 0xFF;
			rc::wr32(c.mem, c.esi, c.edi);
			type = c.eax == file_type_char ? fdev : c.eax == file_type_pipe ? fpipe : 0;
		}
		rc::wr8(c.mem, c.esi + ioinfo_osfile, rc::rd8(c.mem, c.esi + ioinfo_osfile) | type);
	}
	const uint32_t r =
		civ3::call_import(c, civ3::imports::SetHandleCount, {rc::rd32(c.mem, civ3::globals::_nhandle)}, self + 0x1b7);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// The entry of an exception's code in a thread's action table, or 0. The
// original leaves the table's end in ecx.
CIV3_CDECL(xcptlookup) {
	const uint32_t xcptnum = A(0), table = A(1);
	const uint32_t count = rc::rd32(c.mem, civ3::globals::_XcptActTabCount);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edx = table;
	c.esi = xcptnum;
	uint32_t p = table;
	if (rc::rd32(c.mem, p) != xcptnum) {
		c.edi = table + count * act_size;
		do p += act_size;
		while (p < c.edi && rc::rd32(c.mem, p) != xcptnum);
	}
	c.ecx = table + count * act_size;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return p < c.ecx && rc::rd32(c.mem, p) == xcptnum ? p : 0;
}

// The filter of the entry's __try around WinMain: an exception with a
// signal handler of the thread's action table calls it (a floating-point one
// with its FPE code, after resetting the floating-point actions), one with
// SIG_IGN is ignored, one with SIG_DIE has its action reset to SIG_DFL and
// runs the __except block, and one with no entry or SIG_DFL goes to
// UnhandledExceptionFilter. Only exception dispatch, which the runtime does
// not do, calls it.
CIV3_CDECL(_XcptFilter) {
	constexpr uint32_t self = civ3::entries::_XcptFilter;
	const uint32_t xcptnum = A(0), pointers = A(1);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	const uint32_t saved_pointers = c.ebp - 4, action_slot = c.ebp + 8;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = civ3::call(c, civ3__getptd, {}, self + 0xb);
	const uint32_t entry =
		civ3::call(c, civ3_xcptlookup, {xcptnum, rc::rd32(c.mem, c.esi + ptd_xcptacttab)}, self + 0x18);
	civ3::pop_ecx(c);
	uint32_t r;
	if (entry && (c.ebx = rc::rd32(c.mem, entry + act_action), rc::wr32(c.mem, action_slot, c.ebx), c.ebx)) {
		if (c.ebx == sig_die) {
			rc::wr32(c.mem, entry + act_action, sig_dfl);
			civ3::push(c, 1);
			r = civ3::pop(c);
		} else if (c.ebx == sig_ign) {
			r = 0xFFFFFFFFu;
		} else {
			c.ecx = rc::rd32(c.mem, c.esi + ptd_tpxcptinfoptrs);
			rc::wr32(c.mem, saved_pointers, c.ecx);
			c.ecx = pointers;
			rc::wr32(c.mem, c.esi + ptd_tpxcptinfoptrs, c.ecx);
			c.ecx = rc::rd32(c.mem, entry + act_sigdes);
			if (c.ecx == sigfpe) {
				// Every floating-point exception's action goes back to
				// SIG_DFL, then the handler gets the FPE code of this one.
				c.edx = rc::rd32(c.mem, civ3::globals::_First_FPE_Indx);
				c.ecx = rc::rd32(c.mem, civ3::globals::_Num_FPE) + c.edx;
				civ3::push(c, c.edi);
				if (static_cast<int32_t>(c.edx) < static_cast<int32_t>(c.ecx)) {
					c.ecx = c.edx * act_size;
					do {
						c.edi = rc::rd32(c.mem, c.esi + ptd_xcptacttab);
						c.ecx += act_size;
						rc::wr32(c.mem, c.ecx + c.edi - 4, sig_dfl);
						c.edi = rc::rd32(c.mem, civ3::globals::_First_FPE_Indx);
						c.ebx = rc::rd32(c.mem, civ3::globals::_Num_FPE) + c.edi;
						++c.edx;
					} while (static_cast<int32_t>(c.edx) < static_cast<int32_t>(c.ebx));
					c.ebx = rc::rd32(c.mem, action_slot);
				}
				c.eax = rc::rd32(c.mem, entry);
				c.edi = rc::rd32(c.mem, c.esi + ptd_tfpecode);
				// The FPE codes of float.h: _FPE_DENORMAL, _FPE_ZERODIVIDE,
				// _FPE_INEXACT, _FPE_INVALID, _FPE_OVERFLOW, _FPE_STACKOVERFLOW
				// (as _FPE_STACKOVERFLOW's code, 0x8a), _FPE_UNDERFLOW.
				struct Fpe {
					uint32_t xcptnum, code;
				};
				constexpr Fpe fpe[] = {{0xC000008Eu, 0x83}, {0xC0000090u, 0x81}, {0xC0000091u, 0x84},
				                       {0xC0000093u, 0x85}, {0xC000008Du, 0x82}, {0xC000008Fu, 0x86},
				                       {0xC0000092u, 0x8A}};
				for (const Fpe& f : fpe)
					if (c.eax == f.xcptnum) {
						rc::wr32(c.mem, c.esi + ptd_tfpecode, f.code);
						break;
					}
				civ3::call_indirect(c, c.ebx, {sigfpe, rc::rd32(c.mem, c.esi + ptd_tfpecode)}, self + 0x116);
				civ3::pop_ecx(c);
				rc::wr32(c.mem, c.esi + ptd_tfpecode, c.edi);
				c.edi = civ3::pop(c);
			} else {
				rc::wr32(c.mem, entry + act_action, sig_dfl);
				civ3::call_indirect(c, c.ebx, {c.ecx}, self + 0x125);
				civ3::pop_ecx(c);
			}
			c.eax = rc::rd32(c.mem, saved_pointers);
			rc::wr32(c.mem, c.esi + ptd_tpxcptinfoptrs, c.eax);
			r = 0xFFFFFFFFu;
		}
	} else {
		r = civ3::call_import(c, civ3::imports::UnhandledExceptionFilter, {pointers}, self + 0x13a);
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// The entry, WinMainCRTStartup: the Windows version, the heap, the thread's
// data and locks, the I/O handles, the command line and the environment,
// the initialisers and constructors, then WinMain and exit with its result.
//
// The original runs WinMain in a __try whose __except calls _XcptFilter.
// Guest exceptions are never dispatched, so it cannot run, and WinMain is
// called without one; but the frame keeps the original's exception
// registration, linked into fs:[0] as the original links it, since code
// below it (the CPU probes' own __try) links to it and saves the link on
// its stack. exit does not return: it ends the process.
CIV3_REGISTERS(WinMainCRTStartup) {
	constexpr uint32_t self = civ3::entries::WinMainCRTStartup;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	// The registration: the try level (-1, outside the __try), the scope
	// table, _except_handler3, and the previous registration.
	civ3::push(c, 0xFFFFFFFFu);
	civ3::push(c, civ3::globals::entry_scopetable);
	civ3::push(c, civ3::entries::_except_handler3);
	c.eax = rc::rd32(c.mem, c.fs_base);
	civ3::push(c, c.eax);
	rc::wr32(c.mem, c.fs_base, c.esp);
	c.esp -= 0x58;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	const uint32_t try_level = c.ebp - 4, saved_esp = c.ebp - 0x18, startup = c.ebp - 0x5c,
	               cmdline = c.ebp - 0x64, show = startup + si_show_window, flags = startup + si_flags;
	rc::wr32(c.mem, saved_esp, c.esp);

	// GetVersion: the major version in its low byte, the minor one in the
	// next, the build number in the high word.
	c.eax = civ3::call_import(c, civ3::imports::GetVersion, {}, self + 0x2c);
	c.edx = c.eax >> 8 & 0xFF;
	rc::wr32(c.mem, civ3::globals::_winminor, c.edx);
	c.ecx = c.eax & 0xFF;
	rc::wr32(c.mem, civ3::globals::_winmajor, c.ecx);
	c.ecx = (c.ecx << 8) + c.edx;
	rc::wr32(c.mem, civ3::globals::_winver, c.ecx);
	c.eax >>= 16;
	rc::wr32(c.mem, civ3::globals::_osver, c.eax);

	// The heap and the thread's data, without which the runtime cannot even
	// report an error the usual way.
	if (!civ3::call(c, civ3__heap_init, {1}, self + 0x5e)) {
		civ3::pop_ecx(c);
		civ3::call(c, civ3_fast_error_exit, {rt_heapinit}, self + 0x6a);
	}
	civ3::pop_ecx(c);
	if (!civ3::call(c, civ3__mtinit, {}, self + 0x70)) {
		civ3::call(c, civ3_fast_error_exit, {rt_thread}, self + 0x7b);
		civ3::pop_ecx(c);
	}

	c.esi = 0;
	rc::wr32(c.mem, try_level, c.esi);
	civ3::call(c, civ3__ioinit, {}, self + 0x86);
	rc::wr32(c.mem, civ3::globals::_acmdln, civ3::call_import(c, civ3::imports::GetCommandLineA, {}, self + 0x8c));
	rc::wr32(c.mem, civ3::globals::_aenvptr, civ3::call(c, civ3___crtGetEnvironmentStringsA, {}, self + 0x96));
	civ3::call(c, civ3__setargv, {}, self + 0xa0);
	civ3::call(c, civ3__setenvp, {}, self + 0xa5);
	civ3::call(c, civ3__cinit, {}, self + 0xaa);

	// WinMain(GetModuleHandleA(NULL), NULL, lpCmdLine, nShowCmd), its
	// arguments pushed around the call to GetModuleHandleA.
	rc::wr32(c.mem, flags, c.esi);
	c.eax = startup;
	civ3::call_import(c, civ3::imports::GetStartupInfoA, {startup}, self + 0xb7);
	rc::wr32(c.mem, cmdline, civ3::call(c, civ3__wincmdln, {}, self + 0xbc));
	if (rc::rd8(c.mem, flags) & startf_useshowwindow) {
		c.eax = rc::rd16(c.mem, show);
	} else {
		civ3::push(c, sw_showdefault);
		c.eax = civ3::pop(c);
	}
	civ3::push(c, c.eax);
	civ3::push(c, rc::rd32(c.mem, cmdline));
	civ3::push(c, c.esi);
	const uint32_t instance = civ3::call_import(c, civ3::imports::GetModuleHandleA, {c.esi}, self + 0xda);
	civ3::push(c, instance);
	const uint32_t result = civ3::call(c, civ3_WinMain, {}, self + 0xe0);
	c.esp += 16; // WinMain is stdcall: civ3::call left its arguments
	rc::wr32(c.mem, c.ebp - 0x60, result);
	civ3::call(c, civ3_exit, {result}, self + 0xe9);
	rc::trap(c, self + 0xe9, "exit returned");
}
