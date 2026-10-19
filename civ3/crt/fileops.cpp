// The C runtime's stream and file-system helpers (MSVC 6, multithreaded):
// rewinding a stream, reading a line from one and flushing streams,
// committing and measuring low-level handles, and the file system's
// attributes, directories, renames and directory searches.
//
// Like the rest of the runtime's hand-written functions these keep the
// original's frames and registers (civ3::push in
// civ3/include/civ3/override.h). The streams' and handles' locks, the
// buffering, the low-level I/O and errno are the runtime's other functions,
// called as the original calls them; the file system is the HLE's, through
// the import table.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_lock_file2);
CIV3_HAND_WRITTEN(_unlock_file2);
CIV3_HAND_WRITTEN(_lock_fhandle);
CIV3_HAND_WRITTEN(_unlock_fhandle);
CIV3_HAND_WRITTEN(_get_osfhandle);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_lseek_lk);
CIV3_HAND_WRITTEN(_flush);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(__timet_from_ft);
CIV3_HAND_WRITTEN(_fflush_lk);
CIV3_HAND_WRITTEN(_commit);
CIV3_HAND_WRITTEN(flsall);

namespace {

constexpr uint32_t eof = 0xFFFFFFFFu, failed = 0xFFFFFFFFu;

// FILE's fields.
constexpr uint32_t file_ptr = 0, file_cnt = 4, file_flag = 0xc, file_file = 0x10;
// _flag bits: _IOREAD, _IOWRT, _IOEOF, _IOERR, _IORW and _IOCOMMIT (fopen's
// "c", which makes a flush commit the file to disk too). A stream is in use
// while it has any of the first two or _IORW.
constexpr uint32_t ioread = 0x1, iowrt = 0x2, ioeof = 0x10, ioerr = 0x20, iorw = 0x80, iocommit = 0x4000;
constexpr uint32_t ioinuse = ioread | iowrt | iorw;

// The ioinfo entries of the low-level handles, 32 to a block of __pioinfo;
// osfile's FOPEN and FEOFLAG bits.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_osfile = 4;
constexpr uint8_t fopen_bit = 0x01, feoflag = 0x02;

// errno values: ENOENT, EBADF, ENOMEM, EINVAL.
constexpr uint32_t enoent = 2, ebadf = 9, enomem = 0xc, einval = 0x16;

// flsall's modes: FFLUSHNULL (fflush(NULL): the streams being written, and
// whether any failed) and FLUSHALL (_flushall: every stream, and how many
// were flushed). The lock of the stream table (_IOB_SCAN_LOCK).
constexpr uint32_t fflushnull = 0, flushall = 1;
constexpr uint32_t iob_scan_lock = 2;

// _chmod's _S_IWRITE, and the attributes it and the searches look at.
constexpr uint32_t s_iwrite = 0x80;
constexpr uint32_t file_attribute_readonly = 0x01, file_attribute_normal = 0x80;

// WIN32_FIND_DATAA, which the searches keep on their stack, and the
// _finddata_t they fill from it.
constexpr uint32_t find_data_size = 0x140;
constexpr uint32_t fd_attributes = 0, fd_creation = 4, fd_access = 0xc, fd_write = 0x14, fd_size_low = 0x20,
                   fd_name = 0x2c;
constexpr uint32_t fi_attrib = 0, fi_time_create = 4, fi_time_access = 8, fi_time_write = 0xc, fi_size = 0x10,
                   fi_name = 0x14;
// The Win32 errors a failed search maps to ENOENT and ENOMEM.
constexpr uint32_t error_file_not_found = 2, error_path_not_found = 3, error_not_enough_memory = 8,
                   error_no_more_files = 0x12;

// The address of the slot of __pioinfo that holds a handle's block: the
// original shifts the handle arithmetically, so a negative one indexes below
// the table.
uint32_t pioinfo_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

// errno for a failed search, from GetLastError's code in eax. The original
// keeps ENOENT in esi (`push 2; pop esi`), which _errno sees; `at` is the
// offset of the return address of its EINVAL call, and its ENOMEM and ENOENT
// calls are 0x10 and 0x1d bytes on. Returns -1.
uint32_t find_error(rc::Cpu& c, uint32_t self, uint32_t at) {
	civ3::push(c, enoent);
	c.esi = civ3::pop(c);
	const uint32_t error = c.eax;
	if (error == error_file_not_found || error == error_path_not_found || error == error_no_more_files) {
		rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + at + 0x1d), c.esi);
	} else if (error == error_not_enough_memory) {
		rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + at + 0x10), enomem);
	} else {
		rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + at), einval);
	}
	return failed;
}

