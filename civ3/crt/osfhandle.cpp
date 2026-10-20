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
// These run under every file and stream function, so they keep the
// original's frames (civ3::push): its saved registers and locals, the return
// addresses of its calls (the entry plus the offset after each call), the
// registers its callees see and what it leaves in ecx and edx.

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

uint32_t nhandle(const rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::_nhandle); }

// The slot of __pioinfo that holds the block of `fh` (the original shifts
// it arithmetically), and the entry's offset in the block.
uint32_t block_slot(uint32_t fh) { return civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(fh) >> 5); }
uint32_t entry_offset(uint32_t fh) { return (fh & 31) * ioinfo_size; }

uint32_t piob_entry(const rc::Cpu& c, uint32_t i) {
	return rc::rd32(c.mem, rc::rd32(c.mem, civ3::globals::__piob) + 4 * i);
}

// A handle that is not open: errno EBADF and _doserrno 0, -1 returned.
// `ret` is the return address of the _errno call; __doserrno's follows it.
uint32_t bad_handle(rc::Cpu& c, uint32_t ret) {
	rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, ret), ebadf);
	rc::wr32(c.mem, civ3::call(c, civ3___doserrno, {}, ret + 0xb), 0);
	return 0xFFFFFFFFu;
}

// _set_osfhnd's and _free_osfhnd's console case: stdin, stdout and stderr
// are Windows' standard handles too. ecx is what the original's switch on
// the handle leaves.
void set_std_handle(rc::Cpu& c, uint32_t fh, uint32_t handle, uint32_t ret) {
	c.ecx = fh < 3 ? 0 : fh - 2;
	if (fh < 3) civ3::call_import(c, civ3::imports::SetStdHandle, {std_input_handle - fh, handle}, ret);
}

// A handle entry's lock is made on its first use, under the lock-table
// lock, which another thread may have made it under meanwhile. The entry is
// in esi; `at` is the return address of the _lock call, and the others
// follow it.
void make_lock(rc::Cpu& c, uint32_t at) {
	civ3::call(c, civ3__lock, {locktab_lock}, at);
	civ3::pop_ecx(c);
	if (!rc::rd32(c.mem, c.esi + ioinfo_lockinitflag)) {
		c.eax = c.esi + ioinfo_lock;
		civ3::call_import(c, civ3::imports::InitializeCriticalSection, {c.eax}, at + 0x11);
		rc::wr32(c.mem, c.esi + ioinfo_lockinitflag, rc::rd32(c.mem, c.esi + ioinfo_lockinitflag) + 1);
	}
	civ3::call(c, civ3__unlock, {locktab_lock}, at + 0x1b);
	civ3::pop_ecx(c);
}

} // namespace

// The address of the thread's errno and _doserrno.
CIV3_CDECL(_errno) { return civ3::call(c, civ3__getptd, {}, civ3::entries::_errno + 0x5) + ptd_errno; }

CIV3_CDECL(__doserrno) { return civ3::call(c, civ3__getptd, {}, civ3::entries::__doserrno + 0x5) + ptd_doserrno; }

// _dosmaperr(oserrno): keeps the Win32 error in _doserrno and sets errno to
// the table's errno for it, or by its range. Returns errno's address; ecx
// holds the errno a table entry gave.
CIV3_CDECL(_dosmaperr) {
	constexpr uint32_t self = civ3::entries::_dosmaperr;
	const uint32_t oserrno = A(0);
	civ3::push(c, c.esi);
	const uint32_t doserrno = civ3::call(c, civ3___doserrno, {}, self + 0x6);
	c.ecx = oserrno;
	c.esi = 0;
	rc::wr32(c.mem, doserrno, oserrno);
	constexpr uint32_t table = civ3::globals::errtable, end = table + errtable_entries * errtable_entry;
	for (c.eax = table; c.eax < end; c.eax += errtable_entry, ++c.esi) {
		if (rc::rd32(c.mem, c.eax) != oserrno) continue;
		const uint32_t err = civ3::call(c, civ3__errno, {}, self + 0x3e);
		c.ecx = rc::rd32(c.mem, table + c.esi * errtable_entry + errtable_errno);
		c.esi = civ3::pop(c);
		rc::wr32(c.mem, err, c.ecx);
		return err;
	}
	uint32_t value, ret;
	if (oserrno >= min_eacces_range && oserrno <= max_eacces_range) {
		value = eacces, ret = 0x31;
	} else if (oserrno >= min_exec_error && oserrno <= max_exec_error) {
		value = enoexec, ret = 0x5e;
	} else {
		value = einval, ret = 0x6b;
	}
	const uint32_t err = civ3::call(c, civ3__errno, {}, self + ret);
	rc::wr32(c.mem, err, value);
	c.esi = civ3::pop(c);
	return err;
}

