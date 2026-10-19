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
// Like the rest of the runtime's hand-written functions these keep the
// original's frames and registers (civ3::push in
// civ3/include/civ3/override.h): their locals are in guest memory at the
// original's places, among them the buffers they pass to ReadFile and
// WriteFile, and the stdio functions above call them in loops on the same
// stack.

#include "civ3/override.h"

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
// shifts the handle arithmetically.
uint32_t block_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

// The locking functions' test that the handle is below _nhandle (unsigned)
// and open, leaving ecx and eax as the original's does.
bool is_open(rc::Cpu& c, uint32_t fh) {
	if (fh >= rd32(c, civ3::globals::_nhandle)) return false;
	c.ecx = rd32(c, block_slot(fh));
	c.eax = (fh & 31) * 9;
	return rd8(c, c.ecx + c.eax * 4 + ioinfo_osfile) & fopen;
}

// errno through _errno and _doserrno through __doserrno, from a call with the
// return address `at`.
void set_errno(rc::Cpu& c, uint32_t error, uint32_t at) { wr32(c, civ3::call(c, civ3__errno, {}, at), error); }
void set_doserrno(rc::Cpu& c, uint32_t error, uint32_t at) {
	wr32(c, civ3::call(c, civ3___doserrno, {}, at), error);
}