// Fills the caller's _finddata_t (esi, from the second argument) from the
// WIN32_FIND_DATAA at `data`: "normal" files have no attributes, the times
// are converted to time_t (local time) and only the low dword of the size is
// kept. The arguments of the four calls stay on the stack until the end. `at`
// is the offset of the return address of the first call. Leaves what strcpy
// leaves in eax.
void fill_finddata(rc::Cpu& c, uint32_t self, uint32_t data, uint32_t at) {
	const uint32_t attributes = rc::rd32(c.mem, data + fd_attributes);
	c.esi = rc::rd32(c.mem, c.ebp + 0xc);
	c.eax = attributes == file_attribute_normal ? 0 : attributes;
	rc::wr32(c.mem, c.esi + fi_attrib, c.eax);
	const uint32_t times[] = {fd_creation, fd_access, fd_write};
	const uint32_t fields[] = {fi_time_create, fi_time_access, fi_time_write};
	const uint32_t rets[] = {at, at + 0xf, at + 0x1e};
	for (int i = 0; i < 3; ++i) {
		c.eax = data + times[i];
		civ3::push(c, c.eax);
		rc::wr32(c.mem, c.esi + fields[i], civ3::call(c, civ3___timet_from_ft, {}, self + rets[i]));
	}
	c.eax = rc::rd32(c.mem, data + fd_size_low);
	rc::wr32(c.mem, c.esi + fi_size, c.eax);
	c.eax = data + fd_name;
	c.esi += fi_name;
	civ3::push(c, c.eax);
	civ3::push(c, c.esi);
	civ3::call(c, civ3_strcpy, {}, self + at + 0x3a);
	c.esp += 0x14;
}

// Win32 calls whose failure the runtime maps to errno: returns 0, or -1
// with errno from the Win32 error, unless that error is 0, which counts as
// a success. `at` is the offset of the return address of the GetLastError
// call; _dosmaperr's is 0xe bytes on.
uint32_t win32_result(rc::Cpu& c, uint32_t ok, uint32_t self, uint32_t at) {
	c.eax = ok ? 0 : civ3::call_import(c, civ3::imports::GetLastError, {}, self + at);
	if (!c.eax) return 0;
	civ3::call(c, civ3__dosmaperr, {c.eax}, self + at + 0xe);
	civ3::pop_ecx(c);
	return failed;
}

} // namespace

