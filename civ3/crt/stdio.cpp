// The C runtime's stream API (MSVC 6, multithreaded): fopen, fclose, fread,
// fwrite, fseek and ftell with their unlocked variants, remove and _access.
//
// The FILEs, their buffers and the low-level handle table stay in guest
// memory, where the game holds its FILE*s and the state hashes see them; the
// files are the HLE's, reached through the low-level I/O (_read, _write,
// _lseek, _close) and the imports. The game's 1100-odd calls of fread and
// fwrite run on stacks that other code reads afterwards, so these leave there
// what later code reads of the original's frames (tools/recomp/data/kept.json)
// and call at the original's depths, with the original's ebx, esi, edi and
// ebp, which the callees save in their frames. The unlocked variants leave
// in their argument slots what the original keeps there.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(memcpy);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_getstream);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_openfile);
CIV3_HAND_WRITTEN(_flush);
CIV3_HAND_WRITTEN(_freebuf);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(_flsbuf);
CIV3_HAND_WRITTEN(_close);
CIV3_HAND_WRITTEN(_read);
CIV3_HAND_WRITTEN(_write);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_fsopen);
CIV3_HAND_WRITTEN(_fclose_lk);
CIV3_HAND_WRITTEN(_fread_lk);
CIV3_HAND_WRITTEN(_fwrite_lk);
CIV3_HAND_WRITTEN(_fseek_lk);
CIV3_HAND_WRITTEN(_ftell_lk);

