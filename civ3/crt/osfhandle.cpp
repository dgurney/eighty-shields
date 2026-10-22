// The C runtime's errno, its low-level I/O handle table and the locks of
// handles and streams (MSVC 6, multithreaded).
//
// errno and _doserrno are fields of the calling thread's data block, which
// _getptd returns. The handle table is __pioinfo's blocks of 32 ioinfo
// entries, which _ioinit makes at startup and _alloc_osfhnd adds to; each
// entry has a critical section of its own, made on its first use. The
// streams of _iob are locked through the runtime's lock table, the streams
// _getstream allocates beyond them through the critical section that
// follows their FILE. These run under every file and stream function.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(_getptd);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_lock_fhandle);
CIV3_HAND_WRITTEN(_lock_file2);
CIV3_RECOMPILED(_unlock_file2);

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

// The ioinfo entries, 32 to a block: the OS handle, its flags (FOPEN), the
// byte a pipe read ahead, whether the lock is made, and the lock.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_block = 32 * ioinfo_size, ioinfo_blocks = 64;
constexpr uint32_t ioinfo_osfhnd = 0, ioinfo_osfile = 4, ioinfo_pipech = 5, ioinfo_lockinitflag = 8,
                   ioinfo_lock = 0xC;
constexpr uint8_t osfile_fopen = 0x01;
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

// A handle that is not open: errno EBADF and _doserrno 0, -1 returned.
uint32_t bad_handle(rc::Cpu& c) {
	wr32(c, civ3::call(c, civ3__errno), ebadf);
	wr32(c, civ3::call(c, civ3___doserrno), 0);
	return failed;
}

// _set_osfhnd's and _free_osfhnd's console case: stdin, stdout and stderr
// are Windows' standard handles too.
void set_std_handle(rc::Cpu& c, uint32_t fh, uint32_t handle) {
	if (rd32(c, civ3::globals::__app_type) == console_app && fh < 3)
		civ3::call_import(c, civ3::imports::SetStdHandle, {std_input_handle - fh, handle});
}

// A handle entry's lock is made on its first use, under the lock-table
// lock, which another thread may have made it under meanwhile.
void make_lock(rc::Cpu& c, uint32_t e) {
	civ3::call(c, civ3__lock, {locktab_lock});
	if (!rd32(c, e + ioinfo_lockinitflag)) {
		civ3::call_import(c, civ3::imports::InitializeCriticalSection, {e + ioinfo_lock});
		wr32(c, e + ioinfo_lockinitflag, rd32(c, e + ioinfo_lockinitflag) + 1);
	}
	civ3::call(c, civ3__unlock, {locktab_lock});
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
	wr32(c, civ3::call(c, civ3___doserrno), oserrno);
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
	const uint32_t err = civ3::call(c, civ3__errno);
	wr32(c, err, value);
	return err;
}

// _get_osfhandle(fh): the OS handle of an open handle (FOPEN), else -1 with
// errno EBADF and _doserrno 0.
CIV3_CDECL(_get_osfhandle) {
	const uint32_t fh = A(0);
	if (fh < nhandle(c)) {
		const uint32_t e = entry(c, fh);
		if (rd8(c, e + ioinfo_osfile) & osfile_fopen) return rd32(c, e + ioinfo_osfhnd);
	}
	return bad_handle(c);
}

// _set_osfhnd(fh, value): gives a free entry (OS handle -1) its OS handle,
// in a console program also Windows' standard handle for fh 0 to 2. 0, or -1
// with errno EBADF for a handle out of range or one that has an OS handle.
// FOPEN is not looked at.
CIV3_CDECL(_set_osfhnd) {
	const uint32_t fh = A(0), value = A(1);
	if (fh < nhandle(c) && rd32(c, entry(c, fh) + ioinfo_osfhnd) == no_handle) {
		set_std_handle(c, fh, value);
		wr32(c, entry(c, fh) + ioinfo_osfhnd, value);
		return 0;
	}
	return bad_handle(c);
}

// _free_osfhnd(fh): frees an open entry's OS handle (-1), in a console
// program also Windows' standard handle for fh 0 to 2. 0, or -1 with errno
// EBADF for a handle out of range, not open or without an OS handle. FOPEN
// stays: _close_lk clears it.
CIV3_CDECL(_free_osfhnd) {
	const uint32_t fh = A(0);
	if (fh < nhandle(c)) {
		const uint32_t e = entry(c, fh);
		if ((rd8(c, e + ioinfo_osfile) & osfile_fopen) && rd32(c, e + ioinfo_osfhnd) != no_handle) {
			set_std_handle(c, fh, 0);
			wr32(c, entry(c, fh) + ioinfo_osfhnd, no_handle);
			return 0;
		}
	}
	return bad_handle(c);
}

