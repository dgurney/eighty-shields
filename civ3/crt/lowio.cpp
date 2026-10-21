// The C runtime's low-level I/O on handles (MSVC 6, multithreaded): open,
// close, seek, read and write over the ioinfo table, and the size and mode
// changes that open needs for a text file ending in Ctrl-Z.
//
// The table (__pioinfo, blocks of 32 entries) stays in guest memory, where
// the stdio layer above and the state hashes see it, and the files are the
// HLE's, reached through the import table as the original reaches them.
// _close, _lseek, _read and _write take the handle's lock around their _lk
// functions; _sopen hands back a handle that _alloc_osfhnd locked.
//
// The stdio functions above call these in loops on the same stack. They
// leave below the stack only what later code reads of the original's frames
// (tools/recomp/data/kept.json), and call at the original's depths with the
// registers that the callees save there as the original holds them; the
// buffers they pass to ReadFile and WriteFile are at the original's places.
// _sopen keeps the original's frame and registers (civ3::push in
// civ3/include/civ3/override.h), as later code reads most of its frame.

#include "civ3/override.h"

#include <algorithm>

CIV3_HAND_WRITTEN(_chkstk);
CIV3_HAND_WRITTEN(memset);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_get_osfhandle);
CIV3_HAND_WRITTEN(_set_osfhnd);
CIV3_HAND_WRITTEN(_free_osfhnd);
CIV3_HAND_WRITTEN(_alloc_osfhnd);
CIV3_HAND_WRITTEN(_lock_fhandle);
CIV3_HAND_WRITTEN(_unlock_fhandle);
CIV3_HAND_WRITTEN(_close);
CIV3_HAND_WRITTEN(_close_lk);
CIV3_HAND_WRITTEN(_lseek_lk);
CIV3_HAND_WRITTEN(_read_lk);
CIV3_HAND_WRITTEN(_write_lk);
CIV3_HAND_WRITTEN(_chsize_lk);
CIV3_HAND_WRITTEN(_setmode_lk);

namespace {

// The ioinfo entries, 0x24 bytes in blocks of 32: the OS handle, the osfile
// flags and the character a pipe or device read ahead (pipech, LF for none).
constexpr uint32_t ioinfo_osfhnd = 0, ioinfo_osfile = 4, ioinfo_pipech = 5;
// osfile: FOPEN, FEOFLAG (Ctrl-Z read), FCRLF (the last read ended in LF),
// FPIPE, FNOINHERIT, FAPPEND, FDEV and FTEXT.
constexpr uint8_t fopen = 0x01, feoflag = 0x02, fcrlf = 0x04, fpipe = 0x08, fnoinherit = 0x10, fappend = 0x20,
                  fdev = 0x40, ftext = 0x80;

// _open's flags.
constexpr uint32_t o_accmode = 3, o_rdonly = 0, o_wronly = 1, o_rdwr = 2, o_append = 8, o_random = 0x10,
                   o_sequential = 0x20, o_temporary = 0x40, o_noinherit = 0x80, o_creat = 0x100, o_trunc = 0x200,
                   o_excl = 0x400, o_short_lived = 0x1000, o_text = 0x4000, o_binary = 0x8000;
// The share flags _SH_DENYRW, _SH_DENYWR, _SH_DENYRD and _SH_DENYNO, and
// _S_IWRITE of the permission mode.
constexpr uint32_t sh_denyrw = 0x10, sh_denywr = 0x20, sh_denyrd = 0x30, sh_denyno = 0x40, s_iwrite = 0x80;

// errno values and Win32 errors.
constexpr uint32_t ebadf = 9, eacces = 0xd, einval = 0x16, emfile = 0x18, enospc = 0x1c;
constexpr uint32_t error_access_denied = 5, error_broken_pipe = 0x6d, error_negative_seek = 0x83;

// CreateFileA's access rights, share modes, dispositions and attributes.
constexpr uint32_t generic_read = 0x80000000u, generic_write = 0x40000000u, file_share_read = 1,
                   file_share_write = 2, create_new = 1, create_always = 2, open_existing = 3, open_always = 4,
                   truncate_existing = 5, file_attribute_readonly = 1, file_attribute_normal = 0x80,
                   file_attribute_temporary = 0x100, file_flag_delete_on_close = 0x04000000,
                   file_flag_sequential_scan = 0x08000000, file_flag_random_access = 0x10000000;
// DELETE in the third byte of the access rights.
constexpr uint8_t delete_access_byte = 0x01;
// GetFileType's FILE_TYPE_CHAR and FILE_TYPE_PIPE; SetFilePointer's origins.
constexpr uint32_t file_type_char = 2, file_type_pipe = 3;
constexpr uint32_t seek_set = 0, seek_cur = 1, seek_end = 2;

constexpr uint8_t lf = '\n', cr = '\r', ctrl_z = 0x1a;
constexpr uint32_t failed = 0xFFFFFFFFu;

// _write_lk's buffer of translated text, and _chsize_lk's of zeros.
constexpr uint32_t lfbuf_size = 0x400, blanks_size = 0x1000;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void set_low_byte(uint32_t& r, uint8_t v) { r = (r & 0xFFFFFF00u) | v; }

// The slot in __pioinfo of the block that holds the handle; the original
// shifts the handle arithmetically. The entry's offset in its block.
uint32_t block_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}
uint32_t entry_offset(uint32_t fh) { return (fh & 31) * 0x24; }