// _get_osfhandle(fh): the OS handle of an open handle (FOPEN), else -1 with
// errno EBADF and _doserrno 0.
CIV3_CDECL(_get_osfhandle) {
	const uint32_t fh = A(0);
	c.eax = fh;
	if (fh < nhandle(c)) {
		c.ecx = rc::rd32(c.mem, block_slot(fh));
		c.eax = c.ecx + entry_offset(fh);
		if (rc::rd8(c.mem, c.eax + ioinfo_osfile) & fopen) return rc::rd32(c.mem, c.eax + ioinfo_osfhnd);
	}
	return bad_handle(c, civ3::entries::_get_osfhandle + 0x30);
}

// _set_osfhnd(fh, value): gives a free entry (OS handle -1) its OS handle,
// in a console program also Windows' standard handle for fh 0 to 2. 0, or -1
// with errno EBADF for a handle out of range or one that has an OS handle.
// FOPEN is not looked at.
CIV3_CDECL(_set_osfhnd) {
	constexpr uint32_t self = civ3::entries::_set_osfhnd;
	const uint32_t fh = A(0), value = A(1);
	c.ecx = fh;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	uint32_t r;
	bool set = false;
	if (fh < nhandle(c)) {
		c.edi = block_slot(fh);
		c.esi = entry_offset(fh);
		c.eax = rc::rd32(c.mem, c.edi);
		if (rc::rd32(c.mem, c.eax + c.esi + ioinfo_osfhnd) == no_handle) {
			civ3::push(c, c.ebx);
			c.ebx = value;
			if (rc::rd32(c.mem, civ3::globals::__app_type) == console_app)
				set_std_handle(c, fh, c.ebx, self + 0x59);
			c.eax = rc::rd32(c.mem, c.edi);
			rc::wr32(c.mem, c.eax + c.esi + ioinfo_osfhnd, c.ebx);
			r = 0;
			c.ebx = civ3::pop(c);
			set = true;
		}
	}
	if (!set) r = bad_handle(c, self + 0x68);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// _free_osfhnd(fh): frees an open entry's OS handle (-1), in a console
// program also Windows' standard handle for fh 0 to 2. 0, or -1 with errno
// EBADF for a handle out of range, not open or without an OS handle. FOPEN
// stays: _close_lk clears it.
CIV3_CDECL(_free_osfhnd) {
	constexpr uint32_t self = civ3::entries::_free_osfhnd;
	const uint32_t fh = A(0);
	c.ecx = fh;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	uint32_t r;
	bool freed = false;
	if (fh < nhandle(c)) {
		c.edi = block_slot(fh);
		c.esi = entry_offset(fh);
		c.eax = rc::rd32(c.mem, c.edi) + c.esi;
		if ((rc::rd8(c.mem, c.eax + ioinfo_osfile) & fopen) &&
		    rc::rd32(c.mem, c.eax + ioinfo_osfhnd) != no_handle) {
			if (rc::rd32(c.mem, civ3::globals::__app_type) == console_app) {
				c.eax = 0;
				set_std_handle(c, fh, c.eax, self + 0x5c);
			}
			c.eax = rc::rd32(c.mem, c.edi);
			rc::wr32(c.mem, c.eax + c.esi + ioinfo_osfhnd, no_handle);
			r = 0;
			freed = true;
		}
	}
	if (!freed) r = bad_handle(c, self + 0x6b);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// _alloc_osfhnd(): the first entry that is not open, under the handle
// table's lock, its OS handle set to -1 and its own lock held, which _sopen
// releases. With every block full it allocates the next block of 32 and
// takes its first; -1 when all 64 blocks are full or the allocation fails,
// without errno (_sopen sets EMFILE).
CIV3_CDECL(_alloc_osfhnd) {
	constexpr uint32_t self = civ3::entries::_alloc_osfhnd;
	constexpr uint32_t pioinfo = civ3::globals::__pioinfo, pioinfo_end = pioinfo + 4 * ioinfo_blocks;
	// Two locals that `push ecx` reserves: the first handle of the block
	// being searched, and the block's index.
	civ3::push(c, c.ecx);
	const uint32_t first_handle = c.esp;
	civ3::push(c, c.ecx);
	const uint32_t block_index = c.esp;
	civ3::push(c, c.ebx);
	civ3::push(c, c.ebp);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = 0xFFFFFFFFu;
	civ3::call(c, civ3__lock, {osfhnd_lock}, self + 0x10);
	c.ebx = 0;
	civ3::pop_ecx(c);
	rc::wr32(c.mem, block_index, c.ebx);
	rc::wr32(c.mem, first_handle, c.ebx);
	c.ebp = pioinfo;
	for (;;) {
		c.esi = rc::rd32(c.mem, c.ebp);
		if (!c.esi) {
			c.esi = ioinfo_block;
			c.eax = civ3::call(c, civ3_malloc, {c.esi}, self + 0xcf);
			civ3::pop_ecx(c);
			if (c.eax) {
				rc::wr32(c.mem, civ3::globals::_nhandle, nhandle(c) + 32);
				c.ecx = pioinfo + 4 * c.ebx;
				c.edx = c.eax + ioinfo_block;
				rc::wr32(c.mem, c.ecx, c.eax);
				// The end is read again from the slot after each entry.
				while (c.eax < c.edx) {
					rc::wr8(c.mem, c.eax + ioinfo_osfile, 0);
					rc::wr32(c.mem, c.eax + ioinfo_osfhnd, no_handle);
					rc::wr32(c.mem, c.eax + ioinfo_lockinitflag, 0);
					rc::wr8(c.mem, c.eax + ioinfo_pipech, '\n');
					c.edx = rc::rd32(c.mem, c.ecx);
					c.eax += ioinfo_size;
					c.edx += c.esi;
				}
				c.ebx <<= 5;
				c.edi = c.ebx;
				civ3::call(c, civ3__lock_fhandle, {c.edi}, self + 0x111);
				civ3::pop_ecx(c);
			}
			break;
		}
		bool found = false;
		// The end is read again from the slot after each entry.
		for (c.eax = c.esi + ioinfo_block; c.esi < c.eax; c.eax = rc::rd32(c.mem, c.ebp) + ioinfo_block) {
			if (!(rc::rd8(c.mem, c.esi + ioinfo_osfile) & fopen)) {
				if (!rc::rd32(c.mem, c.esi + ioinfo_lockinitflag)) make_lock(c, self + 0x48);
				c.ebx = c.esi + ioinfo_lock;
				civ3::call_import(c, civ3::imports::EnterCriticalSection, {c.ebx}, self + 0x6e);
				// Another thread may have opened it while this one waited.
				if (!(rc::rd8(c.mem, c.esi + ioinfo_osfile) & fopen)) {
					found = true;
					break;
				}
				civ3::call_import(c, civ3::imports::LeaveCriticalSection, {c.ebx}, self + 0x7b);
				c.ebx = rc::rd32(c.mem, block_index);
			}
			c.esi += ioinfo_size;
		}
		if (found) {
			rc::wr32(c.mem, c.esi + ioinfo_osfhnd, no_handle);
			c.eax = c.esi - rc::rd32(c.mem, c.ebp);
			// push 24h; pop ecx, then cdq; idiv ecx.
			civ3::push(c, ioinfo_size);
			c.ecx = civ3::pop(c);
			const int32_t offset = static_cast<int32_t>(c.eax);
			c.eax = static_cast<uint32_t>(offset / static_cast<int32_t>(c.ecx));
			c.edx = static_cast<uint32_t>(offset % static_cast<int32_t>(c.ecx));
			c.edi = c.eax + rc::rd32(c.mem, first_handle);
			// The source's `if (fh != -1) break`: a handle number is never -1.
			if (c.edi != 0xFFFFFFFFu) break;
			c.ebx = rc::rd32(c.mem, block_index);
		}
		rc::wr32(c.mem, first_handle, rc::rd32(c.mem, first_handle) + 32);
		c.ebp += 4;
		++c.ebx;
		rc::wr32(c.mem, block_index, c.ebx);
		if (static_cast<int32_t>(c.ebp) >= static_cast<int32_t>(pioinfo_end)) break;
	}
	civ3::call(c, civ3__unlock, {osfhnd_lock}, self + 0x119);
	civ3::pop_ecx(c);
	const uint32_t fh = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	c.ecx = civ3::pop(c);
	return fh;
}

// _lock_fhandle(fh): enters the entry's lock, making it first if need be.
// The handle is not checked: callers have checked it against _nhandle.
// Returns what EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_fhandle) {
	constexpr uint32_t self = civ3::entries::_lock_fhandle;
	const uint32_t fh = A(0);
	civ3::push(c, c.ebx);
	c.ecx = static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
	c.eax = fh & 31;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = block_slot(fh);
	c.edi = entry_offset(fh);
	c.esi = rc::rd32(c.mem, c.ebx) + c.edi;
	if (!rc::rd32(c.mem, c.esi + ioinfo_lockinitflag)) make_lock(c, self + 0x32);
	c.eax = rc::rd32(c.mem, c.ebx) + c.edi + ioinfo_lock;
	const uint32_t r = civ3::call_import(c, civ3::imports::EnterCriticalSection, {c.eax}, self + 0x5b);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}

// _unlock_fhandle(fh): leaves the entry's lock. Returns what
// LeaveCriticalSection leaves in eax.
CIV3_CDECL(_unlock_fhandle) {
	const uint32_t fh = A(0);
	c.ecx = rc::rd32(c.mem, block_slot(fh));
	c.eax = c.ecx + entry_offset(fh) + ioinfo_lock;
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {c.eax}, civ3::entries::_unlock_fhandle + 0x21);
}