namespace {

// FILE's fields.
constexpr uint32_t file_ptr = 0, file_cnt = 4, file_base = 8, file_flag = 0xc, file_file = 0x10, file_bufsiz = 0x18,
                   file_tmpfname = 0x1c;
// _flag's bits: _IOREAD, _IOWRT, _IONBF, _IOMYBUF, _IOEOF, _IOERR, _IOSTRG,
// _IORW, _IOYOURBUF, _IOSETVBUF and _IOCTRLZ (text mode met a Ctrl-Z).
constexpr uint32_t ioread = 1, iowrt = 2, ionbf = 4, iomybuf = 8, ioeof = 0x10, ioerr = 0x20, iostrg = 0x40,
                   iorw = 0x80, ioyourbuf = 0x100, iosetvbuf = 0x400, ioctrlz = 0x2000;
// A stream in use, and one with a buffer (its own or the caller's) or none
// (_IONBF, whose one-byte buffer is _charbuf).
constexpr uint32_t inuse = ioread | iowrt | iorw, anybuf = iomybuf | ionbf | ioyourbuf, bigbuf = iomybuf | ioyourbuf;
// The buffer sizes: what an unbuffered stream reads and writes through at a
// time (_INTERNAL_BUFSIZ), and the small buffer a read-only stream gets back
// after a seek (_SMALL_BUFSIZ).
constexpr uint32_t internal_bufsiz = 0x1000, small_bufsiz = 0x200;

// The low-level handles: blocks of 32 ioinfo entries of 0x24 bytes, with
// osfile's FCRLF (the buffer ended in a CR whose LF is still to come) and
// FTEXT.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_osfile = 4;
constexpr uint8_t fcrlf = 0x04, ftext = 0x80;

constexpr uint32_t seek_set = 0, seek_cur = 1, seek_end = 2;
// fopen's share flag, _SH_DENYNO.
constexpr uint32_t sh_denyno = 0x40;
// errno's EACCES and EINVAL, _doserrno's ERROR_ACCESS_DENIED, and
// GetFileAttributes' FILE_ATTRIBUTE_READONLY and failure; _access's write
// permission.
constexpr uint32_t eacces = 0xd, einval = 0x16, error_access_denied = 5;
constexpr uint32_t file_attribute_readonly = 1, invalid_file_attributes = 0xFFFFFFFFu, access_write = 2;
constexpr uint32_t eof = 0xFFFFFFFFu;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The slot of __pioinfo that holds the block of handle `fh` (the original
// shifts it as a signed number).
uint32_t pioinfo_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

// fread, fwrite and fseek: the stream locked around the unlocked variant,
// called with `args`. The callees save ebp, the original's frame pointer
// (`push ebp; mov ebp, esp; push esi`), and esi, which holds the result for
// the unlock.
uint32_t locked(rc::Cpu& c, uint32_t stream, rc::HostFn unlocked, std::initializer_list<uint32_t> args) {
	const civ3::Holding ebp = civ3::frame_pointer(c);
	civ3::call_at(c, 8, civ3__lock_file, {stream});
	const uint32_t r = civ3::call_at(c, 0xc, unlocked, args);
	const civ3::Holding esi(c, &rc::Cpu::esi, r);
	civ3::call_at(c, 0xc + 4 * static_cast<uint32_t>(args.size()), civ3__unlock_file, {stream});
	return r;
}

} // namespace

// fopen(name, mode): _fsopen with no sharing denied.
civ3::gaddr<civ3::CrtFile> civ3::crt::fopen(rc::Cpu& c, gaddr<const char> name, gaddr<const char> mode) {
	return call(c, civ3__fsopen, {name.addr, mode.addr, sh_denyno});
}

// _fsopen(name, mode, shflag): a free stream, which _getstream returns
// locked, opened by _openfile; NULL when there is no free stream, or what
// _openfile returns.
CIV3_CDECL(_fsopen) {
	const uint32_t name = A(0), mode = A(1), shflag = A(2);
	const uint32_t stream = civ3::call_at(c, 4, civ3__getstream);
	if (!stream) return 0;
	const uint32_t r = civ3::call_at(c, 8, civ3__openfile, {name, mode, shflag, stream});
	civ3::call_at(c, 0x18, civ3__unlock_file, {stream});
	return r;
}

// fclose(stream): 0, or EOF if the flush or the close failed. A string
// stream (sprintf's) is only marked free, and gives EOF.
int32_t civ3::crt::fclose(rc::Cpu& c, gaddr<CrtFile> stream_) {
	const uint32_t stream = stream_.addr;
	// Later code reads what the original saves of edi (GOG's).
	leave(c, -8, c.edi);
	if (rc::rd8(c.mem, stream + file_flag) & iostrg) {
		wr(c, stream + file_flag, 0);
		return -1;
	}
	// The original holds EOF, then the result, in edi, which malloc saves
	// when _lock makes the stream's lock.
	const Holding edi(c, &rc::Cpu::edi, eof);
	call_at(c, 8, civ3__lock_file, {stream});
	const uint32_t r = c.edi = call_at(c, 0xc, civ3__fclose_lk, {stream});
	call_at(c, 0x10, civ3__unlock_file, {stream});
	return static_cast<int32_t>(r);
}

// A stream in use is flushed, its buffer freed and its handle closed, and a
// temporary file's name freed (only once the close succeeded). Any stream
// ends free (_flag 0). Returns the flush's result, EOF if the close failed,
// or EOF for a stream not in use.
CIV3_CDECL(_fclose_lk) {
	const uint32_t stream = A(0);
	// The callees save esi and edi, which hold the stream and the result.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream), result(c, &rc::Cpu::edi, eof);
	if (rc::rd8(c.mem, stream + file_flag) & inuse) {
		c.edi = civ3::call_at(c, 8, civ3__flush, {stream});
		civ3::call_at(c, 0xc, civ3__freebuf, {stream});
		if (static_cast<int32_t>(civ3::call_at(c, 0x10, civ3__close, {rd(c, stream + file_file)})) < 0) {
			c.edi = eof;
		} else if (const uint32_t name = rd(c, stream + file_tmpfname)) {
			civ3::call_at(c, 8, civ3_free, {name});
			wr(c, stream + file_tmpfname, 0);
		}
	}
	wr(c, stream + file_flag, 0);
	return c.edi;
}

// fread(buffer, size, count, stream).
uint32_t civ3::crt::fread(rc::Cpu& c, gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream) {
	return locked(c, stream.addr, civ3__fread_lk, {buffer.addr, size, count, stream.addr});
}

// Reads size * count bytes (the product wraps at 32 bits, and a product of 0
// reads nothing): from the buffer while it holds some, straight into the
// caller's buffer in whole multiples of the buffer size (all that is left
// when that size is 0), and otherwise a byte at a time through _filbuf,
// which refills the buffer. Returns count, or the number of whole elements
// read when a read reaches the end (_IOEOF) or fails (_IOERR). The original
// keeps the bytes still to read in the buffer argument's slot and the
// buffer size in the stream argument's, where they stay.
CIV3_CDECL(_fread_lk) {
	const uint32_t buffer = A(0), size = A(1), count = A(2), stream = A(3);
	const uint32_t left_slot = c.esp + 4, bufsize_slot = c.esp + 0x10;
	const uint32_t total = size * count;
	wr(c, left_slot, total);
	if (!total) return 0;
	// The callees save ebp, the original's frame pointer, and ebx, esi and
	// edi, which hold where the bytes go, the stream and the total.
	const civ3::Holding ebp = civ3::frame_pointer(c), ebx(c, &rc::Cpu::ebx, buffer), esi(c, &rc::Cpu::esi, stream),
	                    edi(c, &rc::Cpu::edi, total);
	uint32_t& dest = c.ebx;
	uint32_t left = total;
	uint32_t bufsize = rd(c, stream + file_flag) & anybuf ? rd(c, stream + file_bufsiz) : internal_bufsiz;
	const auto finish = [&](uint32_t r) {
		wr(c, left_slot, left);
		wr(c, bufsize_slot, bufsize);
		return r;
	};
	do {
		const uint32_t buffered = rd(c, stream + file_cnt);
		if (rd(c, stream + file_flag) & anybuf && buffered) {
			const uint32_t n = left < buffered ? left : buffered;
			{
				// memcpy sees the count in edi.
				const civ3::Holding count_in_edi(c, &rc::Cpu::edi, n);
				civ3::call_at(c, 0x14, civ3_memcpy, {dest, rd(c, stream + file_ptr), n});
			}
			left -= n;
			wr(c, stream + file_cnt, rd(c, stream + file_cnt) - n);
			wr(c, stream + file_ptr, rd(c, stream + file_ptr) + n);
			dest += n;
		} else if (left >= bufsize) {
			const uint32_t n = bufsize ? left - left % bufsize : left;
			const uint32_t got = civ3::call_at(c, 0x14, civ3__read, {rd(c, stream + file_file), dest, n});
			if (!got || got == eof) {
				wr(c, stream + file_flag, rd(c, stream + file_flag) | (got ? ioerr : ioeof));
				return finish((total - left) / size);
			}
			left -= got;
			dest += got;
		} else {
			const uint32_t ch = civ3::call_at(c, 0x14, civ3__filbuf, {stream});
			if (ch == eof) return finish((total - left) / size);
			rc::wr8(c.mem, dest, static_cast<uint8_t>(ch));
			++dest;
			--left;
			bufsize = rd(c, stream + file_bufsiz);
		}
	} while (left);
	return finish(count);
}

// fwrite(buffer, size, count, stream).
CIV3_CDECL(fwrite) { return locked(c, A(3), civ3__fwrite_lk, {A(0), A(1), A(2), A(3)}); }

// Writes size * count bytes (wrapping at 32 bits; a product of 0 writes
// nothing): into the buffer while it has room, straight to the handle in
// whole multiples of the buffer size once the buffer is flushed (all that
// is left when that size is 0), and otherwise a byte at a time through
// _flsbuf, which makes or flushes the buffer. Returns count, or the number
// of whole elements written when a flush or a write fails: a short write
// sets _IOERR and counts what the earlier steps wrote, a failed flush or
// _flsbuf counts up to that step. The original keeps where the data still
// to write starts in the buffer argument's slot and the buffer size in the
// stream argument's, which later code reads.
CIV3_CDECL(_fwrite_lk) {
	const uint32_t size = A(1), count = A(2), stream = A(3);
	const uint32_t data_slot = c.esp + 4, bufsize_slot = c.esp + 0x10;
	const uint32_t total = size * count;
	if (!total) return 0;
	// The callees save ebp, the original's frame pointer, and ebx, esi and
	// edi, which hold the bytes left, the stream and the total.
	const civ3::Holding ebp = civ3::frame_pointer(c), ebx(c, &rc::Cpu::ebx, total), esi(c, &rc::Cpu::esi, stream),
	                    edi(c, &rc::Cpu::edi, total);
	uint32_t& left = c.ebx;
	uint32_t data = A(0);
	uint32_t bufsize = rd(c, stream + file_flag) & anybuf ? rd(c, stream + file_bufsiz) : internal_bufsiz;
	const auto finish = [&](uint32_t r) {
		wr(c, data_slot, data);
		wr(c, bufsize_slot, bufsize);
		return r;
	};
	// A failed step counts the elements written in full of all of them.
	const auto failed = [&] { return finish((total - left) / size); };
	do {
		const bool buffered = rd(c, stream + file_flag) & bigbuf;
		const uint32_t room = rd(c, stream + file_cnt);
		if (buffered && room) {
			const uint32_t n = left < room ? left : room;
			{
				// memcpy sees the count in edi.
				const civ3::Holding count_in_edi(c, &rc::Cpu::edi, n);
				civ3::call_at(c, 0x14, civ3_memcpy, {rd(c, stream + file_ptr), data, n});
			}
			wr(c, stream + file_cnt, rd(c, stream + file_cnt) - n);
			wr(c, stream + file_ptr, rd(c, stream + file_ptr) + n);
			left -= n;
			data += n;
		} else if (left >= bufsize) {
			if (buffered && civ3::call_at(c, 0x14, civ3__flush, {stream})) return failed();
			const uint32_t n = bufsize ? left - left % bufsize : left;
			const uint32_t put = [&] {
				// _write sees the count in edi.
				const civ3::Holding count_in_edi(c, &rc::Cpu::edi, n);
				return civ3::call_at(c, 0x14, civ3__write, {rd(c, stream + file_file), data, n});
			}();
			if (put != eof) {
				data += put;
				left -= put;
			}
			if (put == eof || put < n) {
				wr(c, stream + file_flag, rd(c, stream + file_flag) | ioerr);
				return failed();
			}
		} else {
			// The byte goes to _flsbuf as a signed char.
			const auto ch = static_cast<uint32_t>(static_cast<int8_t>(rc::rd8(c.mem, data)));
			if (civ3::call_at(c, 0x14, civ3__flsbuf, {ch, stream}) == eof) return failed();
			++data;
			--left;
			const auto b = static_cast<int32_t>(rd(c, stream + file_bufsiz));
			bufsize = b > 0 ? static_cast<uint32_t>(b) : 1;
		}
	} while (left);
	return finish(count);
}

// fseek(stream, offset, origin).
int32_t civ3::crt::fseek(rc::Cpu& c, gaddr<CrtFile> stream, int32_t offset, int32_t origin) {
	return static_cast<int32_t>(locked(c, stream.addr, civ3__fseek_lk,
	                                   {stream.addr, static_cast<uint32_t>(offset), static_cast<uint32_t>(origin)}));
}

CIV3_ADAPTER(fopen, civ3::crt::fopen);
CIV3_ADAPTER(fclose, civ3::crt::fclose);
CIV3_ADAPTER(fread, civ3::crt::fread);
CIV3_ADAPTER(fseek, civ3::crt::fseek);

// Clears _IOEOF, makes a SEEK_CUR offset absolute with _ftell_lk (whose -1
// it adds as well), flushes, gives a read-write stream back its choice of
// direction and a read stream with its own buffer the small buffer size,
// and seeks the handle. Returns 0, or -1 if _lseek failed; a stream not in
// use or an origin other than SEEK_SET, SEEK_CUR and SEEK_END is EINVAL.
// The absolute offset goes to the offset argument's slot.
CIV3_CDECL(_fseek_lk) {
	const uint32_t stream = A(0), offset_slot = c.esp + 8;
	uint32_t origin = A(2);
	uint32_t flag = rd(c, stream + file_flag);
	const bool in_use = flag & inuse;
	// The callees save esi and edi, which hold the stream and, once the
	// stream is in use, the origin.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream), edi(c, &rc::Cpu::edi, in_use ? origin : c.edi);
	if (!in_use || (origin != seek_set && origin != seek_cur && origin != seek_end)) {
		wr(c, civ3::call_at(c, 8, civ3__errno), einval);
		return eof;
	}
	wr(c, stream + file_flag, flag & ~ioeof);
	if (origin == seek_cur) {
		wr(c, offset_slot, rd(c, offset_slot) + civ3::call_at(c, 8, civ3__ftell_lk, {stream}));
		c.edi = origin = seek_set;
	}
	civ3::call_at(c, 8, civ3__flush, {stream});
	flag = rd(c, stream + file_flag);
	if (flag & iorw)
		wr(c, stream + file_flag, flag & ~(ioread | iowrt));
	else if (flag & ioread && flag & iomybuf && !(flag & iosetvbuf))
		wr(c, stream + file_bufsiz, small_bufsiz);
	return civ3::call_at(c, 8, civ3__lseek, {rd(c, stream + file_file), rd(c, offset_slot), origin}) == eof ? eof : 0;
}

// ftell(stream).
CIV3_CDECL(ftell) {
	const uint32_t stream = A(0);
	civ3::call_at(c, 8, civ3__lock_file, {stream});
	const uint32_t r = civ3::call_at(c, 0xc, civ3__ftell_lk, {stream});
	civ3::call_at(c, 0x10, civ3__unlock_file, {stream});
	return r;
}

// The handle's position less what the buffer holds unread, or plus what it
// holds unwritten. In text mode each LF in the buffer counts twice (its
// CR). A buffer that was read in text mode no longer says how many bytes
// of the file it came from: at the end of the file the newlines in it (as
// far as the buffer held before counting) and a Ctrl-Z count; elsewhere
// the read is taken to have filled the buffer (the small buffer size where
// that can be the stream's), plus one for a CR held back (FCRLF), with the
// handle sought back to where it was. Returns -1 where _lseek fails, and is
// EINVAL for a buffered stream not in use. A negative _cnt becomes 0 first.
// The bytes the buffer was filled with go to the stream argument's slot.
CIV3_CDECL(_ftell_lk) {
	const uint32_t stream = A(0), rdcnt_slot = c.esp + 4;
	const uint32_t fd = rd(c, stream + file_file);
	if (static_cast<int32_t>(rd(c, stream + file_cnt)) < 0) wr(c, stream + file_cnt, 0);
	// The callees save ebp, the original's frame pointer, and ebx, esi and
	// edi, which hold 0, the handle and the stream at the first call.
	const civ3::Holding ebp = civ3::frame_pointer(c), ebx(c, &rc::Cpu::ebx, 0), esi(c, &rc::Cpu::esi, fd),
	                    edi(c, &rc::Cpu::edi, stream);
	uint32_t filepos = civ3::call_at(c, 0x1c, civ3__lseek, {fd, 0, seek_cur});
	if (static_cast<int32_t>(filepos) < 0) return eof;
	const uint32_t flag = rd(c, stream + file_flag);
	if (!(flag & bigbuf)) return filepos - rd(c, stream + file_cnt);

	const auto osfile = [&] {
		return rc::rd8(c.mem, rd(c, pioinfo_slot(fd)) + (fd & 31) * ioinfo_size + ioinfo_osfile);
	};
	const uint32_t ptr = rd(c, stream + file_ptr), base = rd(c, stream + file_base);
	uint32_t offset = ptr - base;
	if (flag & (ioread | iowrt)) {
		if (osfile() & ftext)
			for (uint32_t p = base; p < ptr; ++p)
				if (rc::rd8(c.mem, p) == '\n') ++offset;
	} else if (!(flag & iorw)) {
		c.ebx = offset;
		wr(c, civ3::call_at(c, 0x1c, civ3__errno), einval);
		return eof;
	}
	if (!filepos) return offset;

	if (flag & ioread) {
		const uint32_t buffered = rd(c, stream + file_cnt);
		if (!buffered) {
			offset = 0;
		} else {
			uint32_t rdcnt = ptr - base + buffered;
			// The seeks see the handle's block's slot in ebx and its entry's
			// offset in esi.
			c.ebx = pioinfo_slot(fd);
			c.esi = (fd & 31) * ioinfo_size;
			if (osfile() & ftext) {
				if (civ3::call_at(c, 0x1c, civ3__lseek, {fd, 0, seek_end}) == filepos) {
					// The bound is the buffer's end before the newlines are
					// counted.
					const uint32_t start = rd(c, stream + file_base), end = start + rdcnt;
					for (uint32_t p = start; p < end; ++p)
						if (rc::rd8(c.mem, p) == '\n') ++rdcnt;
					if (rd(c, stream + file_flag) & ioctrlz) ++rdcnt;
				} else {
					civ3::call_at(c, 0x1c, civ3__lseek, {fd, filepos, seek_set});
					const uint32_t f = rd(c, stream + file_flag);
					const bool small = rdcnt <= small_bufsiz && f & iomybuf && !(f & iosetvbuf);
					rdcnt = small ? small_bufsiz : rd(c, stream + file_bufsiz);
					if (osfile() & fcrlf) ++rdcnt;
				}
			}
			wr(c, rdcnt_slot, rdcnt);
			filepos -= rdcnt;
		}
	}
	return offset + filepos;
}

// remove(path): 0, or -1 with errno from DeleteFileA's error. A failure
// whose last error is 0 counts as success.
CIV3_CDECL(remove) {
	if (civ3::call_import(c, civ3::imports::DeleteFileA, {A(0)})) return 0;
	const uint32_t error = civ3::call_import(c, civ3::imports::GetLastError);
	if (!error) return 0;
	civ3::call(c, civ3__dosmaperr, {error});
	return 0xFFFFFFFFu;
}

// _access(path, mode): 0 if the path exists and, where mode asks for write
// permission (bit 1, the only one looked at), is not read-only; otherwise
// -1 with errno from GetFileAttributesA's error, or EACCES and _doserrno
// ERROR_ACCESS_DENIED. A directory passes like a file.
CIV3_CDECL(_access) {
	const uint32_t attributes = civ3::call_import(c, civ3::imports::GetFileAttributesA, {A(0)});
	if (attributes == invalid_file_attributes) {
		civ3::call(c, civ3__dosmaperr, {civ3::call_import(c, civ3::imports::GetLastError)});
		return 0xFFFFFFFFu;
	}
	if (attributes & file_attribute_readonly && A(1) & access_write) {
		wr(c, civ3::call(c, civ3__errno), eacces);
		wr(c, civ3::call(c, civ3___doserrno), error_access_denied);
		return 0xFFFFFFFFu;
	}
	return 0;
}