// Flushes the stream, clears its error and end-of-file flags and its
// handle's end-of-file flag (that of the runtime's spare ioinfo entry,
// __badioinfo, for a stream without a handle), lets an update stream read
// or write next, and seeks to the start. What the seek returns is lost:
// eax is what _unlock_file leaves.
CIV3_CDECL(rewind) {
	constexpr uint32_t self = civ3::entries::rewind;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	// _lock_file's argument stays on the stack under _flush's.
	civ3::push(c, stream);
	c.edi = rc::rd32(c.mem, stream + file_file);
	civ3::call(c, civ3__lock_file, {}, self + 0xf);
	civ3::call(c, civ3__flush, {stream}, self + 0x15);
	rc::wr32(c.mem, stream + file_flag, rc::rd32(c.mem, stream + file_flag) & ~(ioerr | ioeof));
	civ3::pop_ecx(c);
	c.ecx = civ3::pop(c);
	const uint32_t fh = c.edi;
	if (fh != 0xFFFFFFFFu) {
		c.ecx = rc::rd32(c.mem, pioinfo_slot(fh));
		c.eax = c.ecx + (fh & 31) * ioinfo_size;
	} else {
		c.eax = civ3::globals::__badioinfo;
	}
	rc::wr8(c.mem, c.eax + ioinfo_osfile, rc::rd8(c.mem, c.eax + ioinfo_osfile) & ~feoflag);
	c.eax = rc::rd32(c.mem, stream + file_flag);
	if (c.eax & iorw) {
		c.eax &= ~(ioread | iowrt);
		rc::wr32(c.mem, stream + file_flag, c.eax);
	}
	// _lseek's arguments stay on the stack under _unlock_file's.
	civ3::push(c, 0);
	civ3::push(c, 0);
	civ3::push(c, fh);
	civ3::call(c, civ3__lseek, {}, self + 0x58);
	const uint32_t r = civ3::call(c, civ3__unlock_file, {stream}, self + 0x5e);
	c.esp += 0xc;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// Reads up to n - 1 characters, through a newline, which it keeps, and
// terminates them. Returns the buffer, or null for n <= 0 (without locking
// the stream or writing the buffer) or when the stream ends before a
// character is read (the buffer then stays as it was). A stream that ends
// or fails after some characters returns them as a line. The original counts
// n down in its own argument slot.
CIV3_CDECL(fgets) {
	constexpr uint32_t self = civ3::entries::fgets;
	const uint32_t buf = A(0), stream = A(2);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t count = c.ebp + 0xc;
	civ3::push(c, c.ebx);
	c.ebx = buf;
	civ3::push(c, c.edi);
	c.edi = buf;
	uint32_t r = 0;
	if (static_cast<int32_t>(rc::rd32(c.mem, count)) > 0) {
		civ3::push(c, c.esi);
		c.esi = stream;
		civ3::call(c, civ3__lock_file, {stream}, self + 0x1e);
		civ3::pop_ecx(c);
		bool terminate = true;
		for (;;) {
			const uint32_t left = rc::rd32(c.mem, count) - 1;
			rc::wr32(c.mem, count, left);
			if (!left) break;
			// getc: the buffer's next character, or _filbuf's once it is empty.
			const uint32_t cnt = rc::rd32(c.mem, stream + file_cnt) - 1;
			rc::wr32(c.mem, stream + file_cnt, cnt);
			if (static_cast<int32_t>(cnt) < 0) {
				civ3::call(c, civ3__filbuf, {stream}, self + 0x39);
				civ3::pop_ecx(c);
			} else {
				c.ecx = rc::rd32(c.mem, stream + file_ptr);
				c.eax = rc::rd8(c.mem, c.ecx);
				c.ecx += 1;
				rc::wr32(c.mem, stream + file_ptr, c.ecx);
			}
			if (c.eax == eof) {
				if (c.edi == buf) {
					c.ebx = 0;
					terminate = false;
				}
				break;
			}
			const uint8_t ch = static_cast<uint8_t>(c.eax);
			rc::wr8(c.mem, c.edi, ch);
			c.edi += 1;
			if (ch == '\n') break;
		}
		if (terminate) rc::wr8(c.mem, c.edi, 0);
		civ3::call(c, civ3__unlock_file, {stream}, self + 0x5a);
		civ3::pop_ecx(c);
		r = c.ebx;
		c.esi = civ3::pop(c);
	}
	c.edi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return r;
}

// fflush(NULL) flushes every stream being written (flsall); otherwise the
// stream, under its lock. Returns 0, or -1 if a flush failed.
CIV3_CDECL(fflush) {
	constexpr uint32_t self = civ3::entries::fflush;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	if (!stream) {
		const uint32_t r = civ3::call(c, civ3_flsall, {fflushnull}, self + 0xf);
		civ3::pop_ecx(c);
		c.esi = civ3::pop(c);
		return r;
	}
	civ3::push(c, c.edi);
	// The three calls' arguments stay on the stack until the end.
	civ3::push(c, stream);
	civ3::call(c, civ3__lock_file, {}, self + 0x19);
	civ3::push(c, stream);
	civ3::call(c, civ3__fflush_lk, {}, self + 0x1f);
	civ3::push(c, stream);
	c.edi = c.eax;
	civ3::call(c, civ3__unlock_file, {}, self + 0x27);
	c.esp += 0xc;
	const uint32_t r = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// Writes the stream's buffer out (_flush), then, for a stream opened with
// commit, the file to disk. Returns 0, or -1 if either failed.
CIV3_CDECL(_fflush_lk) {
	constexpr uint32_t self = civ3::entries::_fflush_lk;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	uint32_t r = civ3::call(c, civ3__flush, {stream}, self + 0xb);
	civ3::pop_ecx(c);
	if (r) {
		r = failed;
	} else if (rc::rd32(c.mem, stream + file_flag) & iocommit) {
		r = civ3::call(c, civ3__commit, {rc::rd32(c.mem, stream + file_file)}, self + 0x23);
		civ3::pop_ecx(c);
		r = r ? failed : 0;
	}
	c.esi = civ3::pop(c);
	return r;
}

// Flushes the streams in use, each under its lock, holding the stream
// table's lock throughout. FLUSHALL flushes every one and returns how many
// were flushed; FFLUSHNULL flushes those being written and returns -1 if
// any failed, else 0. Any other mode flushes none and returns 0. The mode is
// read from its slot each time.
CIV3_CDECL(flsall) {
	constexpr uint32_t self = civ3::entries::flsall;
	const uint32_t mode = c.esp + 4;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.ebx = 0; // streams flushed
	c.edi = 0; // or -1 if a flush failed
	civ3::call(c, civ3__lock, {iob_scan_lock}, self + 0xe);
	c.esi = 0;
	civ3::pop_ecx(c);
	const auto stream_at = [&](uint32_t i) {
		return rc::rd32(c.mem, rc::rd32(c.mem, civ3::globals::__piob) + 4 * i);
	};
	for (; static_cast<int32_t>(c.esi) < static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::_nstream)); ++c.esi) {
		c.eax = stream_at(c.esi);
		if (!c.eax || !(rc::rd8(c.mem, c.eax + file_flag) & ioinuse)) continue;
		civ3::call(c, civ3__lock_file2, {c.esi, c.eax}, self + 0x32);
		civ3::pop_ecx(c);
		// Another thread may have closed or replaced it meanwhile.
		c.eax = stream_at(c.esi);
		c.ecx = rc::rd32(c.mem, c.eax + file_flag);
		if (c.ecx & ioinuse) {
			const uint32_t how = rc::rd32(c.mem, mode);
			if (how == flushall) {
				const uint32_t ok = civ3::call(c, civ3__fflush_lk, {c.eax}, self + 0x51);
				civ3::pop_ecx(c);
				if (ok != failed) c.ebx += 1;
			} else if (how == fflushnull && (c.ecx & iowrt)) {
				const uint32_t ok = civ3::call(c, civ3__fflush_lk, {c.eax}, self + 0x6c);
				civ3::pop_ecx(c);
				if (ok == failed) c.edi |= ok;
			}
		}
		c.eax = rc::rd32(c.mem, civ3::globals::__piob);
		civ3::call(c, civ3__unlock_file2, {c.esi, stream_at(c.esi)}, self + 0x82);
		civ3::pop_ecx(c);
	}
	civ3::call(c, civ3__unlock, {iob_scan_lock}, self + 0x94);
	civ3::pop_ecx(c);
	const uint32_t r = rc::rd32(c.mem, mode) == flushall ? c.ebx : c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}

