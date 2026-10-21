// The C runtime's startup (MSVC 6, multithreaded): the entry, which the
// runtime starts the game with, its initialisers, the low-level I/O handles
// and the stdio streams, and the filter of its __try around WinMain.
//
// Later code reads nothing of their frames, but they call at the original's
// depths, as it reads what their callees leave there, and keep the locals
// whose addresses they pass where the original's frames have them. The
// entry's frame stays under the whole game, with its exception
// registration.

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
	if (const uint32_t fpinit = rc::rd32(c.mem, civ3::globals::_FPinit)) civ3::call_indirect(c, fpinit);
	civ3::call(c, civ3__initterm, {civ3::globals::__xi_a, civ3::globals::__xi_z});
	// The first call's arguments are still pushed.
	return civ3::call_at(c, 8, civ3__initterm, {civ3::globals::__xc_a, civ3::globals::__xc_z});
}

// The time the program started, for clock(): the system time as a 64-bit
// count of 100 ns, its high dword multiplied out by _allmul as the original
// does. Returns its low dword.
CIV3_CDECL(__inittime) {
	// The FILETIME (low dword first), whose address GetSystemTimeAsFileTime
	// is given, where the original's frame has it; the calls are from below
	// it and a saved register.
	constexpr uint32_t depth = 0x10;
	const uint32_t time = c.esp - 0xc;
	civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::GetSystemTimeAsFileTime), {time});
	civ3::call_at(c, depth, civ3__allmul, {rc::rd32(c.mem, time + 4), 0, 0, 1});
	const uint64_t start = (uint64_t{c.edx} << 32 | c.eax) + rc::rd32(c.mem, time);
	rc::wr32(c.mem, civ3::globals::_start_time, static_cast<uint32_t>(start));
	rc::wr32(c.mem, civ3::globals::_start_time + 4, static_cast<uint32_t>(start >> 32));
	return static_cast<uint32_t>(start);
}

// The table of stdio streams (__piob) and the standard ones: stdin, stdout
// and stderr have no file handle (_file -1) where the low-level I/O has
// none. Returns stderr's OS handle, which the original leaves in eax. Its
// calls are from below a saved register.
CIV3_CDECL(__initstdio) {
	uint32_t n = rc::rd32(c.mem, civ3::globals::_nstream);
	if (!n || static_cast<int32_t>(n) < static_cast<int32_t>(iob_entries)) {
		n = n ? iob_entries : nstream_default;
		rc::wr32(c.mem, civ3::globals::_nstream, n);
	}
	uint32_t piob = civ3::call_at(c, 4, civ3_calloc, {n, 4});
	rc::wr32(c.mem, civ3::globals::__piob, piob);
	if (!piob) {
		rc::wr32(c.mem, civ3::globals::_nstream, iob_entries);
		piob = civ3::call_at(c, 4, civ3_calloc, {iob_entries, 4});
		rc::wr32(c.mem, civ3::globals::__piob, piob);
		if (!piob) civ3::call_at(c, 4, civ3__amsg_exit, {rt_stdioinit});
	}
	for (uint32_t i = 0; i < iob_entries; ++i)
		rc::wr32(c.mem, rc::rd32(c.mem, civ3::globals::__piob) + 4 * i, civ3::globals::_iob + i * file_size);
	uint32_t handle = 0;
	for (uint32_t i = 0; i < std_streams; ++i) {
		handle = rc::rd32(c.mem, ioinfo(c, i));
		if (handle == 0xFFFFFFFFu || handle == 0)
			rc::wr32(c.mem, civ3::globals::_iob + i * file_size + file_file, 0xFFFFFFFFu);
	}
	return handle;
}