// _close, _lseek, _read and _write: the _lk function under the handle's
// lock, or EBADF without an OS error for a handle that is not open. The
// handle and the `rest` of the arguments, which the original pushes again
// from its own, stay on the stack with the lock's and the unlock's until
// the end.
uint32_t under_lock(rc::Cpu& c, uint32_t self, rc::HostFn lk, std::initializer_list<uint32_t> rest) {
	const uint32_t fh = A(0);
	const uint32_t lk_ret = self + 0x35 + 4 * static_cast<uint32_t>(rest.size()), unlock_ret = lk_ret + 8;
	civ3::push(c, c.esi);
	c.esi = fh;
	if (!is_open(c, fh)) {
		set_errno(c, ebadf, unlock_ret + 0xd);
		set_doserrno(c, 0, unlock_ret + 0x18);
		c.esi = civ3::pop(c);
		return failed;
	}
	civ3::push(c, c.edi);
	civ3::push(c, c.esi);
	civ3::call(c, civ3__lock_fhandle, {}, self + 0x2f);
	for (auto it = rest.end(); it != rest.begin();) civ3::push(c, *--it);
	civ3::push(c, c.esi);
	c.edi = civ3::call(c, lk, {}, lk_ret);
	civ3::push(c, c.esi);
	civ3::call(c, civ3__unlock_fhandle, {}, unlock_ret);
	c.esp += 4 * (3 + static_cast<uint32_t>(rest.size()));
	const uint32_t r = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// The epilogue of the functions with a frame: `pop edi; pop esi; pop ebx;
// leave`.
uint32_t leave(rc::Cpu& c, uint32_t r) {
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
	const uint32_t fh = A(0);
	civ3::push(c, c.esi);
	c.esi = fh;
	civ3::push(c, c.edi);
	const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {fh}, self + 0xc);
	civ3::pop_ecx(c);
	bool close = handle != failed;
	if (close && (fh == 1 || fh == 2)) {
		civ3::push(c, 2);
		c.edi = civ3::call(c, civ3__get_osfhandle, {}, self + 0x23);
		civ3::push(c, 1);
		const uint32_t out = civ3::call(c, civ3__get_osfhandle, {}, self + 0x2c);
		c.ecx = civ3::pop(c);
		c.ecx = civ3::pop(c);
		close = out != c.edi;
	}
	if (close) {
		const uint32_t h = civ3::call(c, civ3__get_osfhandle, {fh}, self + 0x38);
		civ3::pop_ecx(c);
		if (civ3::call_import(c, civ3::imports::CloseHandle, {h}, self + 0x40))
			c.edi = 0;
		else
			c.edi = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x4a);
	} else {
		c.edi = 0;
	}
	civ3::push(c, c.esi);
	civ3::call(c, civ3__free_osfhnd, {}, self + 0x56);
	c.eax = c.esi;
	c.esi &= 31;
	c.eax = static_cast<uint32_t>(static_cast<int32_t>(c.eax) >> 5);
	c.ecx = civ3::pop(c);
	c.eax = rd32(c, civ3::globals::__pioinfo + 4 * c.eax);
	c.ecx = c.esi * 9;
	wr8(c, c.eax + c.ecx * 4 + ioinfo_osfile, 0);
	uint32_t r = 0;
	if (c.edi) {
		// _dosmaperr sees the handle's index in its block in esi.
		civ3::call(c, civ3__dosmaperr, {c.edi}, self + 0x78);
		civ3::pop_ecx(c);
		r = failed;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

CIV3_CDECL(_close) { return under_lock(c, civ3::entries::_close, civ3__close_lk, {}); }

// The new position, or -1 with errno: EBADF without an OS handle (and
// _doserrno unchanged), else from the OS error. SetFilePointer's -1 with no
// error is a position. A seek that works clears FEOFLAG.
CIV3_CDECL(_lseek_lk) {
	constexpr uint32_t self = civ3::entries::_lseek_lk;
	const uint32_t fh = A(0), offset = A(1), origin = A(2);
	civ3::push(c, c.esi);
	c.esi = fh;
	civ3::push(c, c.edi);
	const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {fh}, self + 0xc);
	civ3::pop_ecx(c);
	uint32_t r = failed;
	if (handle == failed) {
		set_errno(c, ebadf, self + 0x17);
	} else {
		c.edi = civ3::call_import(c, civ3::imports::SetFilePointer, {handle, offset, 0, origin}, self + 0x30);
		c.eax = c.edi == failed ? civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x3d) : 0;
		if (c.eax) {
			civ3::call(c, civ3__dosmaperr, {c.eax}, self + 0x4b);
			civ3::pop_ecx(c);
		} else {
			c.ecx = fh;
			c.esi &= 31;
			c.ecx = static_cast<uint32_t>(static_cast<int32_t>(c.ecx) >> 5);
			c.eax = c.esi;
			c.ecx = rd32(c, civ3::globals::__pioinfo + 4 * c.ecx);
			c.eax *= 9;
			const uint32_t osfile = c.ecx + c.eax * 4 + ioinfo_osfile;
			wr8(c, osfile, rd8(c, osfile) & ~feoflag);
			r = c.edi;
		}
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

CIV3_CDECL(_lseek) {
	return under_lock(c, civ3::entries::_lseek, civ3__lseek_lk, {A(1), A(2)});
}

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
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xc;
	// The count's slot holds the position in the buffer once the text is
	// translated, and the total that of the end of what was read.
	const uint32_t fh_at = c.ebp + 8, buf_at = c.ebp + 0xc, cnt_at = c.ebp + 0x10, src_at = cnt_at;
	const uint32_t done_at = c.ebp - 0xc, total_at = c.ebp - 8, end_at = total_at, peek_at = c.ebp - 1;
	wr32(c, total_at, 0);
	civ3::push(c, c.ebx);
	c.ebx = rd32(c, buf_at); // where translated text goes
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edx = c.ebx;
	if (!rd32(c, cnt_at)) return leave(c, 0);

	c.eax = rd32(c, fh_at);
	c.ecx = c.eax;
	c.eax &= 31;
	c.ecx = static_cast<uint32_t>(static_cast<int32_t>(c.ecx) >> 5);
	c.esi = c.eax * 9;
	c.eax = rd32(c, civ3::globals::__pioinfo + 4 * c.ecx);
	c.edi = civ3::globals::__pioinfo + 4 * c.ecx; // the block's slot
	c.esi <<= 2;                                  // the entry's offset in its block
	c.eax += c.esi;
	const uint8_t flags = rd8(c, c.eax + ioinfo_osfile);
	set_low_byte(c.ecx, flags);
	if (flags & feoflag) return leave(c, 0);
	if (flags & (fpipe | fdev)) {
		set_low_byte(c.eax, rd8(c, c.eax + ioinfo_pipech));
		if (static_cast<uint8_t>(c.eax) != lf) {
			wr32(c, cnt_at, rd32(c, cnt_at) - 1);
			wr8(c, c.ebx, static_cast<uint8_t>(c.eax));
			c.eax = rd32(c, c.edi);
			c.edx = c.ebx + 1;
			wr32(c, total_at, 1);
			wr8(c, c.eax + c.esi + ioinfo_pipech, lf);
		}
	}
	c.eax = rd32(c, c.edi);
	if (!civ3::call_import(c, civ3::imports::ReadFile,
	                       {rd32(c, c.eax + c.esi + ioinfo_osfhnd), c.edx, rd32(c, cnt_at), done_at, 0},
	                       self + 0x80)) {
		c.eax = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x8a);
		civ3::push(c, error_access_denied);
		c.esi = civ3::pop(c);
		if (c.eax == c.esi) {
			set_errno(c, ebadf, self + 0x96);
			set_doserrno(c, c.esi, self + 0xa1);
		} else if (c.eax == error_broken_pipe) {
			return leave(c, 0);
		} else {
			civ3::call(c, civ3__dosmaperr, {c.eax}, self + 0xb4);
			civ3::pop_ecx(c);
		}
		return leave(c, failed);
	}

	c.eax = rd32(c, c.edi);
	c.edx = rd32(c, done_at);
	wr32(c, total_at, rd32(c, total_at) + c.edx);
	c.ecx = c.eax + c.esi + ioinfo_osfile;
	uint8_t osfile = rd8(c, c.ecx);
	set_low_byte(c.eax, osfile);
	if (!(osfile & ftext)) return leave(c, rd32(c, total_at));
	osfile = c.edx && rd8(c, c.ebx) == lf ? osfile | fcrlf : osfile & ~fcrlf;
	wr8(c, c.ecx, osfile);
	c.eax = rd32(c, buf_at);
	c.ecx = rd32(c, total_at);
	wr32(c, src_at, c.eax);
	c.ecx += c.eax;
	wr32(c, end_at, c.ecx);

	bool eof = false;
	if (c.eax < c.ecx) {
		do {
			// ecx is the end here.
			const uint32_t src = rd32(c, src_at);
			c.eax = src;
			const uint8_t ch = rd8(c, src);
			set_low_byte(c.eax, ch);
			if (ch == ctrl_z) {
				eof = true;
				break;
			}
			if (ch != cr) {
				wr8(c, c.ebx++, ch);
				wr32(c, src_at, src + 1);
			} else if (--c.ecx, src < c.ecx) {
				c.eax = src + 1;
				if (rd8(c, c.eax) == lf) {
					wr32(c, src_at, src + 2);
					wr8(c, c.ebx++, lf);
				} else {
					wr8(c, c.ebx++, cr);
					wr32(c, src_at, c.eax);
				}
			} else {
				// The CR ends what was read: one more byte says whether LF
				// follows.
				wr32(c, src_at, src + 1);
				c.eax = rd32(c, c.edi);
				const bool read = civ3::call_import(c, civ3::imports::ReadFile,
				                                    {rd32(c, c.eax + c.esi + ioinfo_osfhnd), peek_at, 1, done_at, 0},
				                                    self + 0x150);
				uint8_t out = cr;
				if ((read || !civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x15a)) &&
				    rd32(c, done_at)) {
					const uint8_t peek = rd8(c, peek_at);
					c.eax = rd32(c, c.edi);
					if (rd8(c, c.eax + c.esi + ioinfo_osfile) & (fpipe | fdev)) {
						set_low_byte(c.eax, peek);
						if (peek != lf) {
							wr8(c, c.ebx, cr);
							c.ecx = rd32(c, c.edi);
							++c.ebx;
							wr8(c, c.ecx + c.esi + ioinfo_pipech, peek);
							out = 0;
						} else {
							out = lf;
						}
					} else if (c.ebx == rd32(c, buf_at) && peek == lf) {
						out = lf;
					} else {
						civ3::call(c, civ3__lseek_lk, {rd32(c, fh_at), failed, seek_cur}, self + 0x19c);
						if (peek == lf) out = 0;
					}
				}
				if (out) wr8(c, c.ebx++, out);
			}
			c.ecx = rd32(c, end_at);
		} while (rd32(c, src_at) < c.ecx);
	}
	if (eof) {
		// A file or pipe stays at its end; a device reads on.
		c.eax = rd32(c, c.edi);
		c.esi = c.eax + c.esi + ioinfo_osfile;
		const uint8_t at_ctrl_z = rd8(c, c.esi);
		set_low_byte(c.eax, at_ctrl_z);
		if (!(at_ctrl_z & fdev)) wr8(c, c.esi, at_ctrl_z | feoflag);
	}
	c.ebx -= rd32(c, buf_at);
	wr32(c, total_at, c.ebx);
	return leave(c, rd32(c, total_at));
}