// Commits an open handle's file to disk (FlushFileBuffers). Returns 0, or -1
// with errno EBADF for a handle that is not open (or was closed before its
// lock was taken) and for a failed flush, whose Win32 error goes to
// _doserrno. A flush that fails with last error 0 counts as a success.
CIV3_CDECL(_commit) {
	constexpr uint32_t self = civ3::entries::_commit;
	const uint32_t fh = A(0);
	civ3::push(c, c.ebx);
	c.ebx = fh;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	bool open = false;
	if (fh < rc::rd32(c.mem, civ3::globals::_nhandle)) {
		// edi the block's slot and esi the entry's offset in it, which the
		// callees below see.
		c.edi = pioinfo_slot(fh);
		c.esi = (fh & 31) * ioinfo_size;
		c.eax = rc::rd32(c.mem, c.edi);
		open = rc::rd8(c.mem, c.eax + c.esi + ioinfo_osfile) & fopen_bit;
	}
	uint32_t r;
	if (!open) {
		rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + 0x86), ebadf);
		r = failed;
	} else {
		civ3::call(c, civ3__lock_fhandle, {fh}, self + 0x35);
		c.eax = rc::rd32(c.mem, c.edi);
		civ3::pop_ecx(c);
		bool bad = true;
		if (rc::rd8(c.mem, c.eax + c.esi + ioinfo_osfile) & fopen_bit) {
			const uint32_t handle = civ3::call(c, civ3__get_osfhandle, {fh}, self + 0x45);
			civ3::pop_ecx(c);
			if (civ3::call_import(c, civ3::imports::FlushFileBuffers, {handle}, self + 0x4d))
				c.esi = 0;
			else
				c.esi = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x57);
			if (c.esi)
				rc::wr32(c.mem, civ3::call(c, civ3___doserrno, {}, self + 0x66), c.esi);
			else
				bad = false;
		}
		if (bad) {
			rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + 0x6d), ebadf);
			c.esi = failed;
		}
		civ3::call(c, civ3__unlock_fhandle, {fh}, self + 0x7c);
		civ3::pop_ecx(c);
		r = c.esi;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}

