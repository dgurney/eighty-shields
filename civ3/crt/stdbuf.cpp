// The C runtime's stream buffering (MSVC 6, multithreaded): filling and
// flushing a stream's buffer, allocating and freeing it, the temporary buffer
// stdout and stderr get on a console for the length of one call, ungetc's
// work, and opening a stream on a file.
//
// The FILE entries stay in guest memory (_iob, and those __piob points to
// beyond it), and their buffers in the guest heap, where the game's other
// stream functions and the state hashes see them. These run under fread,
// fwrite, fgets and fclose, called from game code whose frames are around
// them, so they keep the original's frames (civ3::push): saved registers,
// return addresses (the entry plus the offset after each call), the
// registers their callees see and what they leave in ecx and edx. None of
// them takes a lock: their callers hold the stream's.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(malloc);
CIV3_HAND_WRITTEN(free);
CIV3_HAND_WRITTEN(_read);
CIV3_HAND_WRITTEN(_write);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_sopen);
CIV3_HAND_WRITTEN(_isatty);
CIV3_HAND_WRITTEN(_getbuf);
CIV3_HAND_WRITTEN(_flush);

namespace {

// FILE: {_ptr, _cnt, _base, _flag, _file, _charbuf, _bufsiz, _tmpfname}.
constexpr uint32_t f_ptr = 0, f_cnt = 4, f_base = 8, f_flag = 0xc, f_file = 0x10, f_charbuf = 0x14, f_bufsiz = 0x18,
                   f_tmpfname = 0x1c;
constexpr uint32_t file_size = 0x20;
// _flag bits.
constexpr uint32_t ioread = 0x1, iowrt = 0x2, ionbf = 0x4, iomybuf = 0x8, ioeof = 0x10, ioerr = 0x20, iostrg = 0x40,
                   iorw = 0x80, ioyourbuf = 0x100, iosetvbuf = 0x400, ioflrtn = 0x1000, ioctrlz = 0x2000,
                   iocommit = 0x4000;
// A stream in use (inuse()), and one with a buffer of any kind (anybuf()).
constexpr uint32_t inuse = ioread | iowrt | iorw, anybuf = iomybuf | ionbf | ioyourbuf;
// The buffers the runtime allocates (_INTERNAL_BUFSIZ), the size an older
// runtime gave them (_SMALL_BUFSIZ), and an unbuffered stream's: _charbuf.
constexpr uint32_t internal_bufsiz = 0x1000, small_bufsiz = 0x200, charbuf_size = 2;
// ioinfo entries: osfile at 4, with FEOFLAG, FAPPEND and FTEXT.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_osfile = 4;
constexpr uint8_t feoflag = 0x02, fappend = 0x20, ftext = 0x80;
// _open's flags and the permission _openfile creates files with (0644).
constexpr uint32_t o_rdonly = 0, o_wronly = 0x1, o_rdwr = 0x2, o_append = 0x8, o_random = 0x10, o_sequential = 0x20,
                   o_temporary = 0x40, o_creat = 0x100, o_trunc = 0x200, o_short_lived = 0x1000, o_text = 0x4000,
                   o_binary = 0x8000, pmode_0644 = 0x1a4;
constexpr uint32_t eof = 0xFFFFFFFFu, no_handle = 0xFFFFFFFFu;
// lseek's SEEK_END.
constexpr uint32_t seek_end = 2;

uint32_t get(const rc::Cpu& c, uint32_t stream, uint32_t field) { return rc::rd32(c.mem, stream + field); }
void set(rc::Cpu& c, uint32_t stream, uint32_t field, uint32_t v) { rc::wr32(c.mem, stream + field, v); }

// stdout and stderr, the only streams that get _stbuf's buffers.
uint32_t stdout_stream() { return civ3::globals::_iob + file_size; }
uint32_t stderr_stream() { return civ3::globals::_iob + 2 * file_size; }

// The block of ioinfo entries that holds a handle (_pioinfo), read for any
// handle as the original's _osfile_safe reads it: one outside the table
// reads whatever is there.
uint32_t ioinfo_block(const rc::Cpu& c, uint32_t fh) {
	return rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5));
}

void count_buffer(rc::Cpu& c) { rc::wr32(c.mem, civ3::globals::_cflush, rc::rd32(c.mem, civ3::globals::_cflush) + 1); }

} // namespace