CIV3_CDECL(_read) {
	return under_lock(c, civ3::entries::_read, civ3__read_lk, {A(1), A(2)});
}

// The bytes of the buffer written, not counting the CRs that text mode puts
// before each LF, or -1 with errno: EBADF for ERROR_ACCESS_DENIED, else
// from the OS error. Nothing written without an OS error is ENOSPC, but for
// a device given a Ctrl-Z first, which gives 0. FAPPEND seeks to the end
// first. Text mode writes through a buffer on the stack, in chunks of about
// 0x400 bytes, and stops at the first chunk not written whole.
CIV3_CDECL(_write_lk) {
	constexpr uint32_t self = civ3::entries::_write_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0x414;
	// The handle's slot holds the OS error once the handle has been used.
	const uint32_t fh_at = c.ebp + 8, error_at = fh_at, buf_at = c.ebp + 0xc, cnt_at = c.ebp + 0x10;
	const uint32_t src_at = c.ebp - 4, total_at = c.ebp - 8, done_at = c.ebp - 0xc, lfs_at = c.ebp - 0x10,
	               lfbuf = c.ebp - 0x414;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = 0;
	wr32(c, total_at, 0);
	wr32(c, lfs_at, 0);
	if (!rd32(c, cnt_at)) return leave(c, 0);

	c.eax = static_cast<uint32_t>(static_cast<int32_t>(rd32(c, fh_at)) >> 5);
	c.ebx = civ3::globals::__pioinfo + 4 * c.eax; // the block's slot
	c.eax = rd32(c, fh_at) & 31;
	c.esi = c.eax * 9;
	c.eax = rd32(c, c.ebx);
	c.esi <<= 2; // the entry's offset in its block
	if (rd8(c, c.eax + c.esi + ioinfo_osfile) & fappend) {
		civ3::call(c, civ3__lseek_lk, {rd32(c, fh_at), 0, seek_end}, self + 0x4d);
	}
	c.eax = rd32(c, c.ebx) + c.esi;
	if (rd8(c, c.eax + ioinfo_osfile) & ftext) {
		c.eax = rd32(c, buf_at);
		wr32(c, src_at, c.eax);
		wr32(c, error_at, c.edi);
		// The count is not 0 here, so the original's check of it before the
		// loop always passes.
		do {
			c.eax = lfbuf;
			// The test is after a character's one or two bytes, so the
			// buffer can take 0x401.
			do {
				c.ecx = rd32(c, src_at) - rd32(c, buf_at);
				if (c.ecx >= rd32(c, cnt_at)) break;
				c.ecx = rd32(c, src_at);
				wr32(c, src_at, c.ecx + 1);
				const uint8_t ch = rd8(c, c.ecx);
				set_low_byte(c.ecx, ch);
				if (ch == lf) {
					wr32(c, lfs_at, rd32(c, lfs_at) + 1);
					wr8(c, c.eax++, cr);
				}
				wr8(c, c.eax++, ch);
				c.ecx = c.eax;
				c.edx = lfbuf;
				c.ecx -= c.edx;
			} while (static_cast<int32_t>(c.ecx) < static_cast<int32_t>(lfbuf_size));
			c.edi = c.eax - lfbuf;
			c.eax = rd32(c, c.ebx);
			if (!civ3::call_import(c, civ3::imports::WriteFile,
			                       {rd32(c, c.eax + c.esi + ioinfo_osfhnd), lfbuf, c.edi, done_at, 0}, self + 0xcd)) {
				wr32(c, error_at, civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x11a));
				break;
			}
			c.eax = rd32(c, done_at);
			wr32(c, total_at, rd32(c, total_at) + c.eax);
			if (static_cast<int32_t>(c.eax) < static_cast<int32_t>(c.edi)) break;
			c.eax = rd32(c, src_at) - rd32(c, buf_at);
		} while (c.eax < rd32(c, cnt_at));
		c.edi = 0;
	} else {
		c.ecx = done_at;
		if (civ3::call_import(c, civ3::imports::WriteFile,
		                      {rd32(c, c.eax + ioinfo_osfhnd), rd32(c, buf_at), rd32(c, cnt_at), done_at, c.edi},
		                      self + 0x132)) {
			c.eax = rd32(c, done_at);
			wr32(c, error_at, c.edi);
			wr32(c, total_at, c.eax);
		} else {
			wr32(c, error_at, civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x147));
		}
	}

	c.eax = rd32(c, total_at);
	if (c.eax) return leave(c, c.eax - rd32(c, lfs_at));
	if (rd32(c, error_at)) {
		civ3::push(c, error_access_denied);
		c.esi = civ3::pop(c);
		if (rd32(c, error_at) == c.esi) {
			set_errno(c, ebadf, self + 0x105);
			set_doserrno(c, c.esi, self + 0x110);
		} else {
			civ3::call(c, civ3__dosmaperr, {rd32(c, error_at)}, self + 0x154);
			civ3::pop_ecx(c);
		}
		return leave(c, failed);
	}
	c.eax = rd32(c, c.ebx);
	if (rd8(c, c.eax + c.esi + ioinfo_osfile) & fdev) {
		c.eax = rd32(c, buf_at);
		if (rd8(c, c.eax) == ctrl_z) return leave(c, 0);
	}
	set_errno(c, enospc, self + 0x174);
	set_doserrno(c, c.edi, self + 0x17f);
	return leave(c, failed);
}