// A handle's entry, its block read from the slot again each time, as the
// original reads it after a call or a write.
struct Entry {
	const rc::Cpu& c;
	const uint32_t slot, offset;
	Entry(const rc::Cpu& c, uint32_t fh) : c(c), slot(block_slot(fh)), offset(entry_offset(fh)) {}
	uint32_t at(uint32_t field) const { return rd32(c, slot) + offset + field; }
	uint32_t handle() const { return rd32(c, at(ioinfo_osfhnd)); }
	uint8_t osfile() const { return rd8(c, at(ioinfo_osfile)); }
};

// The locking functions' test that the handle is below _nhandle (unsigned)
// and open.
bool is_open(const rc::Cpu& c, uint32_t fh) {
	return fh < rd32(c, civ3::globals::_nhandle) && Entry(c, fh).osfile() & fopen;
}

// The import `slot` called as the original's `call [slot]` at `depth` below
// the entry esp.
uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {},
                   uint32_t ret = rc::return_to_host) {
	return civ3::call_indirect_at(c, depth, rd32(c, slot), args, ret);
}

// errno through _errno and _doserrno through __doserrno, called at `depth`.
void set_errno(rc::Cpu& c, uint32_t depth, uint32_t error, uint32_t ret = rc::return_to_host) {
	wr32(c, civ3::call_at(c, depth, civ3__errno, {}, ret), error);
}
void set_doserrno(rc::Cpu& c, uint32_t depth, uint32_t error, uint32_t ret = rc::return_to_host) {
	wr32(c, civ3::call_at(c, depth, civ3___doserrno, {}, ret), error);
}

// _close, _lseek, _read and _write: the _lk function under the handle's
// lock, or EBADF without an OS error for a handle that is not open. The
// original saves esi and edi and holds the handle in esi; the lock's
// argument stays on the stack under those of the _lk function, which it
// pushes again from its own (`args`, the handle first), and those under the
// unlock's. Later code reads those arguments and the unlock's return
// address.
uint32_t under_lock(rc::Cpu& c, uint32_t self, rc::HostFn lk, std::initializer_list<uint32_t> args) {
	const uint32_t fh = A(0);
	const auto n = static_cast<uint32_t>(args.size());
	const uint32_t unlock_ret = self + 0x39 + 4 * n;
	civ3::leave(c, -4, c.esi);
	const civ3::Holding esi(c, &rc::Cpu::esi, fh);
	if (!is_open(c, fh)) {
		set_errno(c, 4, ebadf, unlock_ret + 0xd);
		set_doserrno(c, 4, 0, unlock_ret + 0x18);
		return failed;
	}
	civ3::leave(c, -8, c.edi);
	civ3::call_at(c, 8, civ3__lock_fhandle, {fh});
	const uint32_t r = civ3::call_at(c, 12, lk, args);
	civ3::call_at(c, 12 + 4 * n, civ3__unlock_fhandle, {fh}, unlock_ret);
	return r;
}

// The epilogue of _sopen: `pop edi; pop esi; pop ebx; leave`.
uint32_t epilogue(rc::Cpu& c, uint32_t r) {
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
	return r;
}

} // namespace