// _isatty(fh): whether the handle is a character device, as FDEV (0x40)
// rather than 1; 0 for a handle out of range, open or not.
CIV3_CDECL(_isatty) {
	const uint32_t fh = A(0);
	if (fh >= nhandle(c)) return 0;
	c.ecx = rc::rd32(c.mem, block_slot(fh));
	return rc::rd8(c.mem, c.ecx + entry_offset(fh) + ioinfo_osfile) & fdev;
}

// _lock_file(stream): an _iob stream (any address from _iob's first entry
// to its last's start) takes its lock of the lock table, another stream its
// own critical section. Returns what EnterCriticalSection leaves in eax.
CIV3_CDECL(_lock_file) {
	constexpr uint32_t self = civ3::entries::_lock_file;
	const uint32_t stream = A(0);
	c.ecx = civ3::globals::_iob;
	if (stream >= c.ecx && stream <= c.ecx + (iob_entries - 1) * file_size) {
		c.eax = (static_cast<int32_t>(stream - c.ecx) >> 5) + stream_locks;
		const uint32_t r = civ3::call(c, civ3__lock, {c.eax}, self + 0x22);
		civ3::pop_ecx(c);
		return r;
	}
	c.eax = stream + file_lock;
	return civ3::call_import(c, civ3::imports::EnterCriticalSection, {c.eax}, self + 0x2e);
}