// _alloc_osfhnd(): the first entry that is not open, under the handle
// table's lock, its OS handle set to -1 and its own lock held, which _sopen
// releases. With every block full it allocates the next block of 32 and
// takes its first; -1 when all 64 blocks are full or the allocation fails,
// without errno (_sopen sets EMFILE).
CIV3_CDECL(_alloc_osfhnd) {
	civ3::call(c, civ3__lock, {osfhnd_lock});
	uint32_t fh = failed;
	uint32_t block = 0;
	for (; block < ioinfo_blocks; ++block) {
		const uint32_t slot = civ3::globals::__pioinfo + 4 * block;
		uint32_t e = rd32(c, slot);
		if (!e) {
			const uint32_t entries = civ3::call(c, civ3_malloc, {ioinfo_block});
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
				civ3::call(c, civ3__lock_fhandle, {fh});
			}
			break;
		}
		bool found = false;
		// The end is read again from the slot after each entry.
		for (; e < rd32(c, slot) + ioinfo_block; e += ioinfo_size) {
			if (rd8(c, e + ioinfo_osfile) & osfile_fopen) continue;
			if (!rd32(c, e + ioinfo_lockinitflag)) make_lock(c, e);
			civ3::call_import(c, civ3::imports::EnterCriticalSection, {e + ioinfo_lock});
			// Another thread may have opened it while this one waited.
			if (!(rd8(c, e + ioinfo_osfile) & osfile_fopen)) {
				found = true;
				break;
			}
			civ3::call_import(c, civ3::imports::LeaveCriticalSection, {e + ioinfo_lock});
		}
		if (found) {
			wr32(c, e + ioinfo_osfhnd, no_handle);
			fh = static_cast<uint32_t>(static_cast<int32_t>(e - rd32(c, slot)) / static_cast<int32_t>(ioinfo_size)) +
			     block * 32;
			// The source's `if (fh != -1) break`: a handle number is never -1.
			if (fh != failed) break;
		}
	}
	civ3::call(c, civ3__unlock, {osfhnd_lock});
	return fh;
}

// _lock_fhandle(fh): enters the entry's lock, making it first if need be.
// The handle is not checked: callers have checked it against _nhandle.
// Returns what EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_fhandle) {
	const uint32_t fh = A(0), e = entry(c, fh);
	if (!rd32(c, e + ioinfo_lockinitflag)) make_lock(c, e);
	return civ3::call_import(c, civ3::imports::EnterCriticalSection, {entry(c, fh) + ioinfo_lock});
}

// _unlock_fhandle(fh): leaves the entry's lock. Returns what
// LeaveCriticalSection leaves in eax.
CIV3_CDECL(_unlock_fhandle) {
	const uint32_t fh = A(0);
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {entry(c, fh) + ioinfo_lock});
}

// _lock_file(stream): an _iob stream takes its lock of the lock table,
// another stream its own critical section. Returns what
// EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_file) {
	const uint32_t stream = A(0), lock = iob_lock(stream);
	if (lock != failed) return civ3::call(c, civ3__lock, {lock});
	return civ3::call_import(c, civ3::imports::EnterCriticalSection, {stream + file_lock});
}

// _unlock_file(stream): leaves what _lock_file entered. Returns what
// LeaveCriticalSection leaves in eax.
CIV3_CDECL(_unlock_file) {
	const uint32_t stream = A(0), lock = iob_lock(stream);
	if (lock != failed) return civ3::call(c, civ3__unlock, {lock});
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {stream + file_lock});
}

// _lock_file2(i, stream): the same for the stream at index i of __piob,
// told by the index (signed: below 20 it is one of _iob's).
CIV3_CDECL(_lock_file2) {
	const auto i = static_cast<int32_t>(A(0));
	if (i < static_cast<int32_t>(iob_entries)) return civ3::call(c, civ3__lock, {A(0) + stream_locks});
	return civ3::call_import(c, civ3::imports::EnterCriticalSection, {A(1) + file_lock});
}

// _getstream(): a free stream for fopen, locked: the first of __piob's
// _nstream entries that is not in use (none of _IOREAD, _IOWRT, _IORW), or
// at the first empty slot a new one (a FILE and its critical section) that
// it allocates. Its _file is set to -1 and _ptr, _cnt, _base, _flag and
// _tmpfname to 0; _charbuf and _bufsiz keep what they held. NULL when every
// slot holds a stream in use or the allocation fails.
CIV3_CDECL(_getstream) {
	civ3::call(c, civ3__lock, {iob_scan_lock});
	uint32_t stream = 0;
	const auto nstream = [&] { return static_cast<int32_t>(rd32(c, civ3::globals::_nstream)); };
	for (uint32_t i = 0; static_cast<int32_t>(i) < nstream(); ++i) {
		const uint32_t s = rd32(c, piob_slot(c, i));
		if (!s) {
			const uint32_t filex = civ3::call(c, civ3_malloc, {filex_size});
			wr32(c, piob_slot(c, i), filex);
			if (rd32(c, piob_slot(c, i))) {
				civ3::call_import(c, civ3::imports::InitializeCriticalSection, {rd32(c, piob_slot(c, i)) + file_lock});
				civ3::call_import(c, civ3::imports::EnterCriticalSection, {rd32(c, piob_slot(c, i)) + file_lock});
				stream = rd32(c, piob_slot(c, i));
			}
			break;
		}
		if (rd8(c, s + file_flag) & file_inuse) continue;
		civ3::call(c, civ3__lock_file2, {i, s});
		// Another thread may have taken it while this one waited.
		const uint32_t again = rd32(c, piob_slot(c, i));
		if (!(rd8(c, again + file_flag) & file_inuse)) {
			stream = rd32(c, piob_slot(c, i));
			break;
		}
		civ3::call(c, civ3__unlock_file2, {i, again});
	}
	if (stream) {
		wr32(c, stream + file_file, 0xFFFFFFFFu);
		wr32(c, stream + file_cnt, 0);
		wr32(c, stream + file_flag, 0);
		wr32(c, stream + file_base, 0);
		wr32(c, stream + file_ptr, 0);
		wr32(c, stream + file_tmpfname, 0);
	}
	civ3::call(c, civ3__unlock, {iob_scan_lock});
	return stream;
}