// 0, or -1 with errno from the OS error. Closing stdout or stderr while the
// other one has the same OS handle leaves the OS handle open; either way the
// entry is freed. Without an OS handle it succeeds too.
CIV3_CDECL(_close_lk) {
	constexpr uint32_t self = civ3::entries::_close_lk;
	// The original saves esi and edi; later code reads the return addresses
	// of the calls under them.
	constexpr uint32_t depth = 8;
	const uint32_t fh = A(0);
	// It holds the handle in esi, and in edi stderr's OS handle, then the OS
	// error.
	const civ3::Holding esi(c, &rc::Cpu::esi, fh), edi(c, &rc::Cpu::edi, c.edi);
	bool close = civ3::call_at(c, depth, civ3__get_osfhandle, {fh}, self + 0xc) != failed;
	if (close && (fh == 1 || fh == 2)) {
		// stderr's argument stays on the stack under stdout's.
		c.edi = civ3::call_at(c, depth, civ3__get_osfhandle, {2}, self + 0x23);
		close = civ3::call_at(c, depth + 4, civ3__get_osfhandle, {1}) != c.edi;
	}
	uint32_t error = 0;
	if (close) {
		const uint32_t handle = civ3::call_at(c, depth, civ3__get_osfhandle, {fh}, self + 0x38);
		if (!import_at(c, depth, civ3::imports::CloseHandle, {handle}, self + 0x40))
			error = import_at(c, depth, civ3::imports::GetLastError);
	}
	c.edi = error;
	civ3::call_at(c, depth, civ3__free_osfhnd, {fh}, self + 0x56);
	wr8(c, Entry(c, fh).at(ioinfo_osfile), 0);
	if (!error) return 0;
	// _dosmaperr's callees see the handle's index in its block.
	c.esi = fh & 31;
	civ3::call_at(c, depth, civ3__dosmaperr, {error}, self + 0x78);
	return failed;
}

CIV3_CDECL(_close) { return under_lock(c, civ3::entries::_close, civ3__close_lk, {A(0)}); }

// The new position, or -1 with errno: EBADF without an OS handle (and
// _doserrno unchanged), else from the OS error. SetFilePointer's -1 with no
// error is a position. A seek that works clears FEOFLAG.
CIV3_CDECL(_lseek_lk) {
	constexpr uint32_t self = civ3::entries::_lseek_lk;
	// The original saves esi and edi; later code reads SetFilePointer's
	// arguments and the return addresses of the calls under them.
	constexpr uint32_t depth = 8;
	const uint32_t fh = A(0), offset = A(1), origin = A(2);
	// It holds the handle in esi.
	const civ3::Holding esi(c, &rc::Cpu::esi, fh);
	const uint32_t handle = civ3::call_at(c, depth, civ3__get_osfhandle, {fh}, self + 0xc);
	if (handle == failed) {
		set_errno(c, depth, ebadf);
		return failed;
	}
	const uint32_t pos = import_at(c, depth, civ3::imports::SetFilePointer, {handle, offset, 0, origin}, self + 0x30);
	// And the position in edi.
	const civ3::Holding edi(c, &rc::Cpu::edi, pos);
	const uint32_t error = pos == failed ? import_at(c, depth, civ3::imports::GetLastError) : 0;
	if (error) {
		civ3::call_at(c, depth, civ3__dosmaperr, {error}, self + 0x4b);
		return failed;
	}
	const uint32_t osfile = Entry(c, fh).at(ioinfo_osfile);
	wr8(c, osfile, rd8(c, osfile) & ~feoflag);
	return pos;
}

CIV3_CDECL(_lseek) { return under_lock(c, civ3::entries::_lseek, civ3__lseek_lk, {A(0), A(1), A(2)}); }

