// The C runtime's errno, its low-level I/O handle table and the locks of
// handles and streams (MSVC 6, multithreaded).
//
// errno and _doserrno are fields of the calling thread's data block, which
// _getptd returns. The handle table is __pioinfo's blocks of 32 ioinfo
// entries, which _ioinit makes at startup and _alloc_osfhnd adds to; each
// entry has a critical section of its own, made on its first use. The
// streams of _iob are locked through the runtime's lock table, the streams
// _getstream allocates beyond them through the critical section that
// follows their FILE.
//
// These run under every file and stream function. They leave below the
// stack only what later code reads of the original's frames
// (tools/recomp/data/kept.json), and call at the original's depths with the
// registers that the callees save there as the original holds them, as
// later code reads what their callees leave.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(_getptd);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_lock_fhandle);
CIV3_HAND_WRITTEN(_lock_file2);
CIV3_HAND_WRITTEN(_unlock_file2);

namespace {

// The thread's data block: errno and _doserrno.
constexpr uint32_t ptd_errno = 8, ptd_doserrno = 0xC;
// errno values: ENOEXEC, EBADF, EACCES and EINVAL.
constexpr uint32_t enoexec = 8, ebadf = 9, eacces = 0xD, einval = 0x16;
// Win32 errors that the error table leaves out but maps by range: the
// sharing and locking errors to EACCES, and the bad executable's to ENOEXEC
// (MIN_/MAX_EACCES_RANGE and MIN_/MAX_EXEC_ERROR).
constexpr uint32_t min_eacces_range = 0x13, max_eacces_range = 0x24, min_exec_error = 0xBC,
                   max_exec_error = 0xCA;
// The error table's 45 entries: {Win32 error, errno}.
constexpr uint32_t errtable_entry = 8, errtable_errno = 4, errtable_entries = 45;

// The ioinfo entries, 32 to a block: the OS handle, its flags (FOPEN,
// FDEV), the byte a pipe read ahead, whether the lock is made, and the lock.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_block = 32 * ioinfo_size, ioinfo_blocks = 64;
constexpr uint32_t ioinfo_osfhnd = 0, ioinfo_osfile = 4, ioinfo_pipech = 5, ioinfo_lockinitflag = 8,
                   ioinfo_lock = 0xC;
constexpr uint8_t fopen = 0x01, fdev = 0x40;
constexpr uint32_t no_handle = 0xFFFFFFFFu; // INVALID_HANDLE_VALUE, a free entry's
constexpr uint32_t failed = 0xFFFFFFFFu;

// The locks of the lock table that these take: the lock table's own
// (_LOCKTAB_LOCK), which guards the making of the handles' critical
// sections; _IOB_SCAN_LOCK, for the table of streams; _OSFHND_LOCK, for
// the handle table; and _STREAM_LOCKS, the first of _iob's streams' locks.
constexpr uint32_t locktab_lock = 0x11, iob_scan_lock = 2, osfhnd_lock = 0x12, stream_locks = 0x1C;

// A FILE's fields, the bits of _flag that say it is in use (_IOREAD,
// _IOWRT, _IORW), and the critical section after the FILE of a stream that
// _getstream allocates (_FILEX).
constexpr uint32_t file_ptr = 0, file_cnt = 4, file_base = 8, file_flag = 0xC, file_file = 0x10,
                   file_tmpfname = 0x1C, file_lock = 0x20;
constexpr uint32_t file_size = 0x20, filex_size = 0x38;
constexpr uint8_t file_inuse = 0x83;
constexpr uint32_t iob_entries = 20;

// __app_type's _CONSOLE_APP, whose standard handles go to SetStdHandle too;
// STD_INPUT_HANDLE, whose stdout and stderr are the next ones down.
constexpr uint32_t console_app = 1, std_input_handle = 0xFFFFFFF6u;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

uint32_t nhandle(const rc::Cpu& c) { return rd32(c, civ3::globals::_nhandle); }

// The slot of __pioinfo that holds the block of `fh` (the original shifts
// it arithmetically), the entry's offset in the block, and the entry.
uint32_t block_slot(uint32_t fh) { return civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(fh) >> 5); }
uint32_t entry_offset(uint32_t fh) { return (fh & 31) * ioinfo_size; }
uint32_t entry(const rc::Cpu& c, uint32_t fh) { return rd32(c, block_slot(fh)) + entry_offset(fh); }

