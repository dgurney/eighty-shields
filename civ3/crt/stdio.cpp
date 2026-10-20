// The C runtime's stream API (MSVC 6, multithreaded): fopen, fclose, fread,
// fwrite, fseek and ftell with their unlocked variants, remove and _access.
//
// The FILEs, their buffers and the low-level handle table stay in guest
// memory, where the game holds its FILE*s and the state hashes see them; the
// files are the HLE's, reached through the low-level I/O (_read, _write,
// _lseek, _close) and the imports. Each function keeps the original's frame
// (civ3::push in civ3/include/civ3/override.h): the game's 1100-odd calls of
// fread and fwrite run on stacks that other code reads afterwards. Where the
// original pushes the arguments of several calls before it pops them, so do
// these, and the unlocked variants use their argument slots as variables as
// the original does.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(free);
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

// The arguments of a call that stay on the stack after it, pushed right to
// left; civ3::call then gets none, and the caller pops them later.
void push_args(rc::Cpu& c, std::initializer_list<uint32_t> args) {
	for (auto it = args.end(); it != args.begin();) civ3::push(c, *--it);
}

// The epilogue of the functions with an ebp frame and ebx, esi and edi
// saved below it.
uint32_t leave_ebx_esi_edi(rc::Cpu& c, uint32_t r) {
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	civ3::leave_frame(c);
	return r;
}

// fread, fwrite and fseek: the stream locked around the unlocked variant,
// in a frame `push ebp; mov ebp, esp; push esi`, with every call's
// arguments left on the stack to the end. `stream` and `args` (the
// unlocked variant's arguments) are ebp offsets of the arguments. The
// lock's call returns to +0xc; each push of an [ebp+n] is three bytes, and
// the unlock's call returns ten bytes after the unlocked variant's.
uint32_t locked(rc::Cpu& c, uint32_t self, uint32_t stream, rc::HostFn unlocked, std::initializer_list<uint32_t> args) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.esi);
	const uint32_t n = static_cast<uint32_t>(args.size());
	civ3::push(c, rd(c, c.ebp + stream));
	civ3::call(c, civ3__lock_file, {}, self + 0xc);
	for (auto it = args.end(); it != args.begin();) civ3::push(c, rd(c, c.ebp + *--it));
	c.eax = civ3::call(c, unlocked, {}, self + 0xc + 3 * n + 5);
	civ3::push(c, rd(c, c.ebp + stream));
	c.esi = c.eax;
	civ3::call(c, civ3__unlock_file, {}, self + 0xc + 3 * n + 5 + 0xa);
	c.esp += 4 * (n + 2);
	c.eax = c.esi;
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return c.eax;
}

// fclose and ftell: the stream (esi) locked around the unlocked variant,
// whose result goes to edi, with every call's argument left on the stack
// to the end. `ret` is the offset of the unlocked variant's return address;
// the lock's is six bytes before it and the unlock's eight after.
uint32_t lock_unlock(rc::Cpu& c, uint32_t ret, rc::HostFn unlocked) {
	civ3::push(c, c.esi);
	civ3::call(c, civ3__lock_file, {}, ret - 6);
	civ3::push(c, c.esi);
	c.eax = civ3::call(c, unlocked, {}, ret);
	civ3::push(c, c.esi);
	c.edi = c.eax;
	civ3::call(c, civ3__unlock_file, {}, ret + 8);
	c.esp += 0xc;
	return c.edi;
}

} // namespace

// fopen(name, mode): _fsopen with no sharing denied.
CIV3_CDECL(fopen) {
	return civ3::call(c, civ3__fsopen, {A(0), A(1), sh_denyno}, civ3::entries::fopen + 0xf);
}

