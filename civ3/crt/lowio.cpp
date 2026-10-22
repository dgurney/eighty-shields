// The C runtime's low-level I/O on handles (MSVC 6, multithreaded): open,
// close, seek, read and write over the ioinfo table.
//
// The table (__pioinfo, blocks of 32 entries) stays in guest memory, where
// the stdio layer above and the state hashes see it, and the files are the
// HLE's, reached through the import table as the original reaches them.
// _close, _lseek, _read and _write take the handle's lock around their _lk
// functions; _sopen hands back a handle that _alloc_osfhnd locked.
//
// The buffers they pass to ReadFile, WriteFile and CreateFileA are at the
// original's places, and the calls below them.

#include "civ3/override.h"

#include <algorithm>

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
CIV3_RECOMPILED(_chsize_lk);

namespace {

// The ioinfo entries, 0x24 bytes in blocks of 32: the OS handle, the osfile
// flags and the character a pipe or device read ahead (pipech, LF for none).
constexpr uint32_t ioinfo_osfhnd = 0, ioinfo_osfile = 4, ioinfo_pipech = 5;
// osfile: FOPEN, FEOFLAG (Ctrl-Z read), FCRLF (the last read ended in LF),
// FPIPE, FNOINHERIT, FAPPEND, FDEV and FTEXT.
constexpr uint8_t f_open = 0x01, feoflag = 0x02, fcrlf = 0x04, fpipe = 0x08, fnoinherit = 0x10, fappend = 0x20,
                  fdev = 0x40, ftext = 0x80;

// _open's flags.
constexpr uint32_t o_accmode = 3, o_rdonly = 0, o_wronly = 1, o_rdwr = 2, o_append = 8, o_random = 0x10,
                   o_sequential = 0x20, o_temporary = 0x40, o_noinherit = 0x80, o_creat = 0x100, o_trunc = 0x200,
                   o_excl = 0x400, o_short_lived = 0x1000, o_text = 0x4000, o_binary = 0x8000;
// The share flags _SH_DENYRW, _SH_DENYWR, _SH_DENYRD and _SH_DENYNO, and
// _S_IWRITE of the permission mode.
constexpr uint32_t sh_denyrw = 0x10, sh_denywr = 0x20, sh_denyrd = 0x30, sh_denyno = 0x40, s_iwrite = 0x80;

// errno values and Win32 errors.
constexpr uint32_t ebadf = 9, einval = 0x16, emfile = 0x18, enospc = 0x1c;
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

// _write_lk's buffer of translated text.
constexpr uint32_t lfbuf_size = 0x400;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }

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
	return fh < rd32(c, civ3::globals::_nhandle) && Entry(c, fh).osfile() & f_open;
}

// errno through _errno and _doserrno through __doserrno, called from `depth`
// below the caller's entry.
void set_errno(rc::Cpu& c, uint32_t depth, uint32_t error) { wr32(c, civ3::call_at(c, depth, civ3__errno), error); }
void set_doserrno(rc::Cpu& c, uint32_t depth, uint32_t error) {
	wr32(c, civ3::call_at(c, depth, civ3___doserrno), error);
}

// _close, _lseek, _read and _write: the _lk function under the handle's
// lock, or EBADF without an OS error for a handle that is not open. The
// original pushes the _lk function's arguments again from its own (`args`,
// the handle first).
uint32_t under_lock(rc::Cpu& c, rc::HostFn lk, std::initializer_list<uint32_t> args) {
	const uint32_t fh = A(0);
	if (!is_open(c, fh)) {
		set_errno(c, 0, ebadf);
		set_doserrno(c, 0, 0);
		return failed;
	}
	civ3::call(c, civ3__lock_fhandle, {fh});
	const uint32_t r = civ3::call(c, lk, args);
	civ3::call(c, civ3__unlock_fhandle, {fh});
	return r;
}

} // namespace