uint32_t piob_slot(const rc::Cpu& c, uint32_t i) { return rd32(c, civ3::globals::__piob) + 4 * i; }

// The import `slot` called as the original's `call [slot]` at `depth` below
// the entry esp.
uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {},
                   uint32_t ret = rc::return_to_host) {
	return civ3::call_indirect_at(c, depth, rd32(c, slot), args, ret);
}

// A handle that is not open: errno EBADF and _doserrno 0, -1 returned.
// `ret` is the return address of the _errno call; __doserrno's follows it.
uint32_t bad_handle(rc::Cpu& c, uint32_t depth, uint32_t ret) {
	wr32(c, civ3::call_at(c, depth, civ3__errno, {}, ret), ebadf);
	wr32(c, civ3::call_at(c, depth, civ3___doserrno, {}, ret + 0xb), 0);
	return failed;
}

// _set_osfhnd's and _free_osfhnd's EBADF, with the entry's offset in esi and
// its block's slot in edi once the handle is in range, as in the original;
// `ret` is the return address of the _errno call.
uint32_t bad_entry(rc::Cpu& c, uint32_t fh, uint32_t ret) {
	const bool in_range = fh < nhandle(c);
	const civ3::Holding esi(c, &rc::Cpu::esi, in_range ? entry_offset(fh) : c.esi);
	const civ3::Holding edi(c, &rc::Cpu::edi, in_range ? block_slot(fh) : c.edi);
	return bad_handle(c, 8, ret);
}

// _set_osfhnd's and _free_osfhnd's console case: stdin, stdout and stderr
// are Windows' standard handles too.
void set_std_handle(rc::Cpu& c, uint32_t depth, uint32_t fh, uint32_t handle) {
	if (rd32(c, civ3::globals::__app_type) == console_app && fh < 3)
		import_at(c, depth, civ3::imports::SetStdHandle, {std_input_handle - fh, handle});
}

// A handle entry's lock is made on its first use, under the lock-table
// lock, which another thread may have made it under meanwhile.
void make_lock(rc::Cpu& c, uint32_t depth, uint32_t e) {
	civ3::call_at(c, depth, civ3__lock, {locktab_lock});
	if (!rd32(c, e + ioinfo_lockinitflag)) {
		import_at(c, depth, civ3::imports::InitializeCriticalSection, {e + ioinfo_lock});
		wr32(c, e + ioinfo_lockinitflag, rd32(c, e + ioinfo_lockinitflag) + 1);
	}
	civ3::call_at(c, depth, civ3__unlock, {locktab_lock});
}

// _iob's streams, from its first entry to its last's start, have locks of
// the lock table, which this gives; -1 for another stream.
uint32_t iob_lock(uint32_t stream) {
	constexpr uint32_t iob = civ3::globals::_iob;
	if (stream < iob || stream > iob + (iob_entries - 1) * file_size) return failed;
	return static_cast<uint32_t>(static_cast<int32_t>(stream - iob) >> 5) + stream_locks;
}

} // namespace

// The address of the thread's errno and _doserrno.
CIV3_CDECL(_errno) { return civ3::call(c, civ3__getptd) + ptd_errno; }

CIV3_CDECL(__doserrno) { return civ3::call(c, civ3__getptd) + ptd_doserrno; }