// The low-level I/O handles: the first block of them, those a parent
// runtime passed in the STARTUPINFO, and the standard handles where those
// did not have them. Returns what SetHandleCount returns. The original
// holds its ebp frame, which the heap saves.
CIV3_CDECL(_ioinit) {
	// The STARTUPINFO, whose address GetStartupInfoA is given, where the
	// original's frame has it; the calls are from below the frame's 0x48
	// bytes and three saved registers.
	constexpr uint32_t depth = 0x58;
	const uint32_t startup = c.esp - 0x4c;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const auto call_import = [&](uint32_t slot, std::initializer_list<uint32_t> args) {
		return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, slot), args);
	};
	const uint32_t first = civ3::call_at(c, depth, civ3_malloc, {ioinfo_block});
	if (!first) civ3::call_at(c, depth, civ3__amsg_exit, {rt_lowioinit});
	rc::wr32(c.mem, civ3::globals::__pioinfo, first);
	rc::wr32(c.mem, civ3::globals::_nhandle, 32);
	for (uint32_t e = first; e < rc::rd32(c.mem, civ3::globals::__pioinfo) + ioinfo_block; e += ioinfo_size)
		initialize_ioinfo(c, e);

	call_import(civ3::imports::GetStartupInfoA, {startup});
	const uint32_t reserved = rc::rd32(c.mem, startup + si_reserved2);
	if (rc::rd16(c.mem, startup + si_reserved2_size) && reserved) {
		// lpReserved2: the number of handles, a byte of osfile flags for
		// each, then the handles.
		auto count = static_cast<int32_t>(rc::rd32(c.mem, reserved));
		uint32_t flags_at = reserved + 4;
		uint32_t handle_at = flags_at + static_cast<uint32_t>(count);
		if (count >= static_cast<int32_t>(max_handles)) count = max_handles;
		if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nhandle)) < count) {
			// The heap saves the flags, the count and the slot, which the
			// original holds in ebx, edi and esi.
			const civ3::Holding ebx(c, &rc::Cpu::ebx, flags_at), edi(c, &rc::Cpu::edi, static_cast<uint32_t>(count));
			for (uint32_t slot = civ3::globals::__pioinfo + 4;; slot += 4) {
				const civ3::Holding esi(c, &rc::Cpu::esi, slot);
				const uint32_t block = civ3::call_at(c, depth, civ3_malloc, {ioinfo_block});
				if (!block) {
					count = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nhandle));
					break;
				}
				rc::wr32(c.mem, civ3::globals::_nhandle, rc::rd32(c.mem, civ3::globals::_nhandle) + 32);
				rc::wr32(c.mem, slot, block);
				for (uint32_t e = block; e < rc::rd32(c.mem, slot) + ioinfo_block; e += ioinfo_size)
					initialize_ioinfo(c, e);
				if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nhandle)) >= count) break;
			}
		}
		for (int32_t fh = 0; fh < count; ++fh, handle_at += 4, ++flags_at) {
			const uint32_t handle = rc::rd32(c.mem, handle_at);
			if (handle == 0xFFFFFFFFu) continue;
			const uint8_t flags = rc::rd8(c.mem, flags_at);
			// Open, and a pipe or a device or a file that is still there.
			if (flags & fopen && (flags & fpipe || call_import(civ3::imports::GetFileType, {handle}))) {
				const uint32_t e = ioinfo(c, static_cast<uint32_t>(fh));
				rc::wr32(c.mem, e, rc::rd32(c.mem, handle_at));
				rc::wr8(c.mem, e + ioinfo_osfile, rc::rd8(c.mem, flags_at));
			}
		}
	}

	// stdin, stdout and stderr, unless they came from the parent: from
	// STD_INPUT_HANDLE, STD_OUTPUT_HANDLE and STD_ERROR_HANDLE.
	for (uint32_t fh = 0; fh < std_streams; ++fh) {
		const uint32_t e = rc::rd32(c.mem, civ3::globals::__pioinfo) + fh * ioinfo_size;
		if (rc::rd32(c.mem, e) != 0xFFFFFFFFu) {
			rc::wr8(c.mem, e + ioinfo_osfile, rc::rd8(c.mem, e + ioinfo_osfile) | ftext);
			continue;
		}
		rc::wr8(c.mem, e + ioinfo_osfile, fopen | ftext);
		const uint32_t handle = call_import(civ3::imports::GetStdHandle, {0xFFFFFFF6u - fh});
		uint8_t type = fdev;
		if (handle != 0xFFFFFFFFu) {
			if (const uint32_t file_type = call_import(civ3::imports::GetFileType, {handle})) {
				rc::wr32(c.mem, e, handle);
				type = (file_type & 0xFF) == file_type_char ? fdev : (file_type & 0xFF) == file_type_pipe ? fpipe : 0;
			}
		}
		rc::wr8(c.mem, e + ioinfo_osfile, rc::rd8(c.mem, e + ioinfo_osfile) | type);
	}
	return call_import(civ3::imports::SetHandleCount, {rc::rd32(c.mem, civ3::globals::_nhandle)});
}