// _fsopen(name, mode, shflag): a free stream, which _getstream returns
// locked, opened by _openfile; NULL when there is no free stream, or what
// _openfile returns.
CIV3_CDECL(_fsopen) {
	constexpr uint32_t self = civ3::entries::_fsopen;
	const uint32_t name = A(0), mode = A(1), shflag = A(2);
	civ3::push(c, c.esi);
	c.esi = civ3::call(c, civ3__getstream, {}, self + 0x6);
	if (!c.esi) {
		c.esi = civ3::pop(c);
		return 0;
	}
	civ3::push(c, c.edi);
	push_args(c, {name, mode, shflag, c.esi});
	c.edi = civ3::call(c, civ3__openfile, {}, self + 0x21);
	civ3::push(c, c.esi);
	civ3::call(c, civ3__unlock_file, {}, self + 0x29);
	c.esp += 0x14;
	const uint32_t r = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// fclose(stream): 0, or EOF if the flush or the close failed. A string
// stream (sprintf's) is only marked free, and gives EOF.
CIV3_CDECL(fclose) {
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	c.edi = eof;
	if (rc::rd8(c.mem, c.esi + file_flag) & iostrg)
		wr(c, c.esi + file_flag, 0);
	else
		lock_unlock(c, civ3::entries::fclose + 0x21, civ3__fclose_lk);
	const uint32_t r = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// A stream in use is flushed, its buffer freed and its handle closed, and a
// temporary file's name freed (only once the close succeeded). Any stream
// ends free (_flag 0). Returns the flush's result, EOF if the close failed,
// or EOF for a stream not in use.
CIV3_CDECL(_fclose_lk) {
	constexpr uint32_t self = civ3::entries::_fclose_lk;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	c.edi = eof;
	if (rc::rd8(c.mem, c.esi + file_flag) & inuse) {
		civ3::push(c, c.esi);
		c.edi = civ3::call(c, civ3__flush, {}, self + 0x15);
		civ3::push(c, c.esi);
		civ3::call(c, civ3__freebuf, {}, self + 0x1d);
		civ3::push(c, rd(c, c.esi + file_file));
		c.eax = civ3::call(c, civ3__close, {}, self + 0x25);
		c.esp += 0xc;
		if (static_cast<int32_t>(c.eax) < 0) {
			c.edi = eof;
		} else if ((c.eax = rd(c, c.esi + file_tmpfname))) {
			civ3::call(c, civ3_free, {c.eax}, self + 0x3e);
			wr(c, c.esi + file_tmpfname, 0);
			civ3::pop_ecx(c);
		}
	}
	wr(c, c.esi + file_flag, 0);
	const uint32_t r = c.edi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return r;
}

// fread(buffer, size, count, stream).
CIV3_CDECL(fread) { return locked(c, civ3::entries::fread, 0x14, civ3__fread_lk, {8, 0xc, 0x10, 0x14}); }

// Reads size * count bytes (the product wraps at 32 bits, and a product of 0
// reads nothing): from the buffer while it holds some, straight into the
// caller's buffer in whole multiples of the buffer size (all that is left
// when that size is 0), and otherwise a byte at a time through _filbuf,
// which refills the buffer. Returns count, or the number of whole elements
// read when a read reaches the end (_IOEOF) or fails (_IOERR).
CIV3_CDECL(_fread_lk) {
	constexpr uint32_t self = civ3::entries::_fread_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx); // the total's slot
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// The buffer argument's slot holds the bytes still to read, and the
	// stream argument's the buffer size, once each argument is read.
	const uint32_t left_at = c.ebp + 8, size_at = c.ebp + 0xc, count_at = c.ebp + 0x10, bufsize_at = c.ebp + 0x14,
	               total_at = c.ebp - 4;
	uint32_t& dest = c.ebx;
	c.edi = rd(c, size_at) * rd(c, count_at);
	dest = rd(c, left_at);
	c.ecx = c.edi;
	wr(c, total_at, c.edi);
	wr(c, left_at, c.ecx);
	if (!c.edi) return leave_ebx_esi_edi(c, 0);

	// The elements read in full by a read that ends early: edi is the total.
	auto read_so_far = [&] {
		c.eax = c.edi - rd(c, left_at);
		const uint32_t size = rd(c, size_at);
		c.edx = c.eax % size;
		return leave_ebx_esi_edi(c, c.eax / size);
	};

	const uint32_t stream = c.esi = rd(c, bufsize_at);
	if (rd(c, stream + file_flag) & anybuf) {
		c.eax = rd(c, stream + file_bufsiz);
		wr(c, bufsize_at, c.eax);
	} else {
		wr(c, bufsize_at, internal_bufsiz);
	}
	do {
		c.ecx = rd(c, left_at);
		const uint32_t flag = rd(c, stream + file_flag);
		if (flag & anybuf && (c.eax = rd(c, stream + file_cnt))) {
			c.edi = c.ecx < c.eax ? c.ecx : c.eax;
			civ3::call(c, civ3_memcpy, {dest, rd(c, stream + file_ptr), c.edi}, self + 0x63);
			wr(c, left_at, rd(c, left_at) - c.edi);
			wr(c, stream + file_cnt, rd(c, stream + file_cnt) - c.edi);
			wr(c, stream + file_ptr, rd(c, stream + file_ptr) + c.edi);
			dest += c.edi;
			c.edi = rd(c, total_at);
		} else if (c.ecx >= rd(c, bufsize_at)) {
			const uint32_t bufsize = rd(c, bufsize_at);
			c.eax = c.ecx;
			if (bufsize) {
				c.edx = c.ecx % bufsize;
				c.eax = c.ecx - c.edx;
			}
			c.eax = civ3::call(c, civ3__read, {rd(c, stream + file_file), dest, c.eax}, self + 0x95);
			if (!c.eax) {
				wr(c, stream + file_flag, rd(c, stream + file_flag) | ioeof);
				return read_so_far();
			}
			if (c.eax == eof) {
				wr(c, stream + file_flag, rd(c, stream + file_flag) | ioerr);
				return read_so_far();
			}
			wr(c, left_at, rd(c, left_at) - c.eax);
			dest += c.eax;
		} else {
			c.eax = civ3::call(c, civ3__filbuf, {stream}, self + 0xae);
			civ3::pop_ecx(c);
			if (c.eax == eof) return read_so_far();
			rc::wr8(c.mem, dest, static_cast<uint8_t>(c.eax));
			c.eax = rd(c, stream + file_bufsiz);
			++dest;
			wr(c, left_at, rd(c, left_at) - 1);
			wr(c, bufsize_at, c.eax);
		}
	} while (rd(c, left_at));
	return leave_ebx_esi_edi(c, rd(c, count_at));
}

// fwrite(buffer, size, count, stream).
CIV3_CDECL(fwrite) { return locked(c, civ3::entries::fwrite, 0x14, civ3__fwrite_lk, {8, 0xc, 0x10, 0x14}); }

// Writes size * count bytes (wrapping at 32 bits; a product of 0 writes
// nothing): into the buffer while it has room, straight to the handle in
// whole multiples of the buffer size once the buffer is flushed (all that
// is left when that size is 0), and otherwise a byte at a time through
// _flsbuf, which makes or flushes the buffer. Returns count, or the number
// of whole elements written when a flush or a write fails: a short write
// sets _IOERR and counts what the earlier steps wrote, a failed flush or
// _flsbuf counts up to that step.
CIV3_CDECL(_fwrite_lk) {
	constexpr uint32_t self = civ3::entries::_fwrite_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx); // the total's slot
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// The buffer argument's slot holds where the data still to write starts,
	// and the stream argument's the buffer size, once each is read.
	const uint32_t data_at = c.ebp + 8, size_at = c.ebp + 0xc, count_at = c.ebp + 0x10, bufsize_at = c.ebp + 0x14,
	               total_at = c.ebp - 4;
	uint32_t& left = c.ebx;
	c.edi = rd(c, size_at) * rd(c, count_at);
	c.eax = rd(c, data_at);
	wr(c, total_at, c.edi);
	wr(c, data_at, c.eax);
	left = c.edi;
	if (!c.edi) return leave_ebx_esi_edi(c, 0);

	// The elements written in full when a step fails, of the `upto` bytes
	// the original counts from.
	auto written_of = [&](uint32_t upto) {
		c.eax = upto - left;
		const uint32_t size = rd(c, size_at);
		c.edx = c.eax % size;
		return leave_ebx_esi_edi(c, c.eax / size);
	};

	const uint32_t stream = c.esi = rd(c, bufsize_at);
	if (rd(c, stream + file_flag) & anybuf) {
		c.eax = rd(c, stream + file_bufsiz);
		wr(c, bufsize_at, c.eax);
	} else {
		wr(c, bufsize_at, internal_bufsiz);
	}
	do {
		c.ecx = rd(c, stream + file_flag) & bigbuf;
		if (c.ecx && (c.eax = rd(c, stream + file_cnt))) {
			c.edi = left < c.eax ? left : c.eax;
			civ3::call(c, civ3_memcpy, {rd(c, stream + file_ptr), rd(c, data_at), c.edi}, self + 0x63);
			wr(c, stream + file_cnt, rd(c, stream + file_cnt) - c.edi);
			wr(c, stream + file_ptr, rd(c, stream + file_ptr) + c.edi);
			left -= c.edi;
			wr(c, data_at, rd(c, data_at) + c.edi);
			c.edi = rd(c, total_at);
		} else if (left >= rd(c, bufsize_at)) {
			if (c.ecx) {
				c.eax = civ3::call(c, civ3__flush, {stream}, self + 0x81);
				civ3::pop_ecx(c);
				if (c.eax) return written_of(c.edi);
			}
			const uint32_t bufsize = rd(c, bufsize_at);
			if (bufsize) {
				c.eax = left / bufsize;
				c.edx = left % bufsize;
				c.edi = left - c.edx;
			} else {
				c.edi = left;
			}
			c.eax = civ3::call(c, civ3__write, {rd(c, stream + file_file), rd(c, data_at), c.edi}, self + 0xa7);
			if (c.eax != eof) {
				wr(c, data_at, rd(c, data_at) + c.eax);
				left -= c.eax;
			}
			if (c.eax == eof || c.eax < c.edi) {
				wr(c, stream + file_flag, rd(c, stream + file_flag) | ioerr);
				return written_of(rd(c, total_at));
			}
			c.edi = rd(c, total_at);
		} else {
			// The byte goes to _flsbuf as a signed char.
			c.eax = static_cast<uint32_t>(static_cast<int8_t>(rc::rd8(c.mem, rd(c, data_at))));
			c.eax = civ3::call(c, civ3__flsbuf, {c.eax, stream}, self + 0xca);
			civ3::pop_ecx(c);
			if (c.eax == eof) return written_of(c.edi);
			wr(c, data_at, rd(c, data_at) + 1);
			c.eax = rd(c, stream + file_bufsiz);
			--left;
			wr(c, bufsize_at, static_cast<int32_t>(c.eax) > 0 ? c.eax : 1);
		}
	} while (left);
	return leave_ebx_esi_edi(c, rd(c, count_at));
}