// 0, or -1 with errno from the OS error. Closing stdout or stderr while the
// other one has the same OS handle leaves the OS handle open; either way the
// entry is freed. Without an OS handle it succeeds too.
CIV3_CDECL(_close_lk) {
	const uint32_t fh = A(0);
	bool close = civ3::call(c, civ3__get_osfhandle, {fh}) != failed;
	if (close && (fh == 1 || fh == 2)) {
		const uint32_t stderr_handle = civ3::call(c, civ3__get_osfhandle, {2});
		close = civ3::call(c, civ3__get_osfhandle, {1}) != stderr_handle;
	}
	uint32_t error = 0;
	if (close) {
		const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {fh});
		if (!civ3::call_import(c, civ3::imports::CloseHandle, {handle}))
			error = civ3::call_import(c, civ3::imports::GetLastError);
	}
	civ3::call(c, civ3__free_osfhnd, {fh});
	wr8(c, Entry(c, fh).at(ioinfo_osfile), 0);
	if (!error) return 0;
	civ3::call(c, civ3__dosmaperr, {error});
	return failed;
}

CIV3_CDECL(_close) { return under_lock(c, civ3__close_lk, {A(0)}); }

// The new position, or -1 with errno: EBADF without an OS handle (and
// _doserrno unchanged), else from the OS error. SetFilePointer's -1 with no
// error is a position. A seek that works clears FEOFLAG.
CIV3_CDECL(_lseek_lk) {
	const uint32_t fh = A(0), offset = A(1), origin = A(2);
	const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {fh});
	if (handle == failed) {
		set_errno(c, 0, ebadf);
		return failed;
	}
	const uint32_t pos =
	    civ3::call_import(c, civ3::imports::SetFilePointer, {handle, offset, 0, origin});
	const uint32_t error = pos == failed ? civ3::call_import(c, civ3::imports::GetLastError) : 0;
	if (error) {
		civ3::call(c, civ3__dosmaperr, {error});
		return failed;
	}
	const uint32_t osfile = Entry(c, fh).at(ioinfo_osfile);
	wr8(c, osfile, rd8(c, osfile) & ~feoflag);
	return pos;
}

CIV3_CDECL(_lseek) { return under_lock(c, civ3__lseek_lk, {A(0), A(1), A(2)}); }