// An open handle's file size: it seeks to the end and back to where it was.
// Returns -1 with errno EBADF and _doserrno 0 for a handle that is not open;
// -1 if a seek fails (with the position unchanged if the first does).
// Unlike _commit it does not check the handle again once it has its lock.
CIV3_CDECL(_filelength) {
	constexpr uint32_t self = civ3::entries::_filelength;
	const uint32_t fh = A(0);
	civ3::push(c, c.esi);
	c.esi = fh;
	bool open = false;
	if (fh < rc::rd32(c.mem, civ3::globals::_nhandle)) {
		c.ecx = rc::rd32(c.mem, pioinfo_slot(fh));
		c.eax = (fh & 31) * 9; // in dwords
		open = rc::rd8(c.mem, c.ecx + c.eax * 4 + ioinfo_osfile) & fopen_bit;
	}
	if (!open) {
		rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + 0x77), ebadf);
		rc::wr32(c.mem, civ3::call(c, civ3___doserrno, {}, self + 0x82), 0);
		c.esi = civ3::pop(c);
		return failed;
	}
	civ3::push(c, c.ebx);
	civ3::push(c, c.edi);
	// _lock_fhandle's argument stays on the stack under the first seek's.
	civ3::push(c, fh);
	civ3::call(c, civ3__lock_fhandle, {}, self + 0x30);
	c.edi = civ3::call(c, civ3__lseek_lk, {fh, 0, 1}, self + 0x3a); // SEEK_CUR
	c.ebx = failed;
	c.esp += 4;
	if (c.edi != c.ebx) {
		c.ebx = civ3::call(c, civ3__lseek_lk, {fh, 0, 2}, self + 0x50); // SEEK_END
		if (c.edi != c.ebx) civ3::call(c, civ3__lseek_lk, {fh, c.edi, 0}, self + 0x62); // SEEK_SET
	}
	civ3::call(c, civ3__unlock_fhandle, {fh}, self + 0x6b);
	civ3::pop_ecx(c);
	const uint32_t r = c.ebx;
	c.edi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// Sets or clears a file's read-only attribute, by whether the mode has