// The entry of an exception's code in a thread's action table, or 0: the
// first entry is compared before the count is.
CIV3_CDECL(xcptlookup) {
	const uint32_t xcptnum = A(0), table = A(1);
	const uint32_t end = table + rc::rd32(c.mem, civ3::globals::_XcptActTabCount) * act_size;
	uint32_t e = table;
	if (rc::rd32(c.mem, e) != xcptnum) {
		do e += act_size;
		while (e < end && rc::rd32(c.mem, e) != xcptnum);
	}
	return e < end && rc::rd32(c.mem, e) == xcptnum ? e : 0;
}

// The filter of the entry's __try around WinMain: an exception with a
// signal handler of the thread's action table calls it (a floating-point one
// with its FPE code, after resetting the floating-point actions), one with
// SIG_IGN is ignored, one with SIG_DIE has its action reset to SIG_DFL and
// runs the __except block, and one with no entry or SIG_DFL goes to
// UnhandledExceptionFilter. Only exception dispatch, which the runtime does
// not do, calls it. Its calls are from below a local and two saved
// registers, with its ebp frame, then the thread's data in esi and the
// handler in ebx, as the original holds them where handlers save them.
CIV3_CDECL(_XcptFilter) {
	constexpr uint32_t depth = 0x10;
	const uint32_t xcptnum = A(0), pointers = A(1);
	const uint32_t caller_esi = c.esi;
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t ptd = civ3::call_at(c, depth, civ3__getptd);
	const civ3::Holding esi(c, &rc::Cpu::esi, ptd);
	const uint32_t entry = civ3::call_at(c, depth, civ3_xcptlookup, {xcptnum, rc::rd32(c.mem, ptd + ptd_xcptacttab)});
	uint32_t action = 0;
	if (entry) {
		action = rc::rd32(c.mem, entry + act_action);
		// The original keeps it in its first argument's slot.
		rc::wr32(c.mem, c.esp + 4, action);
	}
	if (action == sig_dfl)
		return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, civ3::imports::UnhandledExceptionFilter), {pointers});
	if (action == sig_die) {
		rc::wr32(c.mem, entry + act_action, sig_dfl);
		return 1;
	}
	if (action == sig_ign) return 0xFFFFFFFFu;
	const civ3::Holding ebx(c, &rc::Cpu::ebx, action);
	const uint32_t saved_pointers = rc::rd32(c.mem, ptd + ptd_tpxcptinfoptrs);
	rc::wr32(c.mem, ptd + ptd_tpxcptinfoptrs, pointers);
	const uint32_t sig = rc::rd32(c.mem, entry + act_sigdes);
	if (sig == sigfpe) {
		// Every floating-point exception's action goes back to SIG_DFL; the
		// original reads the range again at each step.
		for (auto i = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_First_FPE_Indx));
		     i < static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_First_FPE_Indx) +
		                              rc::rd32(c.mem, civ3::globals::_Num_FPE));
		     ++i)
			rc::wr32(c.mem, rc::rd32(c.mem, ptd + ptd_xcptacttab) + static_cast<uint32_t>(i) * act_size + act_action,
			         sig_dfl);
		// Then the handler gets the FPE code of this one: those of float.h,
		// _FPE_DENORMAL, _FPE_ZERODIVIDE, _FPE_INEXACT, _FPE_INVALID,
		// _FPE_OVERFLOW, _FPE_STACKOVERFLOW (as _FPE_STACKOVERFLOW's code,
		// 0x8a) and _FPE_UNDERFLOW.
		struct Fpe {
			uint32_t xcptnum, code;
		};
		constexpr Fpe fpe[] = {{0xC000008Eu, 0x83}, {0xC0000090u, 0x81}, {0xC0000091u, 0x84}, {0xC0000093u, 0x85},
		                       {0xC000008Du, 0x82}, {0xC000008Fu, 0x86}, {0xC0000092u, 0x8A}};
		const uint32_t code = rc::rd32(c.mem, entry);
		const uint32_t saved_fpecode = rc::rd32(c.mem, ptd + ptd_tfpecode);
		for (const Fpe& f : fpe)
			if (code == f.xcptnum) {
				rc::wr32(c.mem, ptd + ptd_tfpecode, f.code);
				break;
			}
		// Below the saved edi, which holds the code to restore.
		const civ3::Holding edi(c, &rc::Cpu::edi, saved_fpecode);
		civ3::call_indirect_at(c, depth + 4, action, {sigfpe, rc::rd32(c.mem, ptd + ptd_tfpecode)});
		rc::wr32(c.mem, ptd + ptd_tfpecode, saved_fpecode);
	} else {
		rc::wr32(c.mem, entry + act_action, sig_dfl);
		// The esi that the original saves is above the one argument, where
		// the tester's stub of a handler, which takes two as SIGFPE's does,
		// reads its second.
		civ3::leave(c, -depth, caller_esi);
		civ3::call_indirect_at(c, depth, action, {sig});
	}
	rc::wr32(c.mem, ptd + ptd_tpxcptinfoptrs, saved_pointers);
	return 0xFFFFFFFFu;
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
	// The calls are from below the registration, the frame's 0x58 bytes and
	// three saved registers.
	constexpr uint32_t depth = 0x78;
	// Its callees save its frame pointer, from _heap_init on.
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const auto call_import = [&](uint32_t slot, std::initializer_list<uint32_t> args = {}) {
		return civ3::call_indirect_at(c, depth, rc::rd32(c.mem, slot), args);
	};
	// The registration: the previous one, _except_handler3, the scope table
	// and the try level, -1 outside the __try.
	const uint32_t registration = c.esp - 0x14, try_level = registration + 0xc;
	rc::wr32(c.mem, registration, rc::rd32(c.mem, c.fs_base));
	rc::wr32(c.mem, registration + 4, civ3::entries::_except_handler3);
	rc::wr32(c.mem, registration + 8, civ3::globals::entry_scopetable);
	rc::wr32(c.mem, try_level, 0xFFFFFFFFu);
	rc::wr32(c.mem, c.fs_base, registration);
	// The STARTUPINFO, whose address GetStartupInfoA is given, where the
	// original's frame has it.
	const uint32_t startup = c.esp - 0x60;

	// GetVersion: the major version in its low byte, the minor one in the
	// next, the build number in the high word.
	const uint32_t version = call_import(civ3::imports::GetVersion);
	const uint32_t major = version & 0xFF, minor = version >> 8 & 0xFF;
	rc::wr32(c.mem, civ3::globals::_winminor, minor);
	rc::wr32(c.mem, civ3::globals::_winmajor, major);
	rc::wr32(c.mem, civ3::globals::_winver, (major << 8) + minor);
	rc::wr32(c.mem, civ3::globals::_osver, version >> 16);

	// The heap and the thread's data, without which the runtime cannot even
	// report an error the usual way.
	if (!civ3::call_at(c, depth, civ3__heap_init, {1})) civ3::call_at(c, depth, civ3_fast_error_exit, {rt_heapinit});
	if (!civ3::call_at(c, depth, civ3__mtinit)) civ3::call_at(c, depth, civ3_fast_error_exit, {rt_thread});

	// The __try. From here the original keeps 0 in esi, which its callees
	// save; it never returns to restore its caller's.
	c.esi = 0;
	rc::wr32(c.mem, try_level, 0);
	civ3::call_at(c, depth, civ3__ioinit);
	rc::wr32(c.mem, civ3::globals::_acmdln, call_import(civ3::imports::GetCommandLineA));
	rc::wr32(c.mem, civ3::globals::_aenvptr, civ3::call_at(c, depth, civ3___crtGetEnvironmentStringsA));
	civ3::call_at(c, depth, civ3__setargv);
	civ3::call_at(c, depth, civ3__setenvp);
	civ3::call_at(c, depth, civ3__cinit);

	// WinMain(GetModuleHandleA(NULL), NULL, lpCmdLine, nShowCmd), its
	// arguments pushed around the call to GetModuleHandleA.
	rc::wr32(c.mem, startup + si_flags, 0);
	call_import(civ3::imports::GetStartupInfoA, {startup});
	const uint32_t cmdline = civ3::call_at(c, depth, civ3__wincmdln);
	const uint32_t show =
		rc::rd8(c.mem, startup + si_flags) & startf_useshowwindow ? rc::rd16(c.mem, startup + si_show_window) : sw_showdefault;
	const uint32_t instance =
		civ3::call_indirect_at(c, depth + 0xc, rc::rd32(c.mem, civ3::imports::GetModuleHandleA), {0});
	const uint32_t result = civ3::call_at(c, depth, civ3_WinMain, {instance, 0, cmdline, show});
	civ3::call_at(c, depth, civ3_exit, {result});
	rc::trap(c, civ3::entries::WinMainCRTStartup + 0xe9, "exit returned");
}