// The bytes read into the buffer, 0 at the end of the file, after a Ctrl-Z
// (FEOFLAG) and for a broken pipe, or -1 with errno: EBADF for
// ERROR_ACCESS_DENIED (a handle not open for reading), else from the OS
// error. A pipe or device first gives the character it read ahead. Text
// mode turns CR LF into LF in place and stops at a Ctrl-Z, which it leaves
// unread but for devices; a CR at the end of what was read reads one more
// byte to see whether LF follows, which a file seeks back over and a pipe
// or device keeps as its read-ahead.
CIV3_CDECL(_read_lk) {
	constexpr uint32_t self = civ3::entries::_read_lk;
	// The original's frame: ebp, 12 bytes of locals and three saved
	// registers, which later code reads, as it reads the arguments of
	// ReadFile and the return addresses of the calls under them.
	constexpr uint32_t depth = 0x1c;
	civ3::leave(c, -0x14, c.ebx);
	civ3::leave(c, -0x18, c.esi);
	civ3::leave(c, -0x1c, c.edi);
	// The bytes ReadFile read, and the byte after a CR at the end.
	const uint32_t done_at = c.esp - 0x10, peek_at = c.esp - 5;
	// The count's slot, which the original counts down for a read-ahead
	// character and then uses for the position in the buffer, as later code
	// reads it.
	const uint32_t count_at = c.esp + 12;
	const uint32_t fh = A(0), buf = A(1);
	uint32_t count = A(2);
	if (!count) return 0;
	const Entry entry(c, fh);
	const uint8_t flags = entry.osfile();
	if (flags & feoflag) return 0;
	// It holds the entry's offset in esi and the block's slot in edi.
	const civ3::Holding esi(c, &rc::Cpu::esi, entry.offset), edi(c, &rc::Cpu::edi, entry.slot);

	uint32_t to = buf, total = 0;
	if (flags & (fpipe | fdev)) {
		const uint8_t ahead = rd8(c, entry.at(ioinfo_pipech));
		if (ahead != lf) {
			wr32(c, count_at, --count);
			wr8(c, buf, ahead);
			to = buf + 1;
			total = 1;
			wr8(c, entry.at(ioinfo_pipech), lf);
		}
	}
	if (!import_at(c, depth, civ3::imports::ReadFile, {entry.handle(), to, count, done_at, 0}, self + 0x80)) {
		const uint32_t error = import_at(c, depth, civ3::imports::GetLastError, {}, self + 0x8a);
		// The original compares it through esi, which `push 5; pop esi` sets
		// and leaves the 5 on the stack.
		civ3::leave(c, -0x20, error_access_denied);
		c.esi = error_access_denied;
		if (error == error_access_denied) {
			set_errno(c, depth, ebadf, self + 0x96);
			set_doserrno(c, depth, error_access_denied, self + 0xa1);
		} else if (error == error_broken_pipe) {
			return 0;
		} else {
			civ3::call_at(c, depth, civ3__dosmaperr, {error}, self + 0xb4);
		}
		return failed;
	}

	const uint32_t done = rd32(c, done_at);
	total += done;
	const uint32_t osfile_at = entry.at(ioinfo_osfile);
	const uint8_t osfile = rd8(c, osfile_at);
	if (!(osfile & ftext)) return total;
	wr8(c, osfile_at, done && rd8(c, buf) == lf ? osfile | fcrlf : osfile & ~fcrlf);

	uint32_t src = buf, out = buf;
	const uint32_t end = buf + total;
	bool at_ctrl_z = false;
	while (src < end) {
		const uint8_t ch = rd8(c, src);
		if (ch == ctrl_z) {
			at_ctrl_z = true;
			break;
		}
		if (ch != cr) {
			wr8(c, out++, ch);
			++src;
		} else if (src < end - 1) {
			// CR LF is LF; a lone CR stays.
			if (rd8(c, src + 1) == lf) {
				wr8(c, out++, lf);
				src += 2;
			} else {
				wr8(c, out++, cr);
				++src;
			}
		} else {
			// The CR ends what was read: one more byte says whether LF
			// follows.
			++src;
			const bool read = import_at(c, depth, civ3::imports::ReadFile, {entry.handle(), peek_at, 1, done_at, 0},
			                            self + 0x150);
			if ((!read && import_at(c, depth, civ3::imports::GetLastError, {}, self + 0x15a)) || !rd32(c, done_at)) {
				wr8(c, out++, cr);
				continue;
			}
			const uint8_t peek = rd8(c, peek_at);
			if (entry.osfile() & (fpipe | fdev)) {
				// A pipe or device keeps the byte as its read-ahead.
				if (peek == lf) {
					wr8(c, out++, lf);
				} else {
					wr8(c, out++, cr);
					wr8(c, entry.at(ioinfo_pipech), peek);
				}
			} else if (out == buf && peek == lf) {
				wr8(c, out++, lf);
			} else {
				// A file seeks back over it, and leaves the LF to the next
				// read.
				civ3::call_at(c, depth, civ3__lseek_lk, {fh, failed, seek_cur}, self + 0x19c);
				if (peek != lf) wr8(c, out++, cr);
			}
		}
	}
	wr32(c, count_at, src);
	if (at_ctrl_z) {
		// A file or pipe stays at its end; a device reads on.
		const uint32_t at = entry.at(ioinfo_osfile);
		if (!(rd8(c, at) & fdev)) wr8(c, at, rd8(c, at) | feoflag);
	}
	return out - buf;
}