// Gives a stream a buffer of its own, or the two bytes of _charbuf if there is
// no memory, which makes it unbuffered. Returns the buffer, which the
// original leaves in eax, with the stream in ecx.
CIV3_CDECL(_getbuf) {
	constexpr uint32_t self = civ3::entries::_getbuf;
	const uint32_t stream = A(0);
	// Counted as a stream that may need flushing at exit, even when the
	// allocation fails.
	count_buffer(c);
	c.eax = civ3::call(c, civ3_malloc, {internal_bufsiz}, self + 0x10);
	civ3::pop_ecx(c);
	c.ecx = stream;
	set(c, stream, f_base, c.eax);
	if (c.eax) {
		set(c, stream, f_flag, get(c, stream, f_flag) | iomybuf);
		set(c, stream, f_bufsiz, internal_bufsiz);
	} else {
		set(c, stream, f_flag, get(c, stream, f_flag) | ionbf);
		set(c, stream, f_base, stream + f_charbuf);
		set(c, stream, f_bufsiz, charbuf_size);
	}
	c.eax = get(c, stream, f_base);
	set(c, stream, f_cnt, 0);
	set(c, stream, f_ptr, c.eax);
	return c.eax;
}

// Frees the buffer of a stream in use that allocated its own, and forgets it.
// Returns 0 then, or else the stream's flags, as the original leaves them in
// eax.
CIV3_CDECL(_freebuf) {
	constexpr uint32_t self = civ3::entries::_freebuf;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	c.eax = get(c, stream, f_flag);
	if ((c.eax & inuse) && (c.eax & iomybuf)) {
		civ3::call(c, civ3_free, {get(c, stream, f_base)}, self + 0x18);
		set(c, stream, f_flag, get(c, stream, f_flag) & ~(iomybuf | iosetvbuf));
		c.eax = 0;
		civ3::pop_ecx(c);
		set(c, stream, f_ptr, 0);
		set(c, stream, f_base, 0);
		set(c, stream, f_cnt, 0);
	}
	c.esi = civ3::pop(c);
	return c.eax;
}

// Writes out what a stream being written holds in its buffer, and empties it.
// A read-write stream whose buffer is written out is neither read nor written
// afterwards, so that the next call may do either. Returns 0, or -1 if the
// write fell short, which also sets the error flag.
CIV3_CDECL(_flush) {
	constexpr uint32_t self = civ3::entries::_flush;
	const uint32_t stream = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = stream;
	c.ebx = 0;
	civ3::push(c, c.edi);
	c.eax = get(c, stream, f_flag);
	c.ecx = c.eax & (ioread | iowrt);
	if (c.ecx == iowrt && (c.eax & (iomybuf | ioyourbuf))) {
		c.eax = get(c, stream, f_base);
		c.edi = get(c, stream, f_ptr) - c.eax;
		if (static_cast<int32_t>(c.edi) > 0) {
			const uint32_t written =
				civ3::call(c, civ3__write, {get(c, stream, f_file), c.eax, c.edi}, self + 0x31);
			if (written == c.edi) {
				c.eax = get(c, stream, f_flag);
				if (c.eax & iorw) {
					c.eax &= ~iowrt;
					set(c, stream, f_flag, c.eax);
				}
			} else {
				set(c, stream, f_flag, get(c, stream, f_flag) | ioerr);
				c.ebx = 0xFFFFFFFFu;
			}
		}
	}
	c.eax = get(c, stream, f_base);
	set(c, stream, f_cnt, 0);
	set(c, stream, f_ptr, c.eax);
	c.edi = civ3::pop(c);
	const uint32_t r = c.ebx;
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}