CIV3_CDECL(_write) {
	return under_lock(c, civ3::entries::_write, civ3__write_lk, {A(1), A(2)});
}

// The mode before, O_TEXT or O_BINARY, or -1 with errno EINVAL for another
// mode (which _chsize_lk, its one caller, never passes). The handle is not
// checked.
CIV3_CDECL(_setmode_lk) {
	const uint32_t fh = A(0), mode = A(1);
	c.eax = fh;
	civ3::push(c, c.esi);
	c.ecx = c.eax;
	c.eax &= 31;
	c.ecx = static_cast<uint32_t>(static_cast<int32_t>(c.ecx) >> 5);
	c.eax *= 9;
	c.esi = o_binary;
	c.ecx = rd32(c, civ3::globals::__pioinfo + 4 * c.ecx);
	c.edx = c.ecx + c.eax * 4 + ioinfo_osfile;
	uint8_t flags = rd8(c, c.edx);
	set_low_byte(c.ecx, flags);
	set_low_byte(c.eax, flags);
	c.eax &= ftext;
	if (mode == o_binary) {
		flags &= ~ftext;
	} else if (mode == o_text) {
		flags |= ftext;
	} else {
		set_errno(c, einval, civ3::entries::_setmode_lk + 0x56);
		c.esi = civ3::pop(c);
		return failed;
	}
	set_low_byte(c.ecx, flags);
	wr8(c, c.edx, flags);
	// neg; sbb; and ax, 0C000h; add eax, 8000h.
	c.eax = c.eax ? 0xFFFFFFFFu : 0;
	c.eax = (c.eax & 0xFFFF0000u) | (c.eax & 0xC000u);
	c.eax += o_binary;
	c.esi = civ3::pop(c);
	return c.eax;
}