// _dosmaperr(oserrno): keeps the Win32 error in _doserrno and sets errno to
// the table's errno for it, or by its range. Returns errno's address.
CIV3_CDECL(_dosmaperr) {
	constexpr uint32_t table = civ3::globals::errtable;
	const uint32_t oserrno = A(0);
	// The original saves esi first.
	wr32(c, civ3::call_at(c, 4, civ3___doserrno), oserrno);
	uint32_t i = 0;
	while (i < errtable_entries && rd32(c, table + i * errtable_entry) != oserrno) ++i;
	uint32_t value;
	if (i < errtable_entries)
		value = rd32(c, table + i * errtable_entry + errtable_errno);
	else if (oserrno >= min_eacces_range && oserrno <= max_eacces_range)
		value = eacces;
	else if (oserrno >= min_exec_error && oserrno <= max_exec_error)
		value = enoexec;
	else
		value = einval;
	// The original holds the entry's index in esi, 45 for none.
	const civ3::Holding esi(c, &rc::Cpu::esi, i);
	const uint32_t err = civ3::call_at(c, 4, civ3__errno);
	wr32(c, err, value);
	return err;
}

// _get_osfhandle(fh): the OS handle of an open handle (FOPEN), else -1 with
// errno EBADF and _doserrno 0.
CIV3_CDECL(_get_osfhandle) {
	const uint32_t fh = A(0);
	if (fh < nhandle(c)) {
		const uint32_t e = entry(c, fh);
		if (rd8(c, e + ioinfo_osfile) & fopen) return rd32(c, e + ioinfo_osfhnd);
	}
	return bad_handle(c, 0, rc::return_to_host);
}

// _set_osfhnd(fh, value): gives a free entry (OS handle -1) its OS handle,
// in a console program also Windows' standard handle for fh 0 to 2. 0, or -1
// with errno EBADF for a handle out of range or one that has an OS handle.
// FOPEN is not looked at.
CIV3_CDECL(_set_osfhnd) {
	constexpr uint32_t self = civ3::entries::_set_osfhnd;
	const uint32_t fh = A(0), value = A(1);
	// Later code reads the edi that the original saves under esi, and the ebx
	// it saves under them to set the handle (or the return address of the
	// _errno call there).
	civ3::leave(c, -8, c.edi);
	if (fh < nhandle(c) && rd32(c, entry(c, fh) + ioinfo_osfhnd) == no_handle) {
		civ3::leave(c, -12, c.ebx);
		set_std_handle(c, 12, fh, value);
		wr32(c, entry(c, fh) + ioinfo_osfhnd, value);
		return 0;
	}
	return bad_entry(c, fh, self + 0x68);
}

// _free_osfhnd(fh): frees an open entry's OS handle (-1), in a console
// program also Windows' standard handle for fh 0 to 2. 0, or -1 with errno
// EBADF for a handle out of range, not open or without an OS handle. FOPEN
// stays: _close_lk clears it.
CIV3_CDECL(_free_osfhnd) {
	const uint32_t fh = A(0);
	// Later code reads the esi that the original saves.
	civ3::leave(c, -4, c.esi);
	if (fh < nhandle(c)) {
		const uint32_t e = entry(c, fh);
		if ((rd8(c, e + ioinfo_osfile) & fopen) && rd32(c, e + ioinfo_osfhnd) != no_handle) {
			set_std_handle(c, 8, fh, 0);
			wr32(c, entry(c, fh) + ioinfo_osfhnd, no_handle);
			return 0;
		}
	}
	return bad_entry(c, fh, rc::return_to_host);
}