// _unlock_file(stream): leaves what _lock_file entered. Returns what
// LeaveCriticalSection leaves in eax.
CIV3_CDECL(_unlock_file) {
	constexpr uint32_t self = civ3::entries::_unlock_file;
	const uint32_t stream = A(0);
	c.ecx = civ3::globals::_iob;
	if (stream >= c.ecx && stream <= c.ecx + (iob_entries - 1) * file_size) {
		c.eax = (static_cast<int32_t>(stream - c.ecx) >> 5) + stream_locks;
		const uint32_t r = civ3::call(c, civ3__unlock, {c.eax}, self + 0x22);
		civ3::pop_ecx(c);
		return r;
	}
	c.eax = stream + file_lock;
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {c.eax}, self + 0x2e);
}

// _lock_file2(i, stream): the same for the stream at index i of __piob,
// told by the index (signed: below 20 it is one of _iob's).
CIV3_CDECL(_lock_file2) {
	constexpr uint32_t self = civ3::entries::_lock_file2;
	const uint32_t i = A(0);
	if (static_cast<int32_t>(i) < static_cast<int32_t>(iob_entries)) {
		c.eax = i + stream_locks;
		const uint32_t r = civ3::call(c, civ3__lock, {c.eax}, self + 0x12);
		civ3::pop_ecx(c);
		return r;
	}
	c.eax = A(1) + file_lock;
	return civ3::call_import(c, civ3::imports::EnterCriticalSection, {c.eax}, self + 0x22);
}