// _S_IWRITE, and keeps its other attributes. Returns 0, or -1 with errno from
// the Win32 error.
CIV3_CDECL(_chmod) {
	constexpr uint32_t self = civ3::entries::_chmod;
	c.eax = civ3::call_import(c, civ3::imports::GetFileAttributesA, {A(0)}, self + 0xa);
	if (c.eax != failed) {
		if (A(1) & s_iwrite)
			c.eax &= ~file_attribute_readonly;
		else
			c.eax |= file_attribute_readonly;
		if (civ3::call_import(c, civ3::imports::SetFileAttributesA, {A(0), c.eax}, self + 0x27)) return 0;
	}
	const uint32_t error = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x31);
	civ3::call(c, civ3__dosmaperr, {error}, self + 0x37);
	civ3::pop_ecx(c);
	return failed;
}

// Makes a directory (CreateDirectoryA, without security attributes).
CIV3_CDECL(_mkdir) {
	constexpr uint32_t self = civ3::entries::_mkdir;
	const uint32_t ok = civ3::call_import(c, civ3::imports::CreateDirectoryA, {A(0), 0}, self + 0xc);
	return win32_result(c, ok, self, 0x16);
}

// MoveFileA, which renames across directories (and volumes for a file) but
// does not replace an existing file.
CIV3_CDECL(rename) {
	constexpr uint32_t self = civ3::entries::rename;
	const uint32_t ok = civ3::call_import(c, civ3::imports::MoveFileA, {A(0), A(1)}, self + 0xe);
	return win32_result(c, ok, self, 0x18);
}

// Starts a search and fills the _finddata_t with the first match. Returns
// the search's handle, or -1 with errno ENOENT (no match, no such path),
// ENOMEM or EINVAL (anything else).
CIV3_CDECL(_findfirst) {
	constexpr uint32_t self = civ3::entries::_findfirst;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= find_data_size;
	const uint32_t data = c.ebp - find_data_size;
	civ3::push(c, c.esi);
	c.eax = data;
	civ3::push(c, c.edi);
	c.edi = civ3::call_import(c, civ3::imports::FindFirstFileA, {rc::rd32(c.mem, c.ebp + 8), data}, self + 0x1b);
	uint32_t r;
	if (c.edi == failed) {
		c.eax = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x22);
		r = find_error(c, self, 0x43);
	} else {
		fill_finddata(c, self, data, 0x8a);
		r = c.edi;
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// The search's next match. Returns 0, or -1 with errno as _findfirst's
// (ENOENT once there are no more).
CIV3_CDECL(_findnext) {
	constexpr uint32_t self = civ3::entries::_findnext;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= find_data_size;
	const uint32_t data = c.ebp - find_data_size;
	c.eax = data;
	civ3::push(c, c.esi);
	uint32_t r = 0;
	if (!civ3::call_import(c, civ3::imports::FindNextFileA, {rc::rd32(c.mem, c.ebp + 8), data}, self + 0x1a)) {
		c.eax = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x24);
		r = find_error(c, self, 0x3f);
	} else {
		fill_finddata(c, self, data, 0x86);
	}
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}

// Returns 0, or -1 with errno EINVAL.
CIV3_CDECL(_findclose) {
	constexpr uint32_t self = civ3::entries::_findclose;
	if (civ3::call_import(c, civ3::imports::FindClose, {A(0)}, self + 0xa)) return 0;
	rc::wr32(c.mem, civ3::call(c, civ3__errno, {}, self + 0x13), einval);
	return failed;
}