// _alloc_osfhnd(): the first entry that is not open, under the handle
// table's lock, its OS handle set to -1 and its own lock held, which _sopen
// releases. With every block full it allocates the next block of 32 and
// takes its first; -1 when all 64 blocks are full or the allocation fails,
// without errno (_sopen sets EMFILE).
CIV3_CDECL(_alloc_osfhnd) {
	// The original reserves two locals and saves four registers, and holds
	// the block's slot in ebp, the entry in esi and the handle in edi.
	constexpr uint32_t depth = 0x18;
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.ebp), esi(c, &rc::Cpu::esi, c.esi), edi(c, &rc::Cpu::edi, failed);
	civ3::call_at(c, depth, civ3__lock, {osfhnd_lock});
	uint32_t fh = failed;
	uint32_t block = 0;
	for (; block < ioinfo_blocks; ++block) {
		const uint32_t slot = civ3::globals::__pioinfo + 4 * block;
		c.ebp = slot;
		uint32_t e = rd32(c, slot);
		if (!e) {
			const uint32_t entries = civ3::call_at(c, depth, civ3_malloc, {ioinfo_block});
			if (entries) {
				wr32(c, civ3::globals::_nhandle, nhandle(c) + 32);
				wr32(c, slot, entries);
				// The end is read again from the slot after each entry.
				for (e = entries; e < rd32(c, slot) + ioinfo_block; e += ioinfo_size) {
					rc::wr8(c.mem, e + ioinfo_osfile, 0);
					wr32(c, e + ioinfo_osfhnd, no_handle);
					wr32(c, e + ioinfo_lockinitflag, 0);
					rc::wr8(c.mem, e + ioinfo_pipech, '\n');
				}
				fh = block * 32;
				c.edi = fh;
				civ3::call_at(c, depth, civ3__lock_fhandle, {fh});
			}
			break;
		}
		bool found = false;
		// The end is read again from the slot after each entry.
		for (; e < rd32(c, slot) + ioinfo_block; e += ioinfo_size) {
			if (rd8(c, e + ioinfo_osfile) & fopen) continue;
			c.esi = e;
			if (!rd32(c, e + ioinfo_lockinitflag)) make_lock(c, depth, e);
			import_at(c, depth, civ3::imports::EnterCriticalSection, {e + ioinfo_lock});
			// Another thread may have opened it while this one waited.
			if (!(rd8(c, e + ioinfo_osfile) & fopen)) {
				found = true;
				break;
			}
			import_at(c, depth, civ3::imports::LeaveCriticalSection, {e + ioinfo_lock});
		}
		if (found) {
			wr32(c, e + ioinfo_osfhnd, no_handle);
			fh = static_cast<uint32_t>(static_cast<int32_t>(e - rd32(c, slot)) / static_cast<int32_t>(ioinfo_size)) +
			     block * 32;
			// The source's `if (fh != -1) break`: a handle number is never -1.
			if (fh != failed) break;
		}
	}
	c.ebp = civ3::globals::__pioinfo + 4 * block;
	civ3::call_at(c, depth, civ3__unlock, {osfhnd_lock});
	return fh;
}

// _lock_fhandle(fh): enters the entry's lock, making it first if need be.
// The handle is not checked: callers have checked it against _nhandle.
// Returns what EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_fhandle) {
	// The original saves three registers, and holds the entry in esi and its
	// offset in edi.
	constexpr uint32_t depth = 0xc;
	const uint32_t fh = A(0), e = entry(c, fh);
	const civ3::Holding esi(c, &rc::Cpu::esi, e), edi(c, &rc::Cpu::edi, entry_offset(fh));
	if (!rd32(c, e + ioinfo_lockinitflag)) make_lock(c, depth, e);
	return import_at(c, depth, civ3::imports::EnterCriticalSection, {entry(c, fh) + ioinfo_lock});
}

// _unlock_fhandle(fh): leaves the entry's lock. Returns what
// LeaveCriticalSection leaves in eax. Later code reads its argument and
// return address.
CIV3_CDECL(_unlock_fhandle) {
	const uint32_t fh = A(0);
	return import_at(c, 0, civ3::imports::LeaveCriticalSection, {entry(c, fh) + ioinfo_lock},
	                 civ3::entries::_unlock_fhandle + 0x21);
}

// _isatty(fh): whether the handle is a character device, as FDEV (0x40)
// rather than 1; 0 for a handle out of range, open or not.
CIV3_CDECL(_isatty) {
	const uint32_t fh = A(0);
	if (fh >= nhandle(c)) return 0;
	return rd8(c, entry(c, fh) + ioinfo_osfile) & fdev;
}

// _lock_file(stream): an _iob stream takes its lock of the lock table,
// another stream its own critical section. Returns what
// EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_file) {
	const uint32_t stream = A(0), lock = iob_lock(stream);
	if (lock != failed) return civ3::call(c, civ3__lock, {lock});
	return import_at(c, 0, civ3::imports::EnterCriticalSection, {stream + file_lock});
}