CIV3_CDECL(_unlock_file2) {
	constexpr uint32_t self = civ3::entries::_unlock_file2;
	const uint32_t i = A(0);
	if (static_cast<int32_t>(i) < static_cast<int32_t>(iob_entries)) {
		c.eax = i + stream_locks;
		const uint32_t r = civ3::call(c, civ3__unlock, {c.eax}, self + 0x12);
		civ3::pop_ecx(c);
		return r;
	}
	c.eax = A(1) + file_lock;
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {c.eax}, self + 0x22);
}

// _getstream(): a free stream for fopen, locked: the first of __piob's
// _nstream entries that is not in use (none of _IOREAD, _IOWRT, _IORW), or
// at the first empty slot a new one (a FILE and its critical section) that
// it allocates. Its _file is set to -1 and _ptr, _cnt, _base, _flag and
// _tmpfname to 0; _charbuf and _bufsiz keep what they held. NULL when every
// slot holds a stream in use or the allocation fails. ecx is 2, the lock
// number _unlock leaves in its argument.
CIV3_CDECL(_getstream) {
	constexpr uint32_t self = civ3::entries::_getstream;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = 0;
	c.edi = 0;
	civ3::call(c, civ3__lock, {iob_scan_lock}, self + 0xe);
	c.esi = 0;
	civ3::pop_ecx(c);
	const uint32_t piob = civ3::globals::__piob;
	if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nstream)) > 0) {
		for (;;) {
			c.eax = piob_entry(c, c.esi);
			if (!c.eax) {
				c.esi <<= 2;
				c.eax = civ3::call(c, civ3_malloc, {filex_size}, self + 0x6a);
				civ3::pop_ecx(c);
				c.ecx = rc::rd32(c.mem, piob);
				rc::wr32(c.mem, c.esi + c.ecx, c.eax);
				c.eax = rc::rd32(c.mem, c.esi + rc::rd32(c.mem, piob));
				if (c.eax) {
					c.eax += file_lock;
					civ3::call_import(c, civ3::imports::InitializeCriticalSection, {c.eax}, self + 0x8a);
					c.eax = rc::rd32(c.mem, c.esi + rc::rd32(c.mem, piob)) + file_lock;
					civ3::call_import(c, civ3::imports::EnterCriticalSection, {c.eax}, self + 0x96);
					c.eax = rc::rd32(c.mem, piob);
					c.edi = rc::rd32(c.mem, c.esi + c.eax);
				}
				break;
			}
			if (!(rc::rd8(c.mem, c.eax + file_flag) & file_inuse)) {
				civ3::call(c, civ3__lock_file2, {c.esi, c.eax}, self + 0x36);
				civ3::pop_ecx(c);
				// Another thread may have taken it while this one waited.
				c.ecx = rc::rd32(c.mem, piob);
				c.eax = rc::rd32(c.mem, c.ecx + 4 * c.esi);
				if (!(rc::rd8(c.mem, c.eax + file_flag) & file_inuse)) {
					c.edi = rc::rd32(c.mem, c.ecx + 4 * c.esi);
					break;
				}
				civ3::call(c, civ3__unlock_file2, {c.esi, c.eax}, self + 0x4e);
				civ3::pop_ecx(c);
			}
			++c.esi;
			if (static_cast<int32_t>(c.esi) >= static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nstream))) break;
		}
		if (c.edi) {
			rc::wr32(c.mem, c.edi + file_file, 0xFFFFFFFFu);
			rc::wr32(c.mem, c.edi + file_cnt, c.ebx);
			rc::wr32(c.mem, c.edi + file_flag, c.ebx);
			rc::wr32(c.mem, c.edi + file_base, c.ebx);
			rc::wr32(c.mem, c.edi + file_ptr, c.ebx);
			rc::wr32(c.mem, c.edi + file_tmpfname, c.ebx);
		}
	}
	civ3::call(c, civ3__unlock, {iob_scan_lock}, self + 0xc1);
	civ3::pop_ecx(c);
	const uint32_t stream = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return stream;
}