// The bytes read into the buffer, 0 at the end of the file, after a Ctrl-Z
// (FEOFLAG) and for a broken pipe, or -1 with errno: EBADF for
// ERROR_ACCESS_DENIED (a handle not open for reading), else from the OS
// error. A pipe or device first gives the character it read ahead. Text
// mode turns CR LF into LF in place and stops at a Ctrl-Z, which it leaves
// unread but for devices; a CR at the end of what was read reads one more
// byte to see whether LF follows, which a file seeks back over and a pipe
// or device keeps as its read-ahead.
CIV3_CDECL(_read_lk) {
	// The bytes ReadFile read, and the byte after a CR at the end, in the
	// original's frame.
	constexpr uint32_t depth = 0x10;
	const uint32_t done_at = c.esp - depth, peek_at = c.esp - 5;
	// The count's slot, which the original counts down for a read-ahead
	// character and then uses for the position in the buffer.
	const uint32_t count_at = c.esp + 12;
	const uint32_t fh = A(0), buf = A(1);
	uint32_t count = A(2);
	if (!count) return 0;
	const Entry entry(c, fh);
	const uint8_t flags = entry.osfile();
	if (flags & feoflag) return 0;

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
	if (!civ3::import_at(c, depth, civ3::imports::ReadFile, {entry.handle(), to, count, done_at, 0})) {
		const uint32_t error = civ3::import_at(c, depth, civ3::imports::GetLastError);
		if (error == error_access_denied) {
			set_errno(c, depth, ebadf);
			set_doserrno(c, depth, error_access_denied);
		} else if (error == error_broken_pipe) {
			return 0;
		} else {
			civ3::call_at(c, depth, civ3__dosmaperr, {error});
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
			const bool read = civ3::import_at(c, depth, civ3::imports::ReadFile, {entry.handle(), peek_at, 1, done_at, 0});
			if ((!read && civ3::import_at(c, depth, civ3::imports::GetLastError)) || !rd32(c, done_at)) {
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
				civ3::call_at(c, depth, civ3__lseek_lk, {fh, failed, seek_cur});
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

CIV3_CDECL(_read) { return under_lock(c, civ3__read_lk, {A(0), A(1), A(2)}); }

// The bytes of the buffer written, not counting the CRs that text mode puts
// before each LF, or -1 with errno: EBADF for ERROR_ACCESS_DENIED, else
// from the OS error. Nothing written without an OS error is ENOSPC, but for
// a device given a Ctrl-Z first, which gives 0. FAPPEND seeks to the end
// first. Text mode writes through a buffer on the stack, in chunks of about
// 0x400 bytes, and stops at the first chunk not written whole.
CIV3_CDECL(_write_lk) {
	// The bytes WriteFile wrote, and the buffer text is translated into, in
	// the original's frame.
	constexpr uint32_t depth = 0x418;
	const uint32_t done_at = c.esp - 0x10, lfbuf = c.esp - depth;
	// The handle's slot, which holds the OS error once the handle has been
	// used.
	const uint32_t error_at = c.esp + 4;
	const uint32_t fh = A(0), buf = A(1), count = A(2);
	if (!count) return 0;
	const Entry entry(c, fh);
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
			if (!civ3::import_at(c, depth, civ3::imports::WriteFile, {entry.handle(), lfbuf, chunk, done_at, 0})) {
				error = civ3::import_at(c, depth, civ3::imports::GetLastError);
				wr32(c, error_at, error);
				break;
			}
			const uint32_t done = rd32(c, done_at);
			total += done;
			if (static_cast<int32_t>(done) < static_cast<int32_t>(chunk)) break;
		} while (src - buf < count);
	} else {
		if (civ3::import_at(c, depth, civ3::imports::WriteFile, {entry.handle(), buf, count, done_at, 0}))
			total = rd32(c, done_at);
		else
			error = civ3::import_at(c, depth, civ3::imports::GetLastError);
		wr32(c, error_at, error);
	}

	if (total) return total - lfs;
	if (error) {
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

CIV3_CDECL(_write) { return under_lock(c, civ3__write_lk, {A(0), A(1), A(2)}); }

// A new handle for the file, or -1 with errno: EINVAL for an access mode of
// 3 or another share flag (no OS error), EMFILE with no handle left, else
// from the OS error of CreateFileA, or of CloseHandle where GetFileType does
// not know the file. Without O_BINARY or O_TEXT the mode is _fmode's. A text
// file opened for reading and writing whose last byte is Ctrl-Z loses it,
// and on any error there the handle is closed. The path's slot gets its top
// byte overwritten with the handle's FDEV and FPIPE bits once the file is
// open (the original keeps a flag there), and the share flag's the byte
// read from the end of the file.
CIV3_CDECL(_sopen) {
	// The SECURITY_ATTRIBUTES {nLength, lpSecurityDescriptor,
	// bInheritHandle} that CreateFileA is given, in the original's frame.
	constexpr uint32_t depth = 0x20;
	const uint32_t sa = c.esp - depth;
	const uint32_t path = A(0), oflag = A(1), shflag = A(2), pmode = A(3);
	const uint32_t devpipe_at = c.esp + 4 + 3, oflag_at = c.esp + 8, last_at = c.esp + 0xc + 3;
	uint8_t flags = 0;
	wr32(c, sa, 0xc);
	wr32(c, sa + 4, 0);
	if (oflag & o_noinherit) {
		wr32(c, sa + 8, 0);
		flags = fnoinherit;
	} else {
		wr32(c, sa + 8, 1);
	}
	if (!(oflag & o_binary) && (oflag & o_text || rd32(c, civ3::globals::_fmode) != o_binary)) flags |= ftext;

	const auto invalid = [&] {
		set_errno(c, depth, einval);
		set_doserrno(c, depth, 0);
		return failed;
	};
	uint32_t access;
	switch (oflag & o_accmode) {
	case o_rdonly: access = generic_read; break;
	case o_wronly: access = generic_write; break;
	case o_rdwr: access = generic_read | generic_write; break;
	default: return invalid();
	}
	uint32_t share;
	switch (shflag) {
	case sh_denyrw: share = 0; break;
	case sh_denywr: share = file_share_read; break;
	case sh_denyrd: share = file_share_write; break;
	case sh_denyno: share = file_share_read | file_share_write; break;
	default: return invalid();
	}
	// Every combination has a disposition, so the original's EINVAL here
	// cannot happen: O_EXCL without O_CREAT is ignored.
	uint32_t create;
	switch (oflag & (o_creat | o_trunc | o_excl)) {
	case 0:
	case o_excl: create = open_existing; break;
	case o_creat: create = open_always; break;
	case o_trunc:
	case o_trunc | o_excl: create = truncate_existing; break;
	case o_creat | o_trunc: create = create_always; break;
	default: create = create_new; break; // O_CREAT | O_EXCL, with or without O_TRUNC
	}

	uint32_t attributes = file_attribute_normal;
	if (oflag & o_creat && !(~rd32(c, civ3::globals::_umaskval) & pmode & s_iwrite))
		attributes = file_attribute_readonly;
	if (oflag & o_temporary) {
		attributes |= file_flag_delete_on_close;
		access |= uint32_t{delete_access_byte} << 16;
	}
	if (oflag & o_short_lived) attributes |= file_attribute_temporary;
	if (oflag & o_sequential)
		attributes |= file_flag_sequential_scan;
	else if (oflag & o_random)
		attributes |= file_flag_random_access;

	// The new handle comes locked.
	const uint32_t fh = civ3::call_at(c, depth, civ3__alloc_osfhnd);
	if (fh == failed) {
		set_errno(c, depth, emfile);
		set_doserrno(c, depth, 0);
		return failed;
	}

	const uint32_t handle =
		civ3::import_at(c, depth, civ3::imports::CreateFileA, {path, access, share, sa, create, attributes, 0});
	bool opened = handle != failed;
	uint32_t type = 0;
	if (opened) {
		type = civ3::import_at(c, depth, civ3::imports::GetFileType, {handle});
		if (!type) {
			civ3::import_at(c, depth, civ3::imports::CloseHandle, {handle});
			opened = false;
		}
	}
	uint32_t r = failed;
	if (!opened) {
		civ3::call_at(c, depth, civ3__dosmaperr, {civ3::import_at(c, depth, civ3::imports::GetLastError)});
	} else {
		if (type == file_type_char)
			flags |= fdev;
		else if (type == file_type_pipe)
			flags |= fpipe;
		civ3::call_at(c, depth, civ3__set_osfhnd, {fh, handle});
		flags |= f_open;
		const uint32_t slot = block_slot(fh), offset = entry_offset(fh);
		wr8(c, devpipe_at, flags & (fdev | fpipe));
		wr8(c, rd32(c, slot) + offset + ioinfo_osfile, flags);

		// A text file opened for reading and writing: a Ctrl-Z at its end
		// goes, so that what is written follows the text.
		bool close = false;
		if (!rd8(c, devpipe_at) && flags & ftext && rd8(c, oflag_at) & o_rdwr) {
			const uint32_t end = civ3::call_at(c, depth, civ3__lseek_lk, {fh, failed, seek_end});
			if (end == failed) {
				// An empty file cannot be seeked before its start.
				close = rd32(c, civ3::call_at(c, depth, civ3___doserrno)) != error_negative_seek;
			} else {
				// _read_lk reads nothing at a Ctrl-Z in text mode, but the
				// byte is there.
				wr8(c, last_at, 0);
				if (!civ3::call_at(c, depth, civ3__read_lk, {fh, last_at, 1}) && rd8(c, last_at) == ctrl_z)
					close = civ3::call_at(c, depth, civ3__chsize_lk, {fh, end}) == failed;
				if (!close) close = civ3::call_at(c, depth, civ3__lseek_lk, {fh, 0, seek_set}) == failed;
			}
		}
		if (close) {
			civ3::call_at(c, depth, civ3__close, {fh});
		} else {
			if (!rd8(c, devpipe_at) && rd8(c, oflag_at) & o_append) {
				const uint32_t at = rd32(c, slot) + offset + ioinfo_osfile;
				wr8(c, at, rd8(c, at) | fappend);
			}
			r = fh;
		}
	}
	civ3::call_at(c, depth, civ3__unlock_fhandle, {fh});
	return r;
}
