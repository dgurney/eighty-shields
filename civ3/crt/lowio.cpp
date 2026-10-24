// The C runtime's low-level I/O on handles (MSVC 6, multithreaded): open,
// close, seek, read and write over the ioinfo table.
//
// The table (__pioinfo, blocks of 32 entries) stays in guest memory, where
// the stdio layer above and the state hashes see it, and its entries hold
// the platform's files (platform/file.h): every file is a disk file, never a
// character device or a pipe. Errors are Windows' for the platform's
// (platform::file::windows_error), which errno and _doserrno get through
// the runtime's table (_dosmaperr) as the original's do. _close, _lseek,
// _read and _write take the handle's lock around their _lk functions;
// _sopen hands back a handle that _alloc_osfhnd locked.

#include "civ3/crt/lowio.h"
#include "civ3/override.h"
#include "platform/file.h"

#include <algorithm>
#include <array>

namespace file = platform::file;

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

namespace {

// The ioinfo entries, 0x24 bytes in blocks of 32: the OS handle, the osfile
// flags and the character a pipe or device read ahead (pipech, LF for none).
constexpr uint32_t ioinfo_osfhnd = 0, ioinfo_osfile = 4, ioinfo_pipech = 5;
// osfile: FOPEN, FEOFLAG (Ctrl-Z read), FCRLF (the last read ended in LF),
// FPIPE, FNOINHERIT, FAPPEND, FDEV and FTEXT.
constexpr uint8_t f_open = 0x01, feoflag = 0x02, fcrlf = 0x04, fpipe = 0x08, fnoinherit = 0x10, fappend = 0x20,
                  fdev = 0x40, ftext = 0x80;

// _open's flags.
constexpr uint32_t o_accmode = 3, o_rdonly = 0, o_wronly = 1, o_rdwr = 2, o_append = 8, o_creat = 0x100,
                   o_trunc = 0x200, o_excl = 0x400, o_text = 0x4000, o_binary = 0x8000, o_noinherit = 0x80;
// The share flags _SH_DENYRW, _SH_DENYWR, _SH_DENYRD and _SH_DENYNO.
constexpr uint32_t sh_denyrw = 0x10, sh_denywr = 0x20, sh_denyrd = 0x30, sh_denyno = 0x40;

// errno values and Win32 errors.
constexpr uint32_t ebadf = 9, eacces = 0xd, einval = 0x16, emfile = 0x18, enospc = 0x1c;
constexpr uint32_t error_access_denied = 5, error_negative_seek = 0x83;
constexpr uint32_t seek_set = 0, seek_cur = 1, seek_end = 2;

constexpr uint8_t lf = '\n', cr = '\r', ctrl_z = 0x1a;
constexpr uint32_t failed = 0xFFFFFFFFu;

// _write_lk's chunks of translated text: the test is after a character's one
// or two bytes, so a chunk can take 0x401. _chsize_lk's block of zeros.
constexpr uint32_t lfbuf_size = 0x400, internal_bufsiz = 0x1000;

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

void set_errno(rc::Cpu& c, uint32_t error) { wr32(c, civ3::call(c, civ3__errno), error); }
void set_doserrno(rc::Cpu& c, uint32_t error) { wr32(c, civ3::call(c, civ3___doserrno), error); }

// A read's or a write's failure: EBADF for ERROR_ACCESS_DENIED (a handle not
// open for it), else errno from the table.
void io_error(rc::Cpu& c, uint32_t error) {
	if (error == error_access_denied) {
		set_errno(c, ebadf);
		set_doserrno(c, error_access_denied);
	} else {
		civ3::call(c, civ3__dosmaperr, {error});
	}
}

// _close, _lseek, _read and _write: the _lk function under the handle's
// lock, or EBADF without an OS error for a handle that is not open. The
// original pushes the _lk function's arguments again from its own (`args`,
// the handle first).
uint32_t under_lock(rc::Cpu& c, rc::HostFn lk, std::initializer_list<uint32_t> args) {
	const uint32_t fh = A(0);
	if (!is_open(c, fh)) {
		set_errno(c, ebadf);
		set_doserrno(c, 0);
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
int32_t civ3::crt::_close_lk(rc::Cpu& c, int32_t fh) {
	const uint32_t h = static_cast<uint32_t>(fh);
	bool close = civ3::call(c, civ3__get_osfhandle, {h}) != failed;
	if (close && (fh == 1 || fh == 2)) {
		const uint32_t stderr_handle = civ3::call(c, civ3__get_osfhandle, {2});
		close = civ3::call(c, civ3__get_osfhandle, {1}) != stderr_handle;
	}
	uint32_t error = 0;
	if (close) error = file::windows_error(file::close(c, civ3::call(c, civ3__get_osfhandle, {h})));
	civ3::call(c, civ3__free_osfhnd, {h});
	wr8(c, Entry(c, h).at(ioinfo_osfile), 0);
	if (!error) return 0;
	civ3::call(c, civ3__dosmaperr, {error});
	return -1;
}

CIV3_CDECL(_close) { return under_lock(c, civ3__close_lk, {A(0)}); }

// The new position, or -1 with errno: EBADF without an OS handle (and
// _doserrno unchanged), else from the OS error. A position of 4 GiB less one
// is -1 too, as SetFilePointer's -1 without an error is a position. A seek
// that works clears FEOFLAG.
int32_t civ3::crt::_lseek_lk(rc::Cpu& c, int32_t fh, int32_t offset, int32_t origin) {
	const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {static_cast<uint32_t>(fh)});
	if (handle == failed) {
		set_errno(c, ebadf);
		return -1;
	}
	const file::Position p = file::seek(c, handle, offset, static_cast<file::Origin>(origin));
	if (p.error != file::Error::none) {
		civ3::call(c, civ3__dosmaperr, {file::windows_error(p.error)});
		return -1;
	}
	const uint32_t osfile = Entry(c, fh).at(ioinfo_osfile);
	wr8(c, osfile, rd8(c, osfile) & ~feoflag);
	return static_cast<int32_t>(p.offset);
}

CIV3_CDECL(_lseek) { return under_lock(c, civ3__lseek_lk, {A(0), A(1), A(2)}); }

// The bytes read into the buffer, 0 at the end of the file and after a
// Ctrl-Z (FEOFLAG), or -1 with errno: EBADF for ERROR_ACCESS_DENIED (a handle
// not open for reading), else from the OS error. A pipe or device first gives
// the character it read ahead. Text mode turns CR LF into LF in place and
// stops at a Ctrl-Z, which it leaves unread but for devices; a CR at the end
// of what was read reads one more byte to see whether LF follows, which a
// file seeks back over and a pipe or device keeps as its read-ahead. The
// original counts the count's slot down for a read-ahead character and then
// uses it for the position in the buffer, where it stays.
int32_t civ3::crt::_read_lk(rc::Cpu& c, int32_t fh, gaddr<void> buffer, uint32_t count) {
	const uint32_t count_at = c.esp + 12, buf = buffer.addr;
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
	const file::Transfer t = file::read(c, entry.handle(), to, count);
	if (t.error != file::Error::none) {
		io_error(c, file::windows_error(t.error));
		return -1;
	}

	total += t.bytes;
	const uint32_t osfile_at = entry.at(ioinfo_osfile);
	const uint8_t osfile = rd8(c, osfile_at);
	if (!(osfile & ftext)) return static_cast<int32_t>(total);
	wr8(c, osfile_at, t.bytes && rd8(c, buf) == lf ? osfile | fcrlf : osfile & ~fcrlf);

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
			uint8_t peek;
			if (!file::read(c, entry.handle(), &peek, 1).bytes) {
				wr8(c, out++, cr);
				continue;
			}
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
				civ3::direct<civ3::crt::_lseek_lk>(c, fh, -1, static_cast<int32_t>(seek_cur));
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
	return static_cast<int32_t>(out - buf);
}

CIV3_CDECL(_read) { return under_lock(c, civ3__read_lk, {A(0), A(1), A(2)}); }

// The bytes of the buffer written, not counting the CRs that text mode puts
// before each LF, or -1 with errno: EBADF for ERROR_ACCESS_DENIED, else from
// the OS error. Nothing written without an OS error is ENOSPC, but for a
// device given a Ctrl-Z first, which gives 0. FAPPEND seeks to the end first.
// Text mode writes in chunks of about 0x400 translated bytes, and stops at
// the first chunk not written whole; the bytes of a chunk whose write fails
// do not count. The original keeps the OS error in the handle's slot once
// the handle has been used.
int32_t civ3::crt::_write_lk(rc::Cpu& c, int32_t fh, gaddr<const void> buffer, uint32_t count) {
	const uint32_t error_at = c.esp + 4, buf = buffer.addr;
	if (!count) return 0;
	const Entry entry(c, fh);
	if (entry.osfile() & fappend) civ3::direct<civ3::crt::_lseek_lk>(c, fh, 0, static_cast<int32_t>(seek_end));

	uint32_t total = 0, lfs = 0, error = 0;
	if (entry.osfile() & ftext) {
		wr32(c, error_at, 0);
		uint32_t src = buf;
		do {
			std::array<uint8_t, lfbuf_size + 1> lfbuf;
			uint32_t chunk = 0;
			while (src - buf < count) {
				const uint8_t ch = rd8(c, src++);
				if (ch == lf) {
					++lfs;
					lfbuf[chunk++] = cr;
				}
				lfbuf[chunk++] = ch;
				if (chunk >= lfbuf_size) break;
			}
			const file::Transfer t = file::write(c, entry.handle(), lfbuf.data(), chunk);
			if (t.error != file::Error::none) {
				error = file::windows_error(t.error);
				wr32(c, error_at, error);
				break;
			}
			total += t.bytes;
			if (t.bytes < chunk) break;
		} while (src - buf < count);
	} else {
		const file::Transfer t = file::write(c, entry.handle(), buf, count);
		if (t.error == file::Error::none) total = t.bytes;
		else error = file::windows_error(t.error);
		wr32(c, error_at, error);
	}

	if (total) return static_cast<int32_t>(total - lfs);
	if (error) {
		io_error(c, error);
		return -1;
	}
	if ((entry.osfile() & fdev) && rd8(c, buf) == ctrl_z) return 0;
	set_errno(c, enospc);
	set_doserrno(c, 0);
	return -1;
}

CIV3_CDECL(_write) { return under_lock(c, civ3__write_lk, {A(0), A(1), A(2)}); }

// A new handle for the file, or -1 with errno: EINVAL for an access mode of
// 3 or another share flag (no OS error), EMFILE with no handle left, else
// from the OS error of the open. Without O_BINARY or O_TEXT the mode is
// _fmode's. A text file opened for reading and writing whose last byte is
// Ctrl-Z loses it, and on any error there the handle is closed. The path's
// slot gets its top byte overwritten with the handle's FDEV and FPIPE bits,
// none on the platform, once the file is open (the original keeps a flag
// there), and the share flag's the byte read from the end of the file.
//
// The platform's files have no share modes or attributes: what the
// permission mode, O_TEMPORARY, O_SHORT_LIVED, O_SEQUENTIAL and O_RANDOM
// ask of Windows is left out. The game opens its files through fopen, which
// asks none of them (docs/re/crt.md, "Files and streams").
int32_t civ3::crt::_sopen(rc::Cpu& c, gaddr<const char> path, int32_t oflag_, int32_t shflag, int32_t) {
	const uint32_t oflag = static_cast<uint32_t>(oflag_);
	const uint32_t devpipe_at = c.esp + 4 + 3, last_at = c.esp + 0xc + 3;
	uint8_t flags = oflag & o_noinherit ? fnoinherit : 0;
	if (!(oflag & o_binary) && (oflag & o_text || rd32(c, civ3::globals::_fmode) != o_binary)) flags |= ftext;

	const auto invalid = [&] {
		set_errno(c, einval);
		set_doserrno(c, 0);
		return -1;
	};
	uint8_t access;
	switch (oflag & o_accmode) {
	case o_rdonly: access = file::reading; break;
	case o_wronly: access = file::writing; break;
	case o_rdwr: access = file::reading | file::writing; break;
	default: return invalid();
	}
	switch (static_cast<uint32_t>(shflag)) {
	case sh_denyrw:
	case sh_denywr:
	case sh_denyrd:
	case sh_denyno: break;
	default: return invalid();
	}
	// Every combination has a disposition, so the original's EINVAL here
	// cannot happen: O_EXCL without O_CREAT is ignored.
	file::Disposition create;
	switch (oflag & (o_creat | o_trunc | o_excl)) {
	case 0:
	case o_excl: create = file::Disposition::open_existing; break;
	case o_creat: create = file::Disposition::open_always; break;
	case o_trunc:
	case o_trunc | o_excl: create = file::Disposition::truncate_existing; break;
	case o_creat | o_trunc: create = file::Disposition::create_always; break;
	default: create = file::Disposition::create_new; break; // O_CREAT | O_EXCL, with or without O_TRUNC
	}

	// The new handle comes locked.
	const uint32_t fh = civ3::call(c, civ3__alloc_osfhnd);
	if (fh == failed) {
		set_errno(c, emfile);
		set_doserrno(c, 0);
		return -1;
	}

	const file::Opened f = file::open(c, path.addr, access, create);
	int32_t r = -1;
	if (f.error != file::Error::none) {
		civ3::call(c, civ3__dosmaperr, {file::windows_error(f.error)});
	} else {
		civ3::call(c, civ3__set_osfhnd, {fh, f.handle});
		flags |= f_open;
		const uint32_t slot = block_slot(fh), offset = entry_offset(fh);
		wr8(c, devpipe_at, 0);
		wr8(c, rd32(c, slot) + offset + ioinfo_osfile, flags);

		// A text file opened for reading and writing: a Ctrl-Z at its end
		// goes, so that what is written follows the text.
		bool close = false;
		if (flags & ftext && oflag & o_rdwr) {
			const int32_t end = civ3::direct<civ3::crt::_lseek_lk>(c, fh, -1, static_cast<int32_t>(seek_end));
			if (end == -1) {
				// An empty file cannot be seeked before its start.
				close = rd32(c, civ3::call(c, civ3___doserrno)) != error_negative_seek;
			} else {
				// _read_lk reads nothing at a Ctrl-Z in text mode, but the
				// byte is there.
				wr8(c, last_at, 0);
				if (!civ3::direct<civ3::crt::_read_lk>(c, fh, last_at, 1u) && rd8(c, last_at) == ctrl_z)
					close = civ3::direct<civ3::crt::_chsize_lk>(c, fh, end) == -1;
				if (!close)
					close = civ3::direct<civ3::crt::_lseek_lk>(c, fh, 0, static_cast<int32_t>(seek_set)) == -1;
			}
		}
		if (close) {
			civ3::call(c, civ3__close, {fh});
		} else {
			if (oflag & o_append) {
				const uint32_t at = rd32(c, slot) + offset + ioinfo_osfile;
				wr8(c, at, rd8(c, at) | fappend);
			}
			r = static_cast<int32_t>(fh);
		}
	}
	civ3::call(c, civ3__unlock_fhandle, {fh});
	return r;
}

// Sets the file's length: past its end, zeros are written from it in blocks
// of 0x1000 (a failure with ERROR_ACCESS_DENIED is EACCES), and short of it
// the file is cut there (a failure is EACCES, with the OS error in
// _doserrno). The position is put back. 0, or -1 with errno. The original
// writes its zeros through _write_lk with the handle switched to binary mode
// (_setmode_lk) and back, which this writes as that binary write would.
int32_t civ3::crt::_chsize_lk(rc::Cpu& c, int32_t fh, int32_t size) {
	using civ3::crt::_lseek_lk;
	const int32_t place = civ3::direct<_lseek_lk>(c, fh, 0, static_cast<int32_t>(seek_cur));
	if (place == -1) return -1;
	const int32_t filend = civ3::direct<_lseek_lk>(c, fh, 0, static_cast<int32_t>(seek_end));
	if (filend == -1) return -1;
	// The original's subtraction wraps.
	int32_t extend = static_cast<int32_t>(static_cast<uint32_t>(size) - static_cast<uint32_t>(filend)), r = 0;
	if (extend > 0) {
		// The mode _setmode_lk gave back, which the original keeps in the
		// size's slot to switch back to.
		wr32(c, c.esp + 8, Entry(c, fh).osfile() & ftext ? o_text : o_binary);
		static constexpr std::array<uint8_t, internal_bufsiz> zeros{};
		do {
			// _write_lk's binary write, at the end already.
			const uint32_t n = std::min(static_cast<uint32_t>(extend), internal_bufsiz);
			const file::Transfer t = file::write(c, Entry(c, fh).handle(), zeros.data(), n);
			if (t.error == file::Error::none && t.bytes) {
				extend -= static_cast<int32_t>(t.bytes);
				continue;
			}
			// _write_lk's errno, then EACCES for a handle not open for
			// writing: each look at errno and _doserrno goes through the
			// thread's data block (_getptd), as the original's does.
			if (t.error != file::Error::none) {
				io_error(c, file::windows_error(t.error));
			} else {
				set_errno(c, enospc);
				set_doserrno(c, 0);
			}
			if (rd32(c, civ3::call(c, civ3___doserrno)) == error_access_denied) set_errno(c, eacces);
			r = -1;
			break;
		} while (extend > 0);
	} else if (extend < 0) {
		civ3::direct<_lseek_lk>(c, fh, size, static_cast<int32_t>(seek_set));
		const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {static_cast<uint32_t>(fh)});
		if (const file::Error e = file::truncate(c, handle); e != file::Error::none) {
			r = -1;
			set_errno(c, eacces);
			set_doserrno(c, file::windows_error(e));
		}
	}
	civ3::direct<_lseek_lk>(c, fh, place, static_cast<int32_t>(seek_set));
	return r;
}

// Commits an open handle's file to disk, under its lock. 0, or -1 with errno
// EBADF: for a handle that is not open, or with the OS error in _doserrno
// for a commit that fails.
int32_t civ3::crt::_commit(rc::Cpu& c, int32_t fh) {
	const uint32_t h = static_cast<uint32_t>(fh);
	int32_t r = -1;
	if (is_open(c, h)) {
		civ3::call(c, civ3__lock_fhandle, {h});
		if (Entry(c, h).osfile() & f_open) {
			const file::Error e = file::commit(c, civ3::call(c, civ3__get_osfhandle, {h}));
			if (e == file::Error::none) r = 0;
			else set_doserrno(c, file::windows_error(e));
		}
		if (r) set_errno(c, ebadf);
		civ3::call(c, civ3__unlock_fhandle, {h});
		return r;
	}
	set_errno(c, ebadf);
	return -1;
}

CIV3_ADAPTER(_close_lk, civ3::crt::_close_lk);
CIV3_ADAPTER(_lseek_lk, civ3::crt::_lseek_lk);
CIV3_ADAPTER(_read_lk, civ3::crt::_read_lk);
CIV3_ADAPTER(_write_lk, civ3::crt::_write_lk);
CIV3_ADAPTER(_sopen, civ3::crt::_sopen);
CIV3_ADAPTER(_chsize_lk, civ3::crt::_chsize_lk);
CIV3_ADAPTER(_commit, civ3::crt::_commit);