CIV3_CDECL(_read) { return under_lock(c, civ3::entries::_read, civ3__read_lk, {A(0), A(1), A(2)}); }

// The bytes of the buffer written, not counting the CRs that text mode puts
// before each LF, or -1 with errno: EBADF for ERROR_ACCESS_DENIED, else
// from the OS error. Nothing written without an OS error is ENOSPC, but for
// a device given a Ctrl-Z first, which gives 0. FAPPEND seeks to the end
// first. Text mode writes through a buffer on the stack, in chunks of about
// 0x400 bytes, and stops at the first chunk not written whole.
CIV3_CDECL(_write_lk) {
	// The original's frame: ebp, 0x414 bytes of locals and three saved
	// registers.
	constexpr uint32_t depth = 0x424;
	// The bytes WriteFile wrote, and the buffer text is translated into.
	const uint32_t done_at = c.esp - 0x10, lfbuf = c.esp - 0x418;
	// The handle's slot, which holds the OS error once the handle has been
	// used.
	const uint32_t error_at = c.esp + 4;
	const uint32_t fh = A(0), buf = A(1), count = A(2);
	if (!count) return 0;
	const Entry entry(c, fh);
	// It holds the entry's offset in esi, and 0 in edi but for the size of
	// a chunk of text.
	const civ3::Holding esi(c, &rc::Cpu::esi, entry.offset), edi(c, &rc::Cpu::edi, 0);
	if (entry.osfile() & fappend) civ3::call_at(c, depth, civ3__lseek_lk, {fh, 0, seek_end});

	uint32_t total = 0, lfs = 0, error = 0;
	if (entry.osfile() & ftext) {
		wr32(c, error_at, 0);
		uint32_t src = buf;
		do {
			// The test is after a character's one or two bytes, so the
			// buffer can take 0x401.
			uint32_t to = lfbuf;
			while (src - buf < count) {
				const uint8_t ch = rd8(c, src++);
				if (ch == lf) {
					++lfs;
					wr8(c, to++, cr);
				}
				wr8(c, to++, ch);
				if (static_cast<int32_t>(to - lfbuf) >= static_cast<int32_t>(lfbuf_size)) break;
			}
			const uint32_t chunk = to - lfbuf;
			if (!import_at(c, depth, civ3::imports::WriteFile, {entry.handle(), lfbuf, chunk, done_at, 0})) {
				error = import_at(c, depth, civ3::imports::GetLastError);
				wr32(c, error_at, error);
				break;
			}
			const uint32_t done = rd32(c, done_at);
			total += done;
			if (static_cast<int32_t>(done) < static_cast<int32_t>(chunk)) break;
		} while (src - buf < count);
	} else {
		if (import_at(c, depth, civ3::imports::WriteFile, {entry.handle(), buf, count, done_at, 0}))
			total = rd32(c, done_at);
		else
			error = import_at(c, depth, civ3::imports::GetLastError);
		wr32(c, error_at, error);
	}

	if (total) return total - lfs;
	if (error) {
		// The original compares it through esi.
		c.esi = error_access_denied;
		if (error == error_access_denied) {
			set_errno(c, depth, ebadf);
			set_doserrno(c, depth, error_access_denied);
		} else {
			civ3::call_at(c, depth, civ3__dosmaperr, {error});
		}
		return failed;
	}
	if ((entry.osfile() & fdev) && rd8(c, buf) == ctrl_z) return 0;
	set_errno(c, depth, enospc);
	set_doserrno(c, depth, 0);
	return failed;
}

CIV3_CDECL(_write) { return under_lock(c, civ3::entries::_write, civ3__write_lk, {A(0), A(1), A(2)}); }