// _unlock_file(stream): leaves what _lock_file entered. Returns what
// LeaveCriticalSection leaves in eax. Later code reads the argument, GOG's
// return addresses and what the original leaves in ecx (the text reader's
// tests): the lock's number, which `pop ecx` takes off the stack, or _iob,
// which it compares with, for LeaveCriticalSection.
CIV3_CDECL(_unlock_file) {
	constexpr uint32_t self = civ3::entries::_unlock_file;
	const uint32_t stream = A(0), lock = iob_lock(stream);
	if (lock != failed) {
		const uint32_t r = civ3::call(c, civ3__unlock, {lock}, self + 0x22);
		c.ecx = lock;
		return r;
	}
	c.ecx = civ3::globals::_iob;
	return import_at(c, 0, civ3::imports::LeaveCriticalSection, {stream + file_lock}, self + 0x2e);
}

// _lock_file2(i, stream): the same for the stream at index i of __piob,
// told by the index (signed: below 20 it is one of _iob's).
CIV3_CDECL(_lock_file2) {
	const auto i = static_cast<int32_t>(A(0));
	if (i < static_cast<int32_t>(iob_entries)) return civ3::call(c, civ3__lock, {A(0) + stream_locks});
	return import_at(c, 0, civ3::imports::EnterCriticalSection, {A(1) + file_lock});
}

CIV3_CDECL(_unlock_file2) {
	const auto i = static_cast<int32_t>(A(0));
	if (i < static_cast<int32_t>(iob_entries)) return civ3::call(c, civ3__unlock, {A(0) + stream_locks});
	return import_at(c, 0, civ3::imports::LeaveCriticalSection, {A(1) + file_lock});
}

// _getstream(): a free stream for fopen, locked: the first of __piob's
// _nstream entries that is not in use (none of _IOREAD, _IOWRT, _IORW), or
// at the first empty slot a new one (a FILE and its critical section) that
// it allocates. Its _file is set to -1 and _ptr, _cnt, _base, _flag and
// _tmpfname to 0; _charbuf and _bufsiz keep what they held. NULL when every
// slot holds a stream in use or the allocation fails.
CIV3_CDECL(_getstream) {
	// The original saves three registers, and holds the index in esi and 0
	// in edi.
	constexpr uint32_t depth = 0xc;
	const civ3::Holding esi(c, &rc::Cpu::esi, c.esi), edi(c, &rc::Cpu::edi, 0);
	civ3::call_at(c, depth, civ3__lock, {iob_scan_lock});
	uint32_t stream = 0;
	const auto nstream = [&] { return static_cast<int32_t>(rd32(c, civ3::globals::_nstream)); };
	for (uint32_t i = 0; static_cast<int32_t>(i) < nstream(); ++i) {
		c.esi = i;
		const uint32_t s = rd32(c, piob_slot(c, i));
		if (!s) {
			const uint32_t filex = civ3::call_at(c, depth, civ3_malloc, {filex_size});
			wr32(c, piob_slot(c, i), filex);
			if (rd32(c, piob_slot(c, i))) {
				import_at(c, depth, civ3::imports::InitializeCriticalSection, {rd32(c, piob_slot(c, i)) + file_lock});
				import_at(c, depth, civ3::imports::EnterCriticalSection, {rd32(c, piob_slot(c, i)) + file_lock});
				stream = rd32(c, piob_slot(c, i));
			}
			break;
		}
		if (rd8(c, s + file_flag) & file_inuse) continue;
		civ3::call_at(c, depth, civ3__lock_file2, {i, s});
		// Another thread may have taken it while this one waited.
		const uint32_t again = rd32(c, piob_slot(c, i));
		if (!(rd8(c, again + file_flag) & file_inuse)) {
			stream = rd32(c, piob_slot(c, i));
			break;
		}
		civ3::call_at(c, depth, civ3__unlock_file2, {i, again});
	}
	if (stream) {
		wr32(c, stream + file_file, 0xFFFFFFFFu);
		wr32(c, stream + file_cnt, 0);
		wr32(c, stream + file_flag, 0);
		wr32(c, stream + file_base, 0);
		wr32(c, stream + file_ptr, 0);
		wr32(c, stream + file_tmpfname, 0);
	}
	civ3::call_at(c, depth, civ3__unlock, {iob_scan_lock});
	return stream;
}