// 0, or -1: the file grows by zeros written in binary mode (EACCES for
// ERROR_ACCESS_DENIED, else what _write_lk set) or shrinks with
// SetEndOfFile (EACCES and the OS error). -1 also when it cannot be seeked,
// with what _lseek_lk set. The position is restored after a change.
CIV3_CDECL(_chsize_lk) {
	constexpr uint32_t self = civ3::entries::_chsize_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	// The size's slot holds the mode before, while the file grows.
	const uint32_t fh_at = c.ebp + 8, size_at = c.ebp + 0xc, mode_at = size_at;
	const uint32_t pos_at = c.ebp - 4, blanks = c.ebp - 0x1004;
	// _chkstk probes the stack page by page and returns with esp below the
	// locals.
	c.eax = 0x1004;
	civ3::push(c, self + 0xd);
	civ3__chkstk(c);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = 0;
	const uint32_t fh = rd32(c, fh_at);
	c.eax = civ3::call(c, civ3__lseek_lk, {fh, c.esi, seek_cur}, self + 0x1c);
	c.ebx = failed;
	wr32(c, pos_at, c.eax);
	uint32_t r = c.ebx;
	if (c.eax != c.ebx && (c.eax = civ3::call(c, civ3__lseek_lk, {fh, c.esi, seek_end}, self + 0x38)) != c.ebx) {
		civ3::push(c, c.edi);
		c.edi = rd32(c, size_at) - c.eax; // the bytes to add
		if (static_cast<int32_t>(c.edi) > 0) {
			c.ebx = blanks_size;
			c.eax = blanks;
			// memset's arguments stay on the stack with _setmode_lk's.
			civ3::push(c, c.ebx);
			civ3::push(c, c.esi);
			civ3::push(c, c.eax);
			civ3::call(c, civ3_memset, {}, self + 0x60);
			civ3::push(c, o_binary);
			civ3::push(c, fh);
			civ3::call(c, civ3__setmode_lk, {}, self + 0x6d);
			c.esp += 0x14;
			wr32(c, mode_at, c.eax);
			do {
				c.eax = static_cast<int32_t>(c.edi) < static_cast<int32_t>(c.ebx) ? c.edi : c.ebx;
				c.eax = civ3::call(c, civ3__write_lk, {fh, blanks, c.eax}, self + 0x8b);
				if (c.eax == failed) {
					if (rd32(c, civ3::call(c, civ3___doserrno, {}, self + 0xa0)) == error_access_denied)
						set_errno(c, eacces, self + 0xaa);
					c.esi = failed;
					break;
				}
				c.edi -= c.eax;
			} while (static_cast<int32_t>(c.edi) > 0);
			civ3::call(c, civ3__setmode_lk, {fh, rd32(c, mode_at)}, self + 0xbe);
			civ3::pop_ecx(c);
		} else if (static_cast<int32_t>(c.edi) < 0) {
			// _lseek_lk's arguments stay on the stack with _get_osfhandle's.
			civ3::push(c, seek_set);
			civ3::push(c, rd32(c, size_at));
			civ3::push(c, fh);
			civ3::call(c, civ3__lseek_lk, {}, self + 0xd1);
			civ3::push(c, fh);
			c.eax = civ3::call(c, civ3__get_osfhandle, {}, self + 0xd9);
			c.esp += 0x10;
			c.esi = civ3::call_import(c, civ3::imports::SetEndOfFile, {c.eax}, self + 0xe3) ? 0 : failed;
			if (c.esi == c.ebx) {
				set_errno(c, eacces, self + 0xf5);
				c.edi = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x101);
				set_doserrno(c, c.edi, self + 0x108);
			}
		}
		civ3::call(c, civ3__lseek_lk, {fh, rd32(c, pos_at), seek_set}, self + 0x117);
		r = c.esi;
		c.edi = civ3::pop(c);
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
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
		set_errno(c, einval, self + 0x109);
		set_doserrno(c, c.ebx, self + 0x114);
		return leave(c, failed);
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
		set_errno(c, emfile, self + 0x18b);
		set_doserrno(c, 0, self + 0x196);
		return leave(c, c.edi);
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
	return leave(c, c.esi);
}