// fseek(stream, offset, origin).
CIV3_CDECL(fseek) { return locked(c, civ3::entries::fseek, 8, civ3__fseek_lk, {8, 0xc, 0x10}); }

// Clears _IOEOF, makes a SEEK_CUR offset absolute with _ftell_lk (whose -1
// it adds as well), flushes, gives a read-write stream back its choice of
// direction and a read stream with its own buffer the small buffer size,
// and seeks the handle. Returns 0, or -1 if _lseek failed; a stream not in
// use or an origin other than SEEK_SET, SEEK_CUR and SEEK_END is EINVAL.
CIV3_CDECL(_fseek_lk) {
	constexpr uint32_t self = civ3::entries::_fseek_lk;
	const uint32_t offset_at = c.esp + 8, origin_at = c.esp + 0xc;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	auto finish = [&](uint32_t r) {
		c.edi = civ3::pop(c);
		c.esi = civ3::pop(c);
		return r;
	};
	c.eax = rd(c, stream + file_flag);
	if (c.eax & inuse) c.edi = rd(c, origin_at);
	if (!(c.eax & inuse) || (c.edi != seek_set && c.edi != seek_cur && c.edi != seek_end)) {
		c.eax = civ3::call(c, civ3__errno, {}, self + 0x81);
		wr(c, c.eax, einval);
		return finish(0xFFFFFFFFu);
	}
	c.eax &= ~ioeof;
	wr(c, stream + file_flag, c.eax);
	if (c.edi == seek_cur) {
		c.eax = civ3::call(c, civ3__ftell_lk, {stream}, self + 0x2f);
		wr(c, offset_at, rd(c, offset_at) + c.eax);
		civ3::pop_ecx(c);
		c.edi = seek_set;
	}
	civ3::call(c, civ3__flush, {stream}, self + 0x37);
	c.eax = rd(c, stream + file_flag);
	civ3::pop_ecx(c);
	if (c.eax & iorw) {
		c.eax &= ~(ioread | iowrt);
		wr(c, stream + file_flag, c.eax);
	} else if (c.eax & ioread && c.eax & iomybuf && !(c.eax & iosetvbuf)) {
		wr(c, stream + file_bufsiz, small_bufsiz);
	}
	c.eax = civ3::call(c, civ3__lseek, {rd(c, stream + file_file), rd(c, offset_at), c.edi}, self + 0x6c);
	c.ecx = c.eax == eof ? 0xFFFFFFFFu : 0;
	c.eax = c.ecx;
	return finish(c.eax);
}