// Fills a stream's buffer and returns its first byte, or EOF at the end of
// the file or on an error, which set the stream's EOF or error flag. A
// stream being written cannot be read (that sets the error flag), nor a
// string or a stream not in use. A stream that is only read, of a handle
// whose last read stopped at a ^Z in text mode (FEOFLAG), gets _IOCTRLZ.
// Returns the byte with the new _ptr in ecx and the flags in edx.
CIV3_CDECL(_filbuf) {
	constexpr uint32_t self = civ3::entries::_filbuf;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	c.eax = get(c, stream, f_flag);
	uint32_t r = eof;
	if (!(c.eax & inuse) || (c.eax & iostrg)) {
	} else if (c.eax & iowrt) {
		set(c, stream, f_flag, c.eax | ioerr);
	} else {
		c.eax |= ioread;
		set(c, stream, f_flag, c.eax);
		if (!(c.eax & anybuf)) {
			civ3::call(c, civ3__getbuf, {stream}, self + 0x37);
			civ3::pop_ecx(c);
		} else {
			c.eax = get(c, stream, f_base);
			set(c, stream, f_ptr, c.eax);
		}
		const uint32_t n = civ3::call(
			c, civ3__read, {get(c, stream, f_file), get(c, stream, f_base), get(c, stream, f_bufsiz)}, self + 0x4d);
		set(c, stream, f_cnt, n);
		if (n == 0 || n == 0xFFFFFFFFu) {
			set(c, stream, f_flag, get(c, stream, f_flag) | (n ? ioerr : ioeof));
			set(c, stream, f_cnt, 0);
		} else {
			c.edx = get(c, stream, f_flag);
			if (!(c.edx & (iowrt | iorw))) {
				// _osfile_safe: a stream without a handle reads
				// __badioinfo's flags (FTEXT only).
				civ3::push(c, c.edi);
				c.ecx = get(c, stream, f_file);
				if (c.ecx != no_handle) {
					c.edi = ioinfo_block(c, c.ecx);
					c.ecx = (c.ecx & 31) * 9;
					c.edi += c.ecx * 4;
				} else {
					c.edi = civ3::globals::__badioinfo;
				}
				const uint8_t osfile = rc::rd8(c.mem, c.edi + ioinfo_osfile) & (ftext | feoflag);
				c.ecx = (c.ecx & 0xFFFFFF00u) | osfile;
				c.edi = civ3::pop(c);
				if (osfile == (ftext | feoflag)) {
					c.edx |= ioctrlz;
					set(c, stream, f_flag, c.edx);
				}
			}
			// A relic of a runtime whose buffers were smaller: it enlarges
			// the size without the buffer, but nothing in this one makes a
			// buffer of _SMALL_BUFSIZ that it owns.
			if (get(c, stream, f_bufsiz) == small_bufsiz) {
				c.ecx = get(c, stream, f_flag);
				if ((c.ecx & iomybuf) && !(c.ecx & iosetvbuf)) set(c, stream, f_bufsiz, internal_bufsiz);
			}
			c.ecx = get(c, stream, f_ptr);
			set(c, stream, f_cnt, n - 1);
			r = rc::rd8(c.mem, c.ecx);
			c.ecx++;
			set(c, stream, f_ptr, c.ecx);
		}
	}
	c.esi = civ3::pop(c);
	return r;
}