// The mode before, O_TEXT or O_BINARY, or -1 with errno EINVAL for another
// mode (which _chsize_lk, its one caller, never passes). The handle is not
// checked.
CIV3_CDECL(_setmode_lk) {
	const uint32_t fh = A(0), mode = A(1);
	const uint32_t osfile_at = Entry(c, fh).at(ioinfo_osfile);
	const uint8_t flags = rd8(c, osfile_at);
	if (mode == o_binary) {
		wr8(c, osfile_at, flags & ~ftext);
	} else if (mode == o_text) {
		wr8(c, osfile_at, flags | ftext);
	} else {
		// The original saves esi and holds O_BINARY in it.
		const civ3::Holding esi(c, &rc::Cpu::esi, o_binary);
		set_errno(c, 4, einval);
		return failed;
	}
	return flags & ftext ? o_text : o_binary;
}

// 0, or -1: the file grows by zeros written in binary mode (EACCES for
// ERROR_ACCESS_DENIED, else what _write_lk set) or shrinks with
// SetEndOfFile (EACCES and the OS error). -1 also when it cannot be seeked,
// with what _lseek_lk set. The position is restored after a change.
CIV3_CDECL(_chsize_lk) {
	constexpr uint32_t self = civ3::entries::_chsize_lk;
	// The original's frame: ebp, the position and the zeros, and ebx and
	// esi, then edi.
	constexpr uint32_t depth = 0x1010, inner = depth + 4;
	const uint32_t blanks = c.esp - 0x1008;
	// The size's slot holds the mode before, while the file grows.
	const uint32_t mode_at = c.esp + 8;
	const uint32_t fh = A(0), size = A(1);
	// _chkstk probes the stack for the locals, page by page, from under the
	// saved ebp, and returns with esp below them.
	const uint32_t esp = c.esp;
	c.eax = blanks_size + 4;
	c.esp -= 8;
	wr32(c, c.esp, rc::return_to_host);
	civ3__chkstk(c);
	c.esp = esp;
	// It holds 0 in esi, then the result, and in edi the bytes to add (or
	// take away), then the OS error.
	const civ3::Holding esi(c, &rc::Cpu::esi, 0);
	const uint32_t pos = civ3::call_at(c, depth, civ3__lseek_lk, {fh, 0, seek_cur});
	if (pos == failed) return failed;
	const uint32_t end = civ3::call_at(c, depth, civ3__lseek_lk, {fh, 0, seek_end});
	if (end == failed) return failed;
	auto more = static_cast<int32_t>(size - end);
	const civ3::Holding edi(c, &rc::Cpu::edi, static_cast<uint32_t>(more));
	uint32_t r = 0;
	if (more > 0) {
		// memset's arguments stay on the stack under _setmode_lk's.
		civ3::call_at(c, inner, civ3_memset, {blanks, 0, blanks_size});
		wr32(c, mode_at, civ3::call_at(c, inner + 12, civ3__setmode_lk, {fh, o_binary}));
		do {
			const auto n = static_cast<uint32_t>(std::min(more, static_cast<int32_t>(blanks_size)));
			const uint32_t written = civ3::call_at(c, inner, civ3__write_lk, {fh, blanks, n});
			if (written == failed) {
				if (rd32(c, civ3::call_at(c, inner, civ3___doserrno)) == error_access_denied)
					set_errno(c, inner, eacces);
				r = failed;
				break;
			}
			more = static_cast<int32_t>(static_cast<uint32_t>(more) - written);
			c.edi = static_cast<uint32_t>(more);
		} while (more > 0);
		c.esi = r;
		civ3::call_at(c, inner, civ3__setmode_lk, {fh, rd32(c, mode_at)});
	} else if (more < 0) {
		// _lseek_lk's arguments stay on the stack under _get_osfhandle's.
		civ3::call_at(c, inner, civ3__lseek_lk, {fh, size, seek_set});
		const uint32_t handle = civ3::call_at(c, inner + 12, civ3__get_osfhandle, {fh});
		if (!import_at(c, inner, civ3::imports::SetEndOfFile, {handle})) {
			c.esi = r = failed;
			set_errno(c, inner, eacces);
			c.edi = import_at(c, inner, civ3::imports::GetLastError);
			set_doserrno(c, inner, c.edi);
		}
	}
	civ3::call_at(c, inner, civ3__lseek_lk, {fh, pos, seek_set});
	return r;
}