// ftell(stream).
CIV3_CDECL(ftell) {
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	civ3::push(c, c.edi);
	const uint32_t r = lock_unlock(c, civ3::entries::ftell + 0x12, civ3__ftell_lk);
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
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
CIV3_CDECL(_ftell_lk) {
	constexpr uint32_t self = civ3::entries::_ftell_lk;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xc;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	// The stream argument's slot holds the bytes the buffer was filled with
	// (rdcnt), once it is read.
	const uint32_t rdcnt_at = c.ebp + 8, filepos_at = c.ebp - 4, offset_at = c.ebp - 8, fd_at = c.ebp - 0xc;
	const uint32_t stream = c.edi = rd(c, c.ebp + 8);
	c.ebx = 0;
	c.esi = rd(c, stream + file_file);
	if (static_cast<int32_t>(rd(c, stream + file_cnt)) < 0) wr(c, stream + file_cnt, 0);
	wr(c, fd_at, c.esi);
	c.eax = civ3::call(c, civ3__lseek, {c.esi, 0, seek_cur}, self + 0x25);
	wr(c, filepos_at, c.eax);
	if (static_cast<int32_t>(c.eax) < 0) return leave_ebx_esi_edi(c, 0xFFFFFFFFu);
	c.ecx = rd(c, stream + file_flag);
	if (!(c.ecx & bigbuf)) return leave_ebx_esi_edi(c, c.eax - rd(c, stream + file_cnt));

	// The offset in the buffer, at first ptr - base.
	c.eax = rd(c, stream + file_ptr);
	c.edx = rd(c, stream + file_base);
	c.ebx = c.eax - c.edx;
	wr(c, offset_at, c.ebx);
	if (c.ecx & (ioread | iowrt)) {
		c.ebx = rd(c, pioinfo_slot(c.esi));
		c.ecx = (c.esi & 31) * 9;
		if (rc::rd8(c.mem, c.ebx + c.ecx * 4 + ioinfo_osfile) & ftext) {
			for (c.ecx = c.edx; c.ecx < c.eax; ++c.ecx)
				if (rc::rd8(c.mem, c.ecx) == '\n') wr(c, offset_at, rd(c, offset_at) + 1);
		}
	} else if (!(c.ecx & iorw)) {
		c.eax = civ3::call(c, civ3__errno, {}, self + 0x88);
		wr(c, c.eax, einval);
		return leave_ebx_esi_edi(c, 0xFFFFFFFFu);
	}
	if (!rd(c, filepos_at)) return leave_ebx_esi_edi(c, rd(c, offset_at));

	if (rc::rd8(c.mem, stream + file_flag) & ioread) {
		c.ecx = rd(c, stream + file_cnt);
		if (!c.ecx) {
			wr(c, offset_at, 0);
		} else {
			c.eax = c.eax - c.edx + c.ecx;
			wr(c, rdcnt_at, c.eax);
			c.ebx = pioinfo_slot(c.esi);
			c.esi = (c.esi & 31) * ioinfo_size;
			c.eax = rd(c, c.ebx);
			if (rc::rd8(c.mem, c.esi + c.eax + ioinfo_osfile) & ftext) {
				c.eax = civ3::call(c, civ3__lseek, {rd(c, fd_at), 0, seek_end}, self + 0xf0);
				if (c.eax == rd(c, filepos_at)) {
					// The bound is the buffer's end before the newlines
					// are counted.
					c.eax = rd(c, stream + file_base);
					c.ecx = rd(c, rdcnt_at) + c.eax;
					for (; c.eax < c.ecx; ++c.eax)
						if (rc::rd8(c.mem, c.eax) == '\n') wr(c, rdcnt_at, rd(c, rdcnt_at) + 1);
					if (rd(c, stream + file_flag) & ioctrlz) wr(c, rdcnt_at, rd(c, rdcnt_at) + 1);
				} else {
					civ3::call(c, civ3__lseek, {rd(c, fd_at), rd(c, filepos_at), seek_set}, self + 0x122);
					c.eax = small_bufsiz;
					bool small = false;
					if (rd(c, rdcnt_at) <= small_bufsiz) {
						c.ecx = rd(c, stream + file_flag);
						small = c.ecx & iomybuf && !(c.ecx & iosetvbuf);
					}
					if (!small) c.eax = rd(c, stream + file_bufsiz);
					wr(c, rdcnt_at, c.eax);
					c.eax = rd(c, c.ebx);
					if (rc::rd8(c.mem, c.esi + c.eax + ioinfo_osfile) & fcrlf) wr(c, rdcnt_at, rd(c, rdcnt_at) + 1);
				}
			}
			c.eax = rd(c, rdcnt_at);
			wr(c, filepos_at, rd(c, filepos_at) - c.eax);
		}
	}
	c.eax = rd(c, offset_at);
	c.ecx = rd(c, filepos_at);
	return leave_ebx_esi_edi(c, c.eax + c.ecx);
}

// remove(path): 0, or -1 with errno from DeleteFileA's error. A failure
// whose last error is 0 counts as success.
CIV3_CDECL(remove) {
	constexpr uint32_t self = civ3::entries::remove;
	c.eax = civ3::call_import(c, civ3::imports::DeleteFileA, {A(0)}, self + 0xa);
	c.eax = c.eax ? 0 : civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x14);
	if (!c.eax) return 0;
	civ3::call(c, civ3__dosmaperr, {c.eax}, self + 0x22);
	civ3::pop_ecx(c);
	return 0xFFFFFFFFu;
}

// _access(path, mode): 0 if the path exists and, where mode asks for write
// permission (bit 1, the only one looked at), is not read-only; otherwise
// -1 with errno from GetFileAttributesA's error, or EACCES and _doserrno
// ERROR_ACCESS_DENIED. A directory passes like a file.
CIV3_CDECL(_access) {
	constexpr uint32_t self = civ3::entries::_access;
	const uint32_t mode_at = c.esp + 8;
	c.eax = civ3::call_import(c, civ3::imports::GetFileAttributesA, {A(0)}, self + 0xa);
	if (c.eax == invalid_file_attributes) {
		c.eax = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x15);
		civ3::call(c, civ3__dosmaperr, {c.eax}, self + 0x1b);
		civ3::pop_ecx(c);
		return 0xFFFFFFFFu;
	}
	if (c.eax & file_attribute_readonly && rc::rd8(c.mem, mode_at) & access_write) {
		c.eax = civ3::call(c, civ3__errno, {}, self + 0x30);
		wr(c, c.eax, eacces);
		c.eax = civ3::call(c, civ3___doserrno, {}, self + 0x3b);
		wr(c, c.eax, error_access_denied);
		return 0xFFFFFFFFu;
	}
	return 0;
}