// Writes a character to a stream whose buffer is full (or that has none):
// the buffer's contents and the character, or the character alone on an
// unbuffered stream. A read-write stream that was read can be written only
// once it is at its end (_IOEOF). stdout and stderr on a console get no
// buffer of their own here (_stbuf lends them one for printf's calls), so
// each character goes out as it is written. A stream opened to append whose
// buffer is empty seeks to the end first. Returns the character as an
// unsigned byte, or EOF on an error, which sets the error flag.
//
// The original keeps the number of bytes written in the slot of its stream
// argument (0 before any write), and an unbuffered stream writes the
// character from the slot of its own argument: both are the caller's.
CIV3_CDECL(_flsbuf) {
	constexpr uint32_t self = civ3::entries::_flsbuf;
	const uint32_t stream = A(1);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t ch_at = c.ebp + 8, written_at = c.ebp + 0xc;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = stream;
	c.eax = get(c, stream, f_flag);
	c.ebx = get(c, stream, f_file);
	bool writable = (c.eax & (iowrt | iorw)) && !(c.eax & iostrg);
	if (writable && (c.eax & ioread)) {
		set(c, stream, f_cnt, 0);
		writable = c.eax & ioeof;
		if (writable) {
			c.ecx = get(c, stream, f_base);
			c.eax &= ~ioread;
			set(c, stream, f_ptr, c.ecx);
			set(c, stream, f_flag, c.eax);
		}
	}
	uint32_t r = eof;
	if (!writable) {
		set(c, stream, f_flag, c.eax | ioerr);
	} else {
		c.eax = get(c, stream, f_flag);
		set(c, stream, f_cnt, 0);
		rc::wr32(c.mem, written_at, 0);
		c.eax = (c.eax & ~ioeof) | iowrt;
		set(c, stream, f_flag, c.eax);
		if (!(c.eax & anybuf)) {
			bool console = false;
			if (stream == stdout_stream() || stream == stderr_stream()) {
				console = civ3::call(c, civ3__isatty, {c.ebx}, self + 0x66) != 0;
				civ3::pop_ecx(c);
			}
			if (!console) {
				civ3::call(c, civ3__getbuf, {stream}, self + 0x71);
				civ3::pop_ecx(c);
			}
		}
		const bool buffered = get(c, stream, f_flag) & (iomybuf | ioyourbuf);
		civ3::push(c, c.edi);
		if (buffered) {
			c.eax = get(c, stream, f_base);
			c.edi = get(c, stream, f_ptr) - c.eax;
			c.ecx = c.eax + 1;
			set(c, stream, f_ptr, c.ecx);
			c.ecx = get(c, stream, f_bufsiz) - 1;
			set(c, stream, f_cnt, c.ecx);
			if (static_cast<int32_t>(c.edi) > 0) {
				rc::wr32(c.mem, written_at, civ3::call(c, civ3__write, {c.ebx, c.eax, c.edi}, self + 0x9a));
			} else {
				// _osfile_safe, as in _filbuf.
				if (c.ebx != no_handle) {
					c.ecx = ioinfo_block(c, c.ebx);
					c.eax = c.ecx + (c.ebx & 31) * ioinfo_size;
				} else {
					c.eax = civ3::globals::__badioinfo;
				}
				if (rc::rd8(c.mem, c.eax + ioinfo_osfile) & fappend)
					civ3::call(c, civ3__lseek, {c.ebx, 0, seek_end}, self + 0xd5);
			}
			c.eax = get(c, stream, f_base);
			c.ecx = (c.ecx & 0xFFFFFF00u) | rc::rd8(c.mem, ch_at);
			rc::wr8(c.mem, c.eax, static_cast<uint8_t>(c.ecx));
		} else {
			civ3::push(c, 1);
			c.edi = civ3::pop(c);
			c.eax = ch_at;
			rc::wr32(c.mem, written_at, civ3::call(c, civ3__write, {c.ebx, ch_at, c.edi}, self + 0xf0));
		}
		const bool complete = rc::rd32(c.mem, written_at) == c.edi;
		c.edi = civ3::pop(c);
		if (complete)
			r = rc::rd32(c.mem, ch_at) & 0xFF;
		else
			set(c, stream, f_flag, get(c, stream, f_flag) | ioerr);
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return r;
}

// Before printf and the like write to stdout or stderr on a console, which
// have no buffer of their own (_flsbuf), lends them one of the two buffers
// in _stdbuf, allocated on first use, or the two bytes of _charbuf if there
// is no memory, until _ftbuf takes it back (_IOFLRTN). Returns 1 if it lent
// one, else 0. The count of buffers (_cflush) goes up for a console's stdout
// or stderr even when the stream has a buffer already.
CIV3_CDECL(_stbuf) {
	constexpr uint32_t self = civ3::entries::_stbuf;
	const uint32_t stream = A(0);
	civ3::push(c, c.esi);
	c.esi = stream;
	const uint32_t console = civ3::call(c, civ3__isatty, {get(c, stream, f_file)}, self + 0xd);
	civ3::pop_ecx(c);
	uint32_t r = 0;
	if (console && (stream == stdout_stream() || stream == stderr_stream())) {
		if (stream == stdout_stream()) {
			c.eax = 0;
		} else {
			civ3::push(c, 1);
			c.eax = civ3::pop(c);
		}
		const uint32_t slot = civ3::globals::_stdbuf + 4 * c.eax;
		count_buffer(c);
		if (!(get(c, stream, f_flag) & anybuf)) {
			const bool allocated = rc::rd32(c.mem, slot) != 0;
			civ3::push(c, c.ebx);
			civ3::push(c, c.edi);
			c.edi = slot;
			c.ebx = internal_bufsiz;
			if (!allocated) {
				c.eax = civ3::call(c, civ3_malloc, {c.ebx}, self + 0x55);
				civ3::pop_ecx(c);
				rc::wr32(c.mem, c.edi, c.eax);
			}
			if (!allocated && !c.eax) {
				c.eax = stream + f_charbuf;
				set(c, stream, f_base, c.eax);
				set(c, stream, f_ptr, c.eax);
				civ3::push(c, charbuf_size);
				c.eax = civ3::pop(c);
				set(c, stream, f_bufsiz, c.eax);
				set(c, stream, f_cnt, c.eax);
			} else {
				c.edi = rc::rd32(c.mem, c.edi);
				set(c, stream, f_bufsiz, c.ebx);
				set(c, stream, f_base, c.edi);
				set(c, stream, f_ptr, c.edi);
				set(c, stream, f_cnt, c.ebx);
			}
			set(c, stream, f_flag, get(c, stream, f_flag) | ioflrtn | ioyourbuf | iowrt);
			civ3::push(c, 1);
			r = civ3::pop(c);
			c.edi = civ3::pop(c);
			c.ebx = civ3::pop(c);
		}
	}
	c.esi = civ3::pop(c);
	return r;
}

// After the call _stbuf lent a buffer for (flag is its result), writes the
// buffer out and takes it back. Returns _flush's result then, and otherwise
// leaves eax as it was.
CIV3_CDECL(_ftbuf) {
	constexpr uint32_t self = civ3::entries::_ftbuf;
	const uint32_t flag = A(0), stream = A(1);
	civ3::push(c, c.esi);
	if (flag) {
		c.esi = stream;
		if (get(c, stream, f_flag) & ioflrtn) {
			civ3::call(c, civ3__flush, {stream}, self + 0x18);
			set(c, stream, f_flag, get(c, stream, f_flag) & ~(ioflrtn | ioyourbuf));
			set(c, stream, f_bufsiz, 0);
			set(c, stream, f_ptr, 0);
			set(c, stream, f_base, 0);
			civ3::pop_ecx(c);
		}
	}
	c.esi = civ3::pop(c);
	return c.eax;
}

// Puts a character back into a stream that is read, or a read-write one not
// being written, giving it a buffer if it has none. At the start of the
// buffer there is room only if it is empty; a string (sscanf's) only takes
// back the character that is there. Returns the character as an unsigned
// byte, or EOF (also for an EOF character).
CIV3_CDECL(_ungetc_lk) {
	constexpr uint32_t self = civ3::entries::_ungetc_lk;
	const uint32_t ch = A(0), stream = A(1);
	civ3::push(c, c.ebx);
	c.ebx = ch;
	civ3::push(c, c.esi);
	uint32_t r = eof;
	if (ch != eof) {
		c.esi = stream;
		c.eax = get(c, stream, f_flag);
		if ((c.eax & ioread) || ((c.eax & iorw) && !(c.eax & iowrt))) {
			if (!get(c, stream, f_base)) {
				civ3::call(c, civ3__getbuf, {stream}, self + 0x2a);
				civ3::pop_ecx(c);
			}
			c.eax = get(c, stream, f_ptr);
			bool room = true;
			if (c.eax == get(c, stream, f_base)) {
				room = get(c, stream, f_cnt) == 0;
				if (room) set(c, stream, f_ptr, ++c.eax);
			}
			if (room) {
				set(c, stream, f_ptr, get(c, stream, f_ptr) - 1);
				c.eax = get(c, stream, f_ptr);
				if (!(get(c, stream, f_flag) & iostrg)) {
					rc::wr8(c.mem, c.eax, static_cast<uint8_t>(c.ebx));
				} else if (rc::rd8(c.mem, c.eax) != static_cast<uint8_t>(c.ebx)) {
					set(c, stream, f_ptr, ++c.eax);
					room = false;
				}
			}
			if (room) {
				c.eax = get(c, stream, f_flag);
				set(c, stream, f_cnt, get(c, stream, f_cnt) + 1);
				set(c, stream, f_flag, (c.eax & ~ioeof) | ioread);
				r = c.ebx & 0xFF;
			}
		}
	}
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	return r;
}

// Opens a file for fopen and _fsopen, with the share flag given, on a free
// stream: the mode's first character ('r', 'w' or 'a') and its options ('+',
// 'b', 't', 'c', 'n', 'S', 'R', 'T', 'D'), up to the first one that is not
// one of them or repeats one (or contradicts 'b' or 't', 'c' or 'n', 'S' or
// 'R'), which ends the mode without an error. The stream starts with no
// buffer and _commode's commit flag unless the mode says otherwise. Returns
// the stream, or null for another first character or if the file does not
// open; ecx holds _sopen's handle.
CIV3_CDECL(_openfile) {
	constexpr uint32_t self = civ3::entries::_openfile;
	const uint32_t filename = A(0), mode = A(1), shflag = A(2), stream = A(3);
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t scanset_at = c.ebp - 4, commodeset_at = c.ebp - 8;
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::globals::_commode); // the stream's flags
	civ3::push(c, c.edi);
	c.edi = mode;
	c.ebx = 0;
	rc::wr32(c.mem, commodeset_at, 0);
	rc::wr32(c.mem, scanset_at, 0);
	c.eax = (c.eax & 0xFFFFFF00u) | rc::rd8(c.mem, c.edi);
	bool known = true;
	switch (c.eax & 0xFF) { // ecx: the _open flags
	case 'a':
		c.ecx = o_wronly | o_creat | o_append;
		c.esi |= iowrt;
		break;
	case 'r':
		c.ecx = o_rdonly;
		c.esi |= ioread;
		break;
	case 'w':
		c.ecx = o_wronly | o_creat | o_trunc;
		c.esi |= iowrt;
		break;
	default:
		known = false;
	}
	uint32_t r = 0;
	if (known) {
		// edx: whether the options go on.
		civ3::push(c, 1);
		c.edx = civ3::pop(c);
		for (;;) {
			c.eax = (c.eax & 0xFFFFFF00u) | rc::rd8(c.mem, c.edi + 1);
			++c.edi;
			if (!(c.eax & 0xFF) || !c.edx) break;
			const int32_t option = static_cast<int8_t>(c.eax);
			// The original's switch is a chain of subtractions, which leave
			// 0 in eax for an option it knows.
			c.eax = 0;
			auto once = [&](uint32_t at) {
				if (rc::rd32(c.mem, at)) return false;
				rc::wr32(c.mem, at, 1);
				return true;
			};
			switch (option) {
			case '+':
				if (c.ecx & o_rdwr) {
					c.edx = 0;
				} else {
					c.ecx = (c.ecx & ~o_wronly) | o_rdwr;
					c.esi = (c.esi & ~(ioread | iowrt)) | iorw;
				}
				break;
			case 'b':
				if (c.ecx & (o_text | o_binary))
					c.edx = 0;
				else
					c.ecx |= o_binary;
				break;
			case 't':
				if (c.ecx & (o_text | o_binary))
					c.edx = 0;
				else
					c.ecx |= o_text;
				break;
			case 'c':
				if (once(commodeset_at))
					c.esi |= iocommit;
				else
					c.edx = 0;
				break;
			case 'n':
				if (once(commodeset_at))
					c.esi &= ~iocommit;
				else
					c.edx = 0;
				break;
			case 'S':
				if (once(scanset_at))
					c.ecx |= o_sequential;
				else
					c.edx = 0;
				break;
			case 'R':
				if (once(scanset_at))
					c.ecx |= o_random;
				else
					c.edx = 0;
				break;
			case 'T':
				c.eax = o_short_lived;
				if (c.ecx & c.eax)
					c.edx = 0;
				else
					c.ecx |= c.eax;
				break;
			case 'D':
				if (c.ecx & o_temporary)
					c.edx = 0;
				else
					c.ecx |= o_temporary;
				break;
			default:
				c.eax = static_cast<uint32_t>(option - (option > 'T' ? 't' : 'S'));
				c.edx = 0;
			}
		}
		const uint32_t fh = civ3::call(c, civ3__sopen, {filename, c.ecx, shflag, pmode_0644}, self + 0x144);
		c.ecx = fh;
		if (static_cast<int32_t>(fh) >= 0) {
			count_buffer(c);
			set(c, stream, f_flag, c.esi);
			set(c, stream, f_cnt, 0);
			set(c, stream, f_ptr, 0);
			set(c, stream, f_base, 0);
			set(c, stream, f_tmpfname, 0);
			set(c, stream, f_file, fh);
			r = stream;
		}
	}
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	c.ebx = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return r;
}