// A new handle for the file, or -1 with errno: EINVAL for an access mode of
// 3 or another share flag (no OS error), EMFILE with no handle left, else
// from the OS error of CreateFileA, or of CloseHandle where GetFileType does
// not know the file. Without O_BINARY or O_TEXT the mode is _fmode's. A text
// file opened for reading and writing whose last byte is Ctrl-Z loses it,
// and on any error there the handle is closed. The path's slot gets its top
// byte overwritten with the handle's FDEV and FPIPE bits once the file is
// open (the original keeps a flag there).
CIV3_CDECL(_sopen) {
	constexpr uint32_t self = civ3::entries::_sopen;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x1c;
	const uint32_t path_at = c.ebp + 8, oflag_at = c.ebp + 0xc, shflag_at = c.ebp + 0x10, pmode_at = c.ebp + 0x14;
	// The path's top byte says whether the file is a device or a pipe, and
	// the share flag's is the byte read from the end of the file.
	const uint32_t devpipe_at = path_at + 3, last_at = shflag_at + 3;
	// A SECURITY_ATTRIBUTES {nLength, lpSecurityDescriptor,
	// bInheritHandle}, CreateFileA's other arguments (the share mode's slot
	// later holds the end of the file) and the handle's osfile flags.
	const uint32_t sa = c.ebp - 0x1c, share_at = c.ebp - 0x10, end_at = share_at, access_at = c.ebp - 0xc,
	               create_at = c.ebp - 8, flags_at = c.ebp - 1;
	c.ecx = rd32(c, oflag_at);
	civ3::push(c, c.ebx);
	c.ebx = 0;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	wr32(c, sa, 0xc);
	wr32(c, sa + 4, c.ebx);
	if (c.ecx & o_noinherit) {
		wr32(c, sa + 8, c.ebx);
		wr8(c, flags_at, fnoinherit);
	} else {
		wr8(c, flags_at, 0);
		wr32(c, sa + 8, 1);
	}
	c.eax = o_binary;
	if (!(c.ecx & o_binary) && (c.ecx & o_text || rd32(c, civ3::globals::_fmode) != o_binary))
		wr8(c, flags_at, rd8(c, flags_at) | ftext);

	const auto invalid = [&] {
		set_errno(c, 0, einval, self + 0x109);
		set_doserrno(c, 0, c.ebx, self + 0x114);
		return epilogue(c, failed);
	};
	civ3::push(c, 3);
	c.esi = civ3::pop(c);
	c.eax = c.ecx & o_accmode;
	switch (c.eax) {
	case o_rdonly: wr32(c, access_at, generic_read); break;
	case o_wronly: wr32(c, access_at, generic_write); break;
	case o_rdwr: wr32(c, access_at, generic_read | generic_write); break;
	default: return invalid();
	}
	c.eax = rd32(c, shflag_at);
	switch (c.eax) {
	case sh_denyrw: wr32(c, share_at, c.ebx); break;
	case sh_denywr: wr32(c, share_at, file_share_read); break;
	case sh_denyrd: wr32(c, share_at, file_share_write); break;
	case sh_denyno: wr32(c, share_at, c.esi); break; // read and write
	default: return invalid();
	}
	c.edx = o_creat | o_trunc | o_excl;
	c.eax = o_excl;
	c.ecx &= c.edx;
	c.edi = o_creat;
	// Every combination has a disposition, so the original's EINVAL here
	// cannot happen: O_EXCL without O_CREAT is ignored.
	switch (c.ecx) {
	case 0:
	case o_excl: wr32(c, create_at, open_existing); break;
	case o_creat: wr32(c, create_at, open_always); break;
	case o_trunc:
	case o_trunc | o_excl: wr32(c, create_at, truncate_existing); break;
	case o_creat | o_trunc: wr32(c, create_at, create_always); break;
	default: wr32(c, create_at, create_new); break; // O_CREAT | O_EXCL, with or without O_TRUNC
	}

	c.eax = rd32(c, oflag_at);
	c.esi = file_attribute_normal;
	if (c.edi & c.eax) {
		c.ecx = ~rd32(c, civ3::globals::_umaskval) & rd32(c, pmode_at);
		if (!(c.ecx & s_iwrite)) {
			civ3::push(c, file_attribute_readonly);
			c.esi = civ3::pop(c);
		}
	}
	if (c.eax & o_temporary) {
		c.esi |= file_flag_delete_on_close;
		wr8(c, access_at + 2, rd8(c, access_at + 2) | delete_access_byte);
	}
	if (c.eax & o_short_lived) c.esi |= file_attribute_temporary;
	if (c.eax & o_sequential)
		c.esi |= file_flag_sequential_scan;
	else if (c.eax & o_random)
		c.esi |= file_flag_random_access;

	// The new handle comes locked.
	c.ebx = civ3::call(c, civ3__alloc_osfhnd, {}, self + 0x17d);
	c.edi = failed;
	if (c.ebx == c.edi) {
		set_errno(c, 0, emfile, self + 0x18b);
		set_doserrno(c, 0, 0, self + 0x196);
		return epilogue(c, c.edi);
	}

	c.esi = civ3::call_import(c, civ3::imports::CreateFileA,
	                          {rd32(c, path_at), rd32(c, access_at), rd32(c, share_at), sa, rd32(c, create_at), c.esi,
	                           0},
	                          self + 0x1b9);
	bool opened = c.esi != c.edi;
	if (opened) {
		c.eax = civ3::call_import(c, civ3::imports::GetFileType, {c.esi}, self + 0x1da);
		if (!c.eax) {
			civ3::call_import(c, civ3::imports::CloseHandle, {c.esi}, self + 0x1e5);
			opened = false;
		}
	}
	if (!opened) {
		c.eax = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x1c5);
		civ3::call(c, civ3__dosmaperr, {c.eax}, self + 0x1cb);
		civ3::pop_ecx(c);
		c.esi = c.edi;
	} else {
		if (c.eax == file_type_char)
			wr8(c, flags_at, rd8(c, flags_at) | fdev);
		else if (c.eax == file_type_pipe)
			wr8(c, flags_at, rd8(c, flags_at) | fpipe);
		civ3::push(c, c.esi);
		civ3::push(c, c.ebx);
		civ3::call(c, civ3__set_osfhnd, {}, self + 0x202);
		c.eax = static_cast<uint32_t>(static_cast<int32_t>(c.ebx) >> 5);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		const uint8_t flags = rd8(c, flags_at) | fopen;
		set_low_byte(c.ecx, flags);
		c.edi = civ3::globals::__pioinfo + 4 * c.eax; // the block's slot
		c.eax = c.ebx & 31;
		c.esi = c.eax * 9;
		c.eax = rd32(c, c.edi);
		c.esi <<= 2; // the entry's offset in its block
		wr8(c, devpipe_at, flags & (fdev | fpipe));
		wr8(c, c.eax + c.esi + ioinfo_osfile, flags);

		// A text file opened for reading and writing: a Ctrl-Z at its end
		// goes, so that what is written follows the text.
		bool close = false;
		if (!rd8(c, devpipe_at) && flags & ftext && rd8(c, oflag_at) & o_rdwr) {
			c.eax = civ3::call(c, civ3__lseek_lk, {c.ebx, failed, seek_end}, self + 0x245);
			wr32(c, end_at, c.eax);
			if (c.eax == failed) {
				// An empty file cannot be seeked before its start.
				close = rd32(c, civ3::call(c, civ3___doserrno, {}, self + 0x255)) != error_negative_seek;
			} else {
				// _read_lk reads nothing at a Ctrl-Z in text mode, but the
				// byte is there.
				wr8(c, last_at, 0);
				c.eax = last_at;
				if (!civ3::call(c, civ3__read_lk, {c.ebx, last_at, 1}, self + 0x279) &&
				    rd8(c, last_at) == ctrl_z) {
					close = civ3::call(c, civ3__chsize_lk, {c.ebx, rd32(c, end_at)}, self + 0x28f) == failed;
					civ3::pop_ecx(c);
				}
				if (!close) close = civ3::call(c, civ3__lseek_lk, {c.ebx, 0, seek_set}, self + 0x2a0) == failed;
			}
		}
		if (close) {
			civ3::call(c, civ3__close, {c.ebx}, self + 0x263);
			civ3::pop_ecx(c);
			c.esi = failed;
		} else {
			if (!rd8(c, devpipe_at) && rd8(c, oflag_at) & o_append) {
				c.eax = rd32(c, c.edi);
				wr8(c, c.eax + c.esi + ioinfo_osfile, rd8(c, c.eax + c.esi + ioinfo_osfile) | fappend);
				c.eax += c.esi + ioinfo_osfile;
			}
			c.esi = c.ebx;
		}
	}
	civ3::call(c, civ3__unlock_fhandle, {c.ebx}, self + 0x2c7);
	civ3::pop_ecx(c);
	return epilogue(c, c.esi);
}
