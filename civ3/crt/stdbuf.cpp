// The C runtime's stream buffering (MSVC 6, multithreaded): filling and
// flushing a stream's buffer, allocating and freeing it, the temporary buffer
// stdout and stderr get on a console for the length of one call, ungetc's
// work, and opening a stream on a file.
//
// The FILE entries stay in guest memory (_iob, and those __piob points to
// beyond it), and their buffers in the guest heap, where the game's other
// stream functions and the state hashes see them. These run under fread,
// fwrite, fgets and fclose, called from game code whose frames are around
// them: they leave below the stack only what later code reads of the
// original's frames (tools/recomp/data/kept.json), and call at the
// original's depths with the registers that their callees save there (the
// low-level I/O's, and _lock's ebp) as the original holds them. None of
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

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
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
// no memory, which makes it unbuffered. Returns the buffer.
CIV3_CDECL(_getbuf) {
	const uint32_t stream = A(0);
	// Counted as a stream that may need flushing at exit, even when the
	// allocation fails.
	count_buffer(c);
	const uint32_t buffer = civ3::call(c, civ3_malloc, {internal_bufsiz});
	set(c, stream, f_base, buffer);
	if (buffer) {
		set(c, stream, f_flag, get(c, stream, f_flag) | iomybuf);
		set(c, stream, f_bufsiz, internal_bufsiz);
	} else {
		set(c, stream, f_flag, get(c, stream, f_flag) | ionbf);
		set(c, stream, f_base, stream + f_charbuf);
		set(c, stream, f_bufsiz, charbuf_size);
	}
	const uint32_t base = get(c, stream, f_base);
	set(c, stream, f_cnt, 0);
	set(c, stream, f_ptr, base);
	return base;
}

// Frees the buffer of a stream in use that allocated its own, and forgets it.
// Returns 0 then, or else the stream's flags, as the original leaves them in
// eax.
CIV3_CDECL(_freebuf) {
	const uint32_t stream = A(0);
	const uint32_t flags = get(c, stream, f_flag);
	if (!(flags & inuse) || !(flags & iomybuf)) return flags;
	// The original saves esi and holds the stream in it, which free saves.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	civ3::call_at(c, 4, civ3_free, {get(c, stream, f_base)});
	set(c, stream, f_flag, get(c, stream, f_flag) & ~(iomybuf | iosetvbuf));
	set(c, stream, f_ptr, 0);
	set(c, stream, f_base, 0);
	set(c, stream, f_cnt, 0);
	return 0;
}

// Writes out what a stream being written holds in its buffer, and empties it.
// A read-write stream whose buffer is written out is neither read nor written
// afterwards, so that the next call may do either. Returns 0, or -1 if the
// write fell short, which also sets the error flag.
CIV3_CDECL(_flush) {
	const uint32_t stream = A(0);
	uint32_t r = 0;
	const uint32_t flags = get(c, stream, f_flag);
	if ((flags & (ioread | iowrt)) == iowrt && (flags & (iomybuf | ioyourbuf))) {
		const uint32_t base = get(c, stream, f_base);
		const uint32_t n = get(c, stream, f_ptr) - base;
		if (static_cast<int32_t>(n) > 0) {
			// The original saves three registers.
			if (civ3::call_at(c, 0xc, civ3__write, {get(c, stream, f_file), base, n}) == n) {
				if (get(c, stream, f_flag) & iorw) set(c, stream, f_flag, get(c, stream, f_flag) & ~iowrt);
			} else {
				set(c, stream, f_flag, get(c, stream, f_flag) | ioerr);
				r = 0xFFFFFFFFu;
			}
		}
	}
	set(c, stream, f_cnt, 0);
	set(c, stream, f_ptr, get(c, stream, f_base));
	return r;
}

// Fills a stream's buffer and returns its first byte, or EOF at the end of
// the file or on an error, which set the stream's EOF or error flag. A
// stream being written cannot be read (that sets the error flag), nor a
// string or a stream not in use. A stream that is only read, of a handle
// whose last read stopped at a ^Z in text mode (FEOFLAG), gets _IOCTRLZ.
CIV3_CDECL(_filbuf) {
	const uint32_t stream = A(0);
	const uint32_t flags = get(c, stream, f_flag);
	if (!(flags & inuse) || (flags & iostrg)) return eof;
	if (flags & iowrt) {
		set(c, stream, f_flag, flags | ioerr);
		return eof;
	}
	set(c, stream, f_flag, flags | ioread);
	// The original saves esi and holds the stream in it.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	if (!(flags & anybuf))
		civ3::call_at(c, 4, civ3__getbuf, {stream});
	else
		set(c, stream, f_ptr, get(c, stream, f_base));
	const uint32_t n =
		civ3::call_at(c, 4, civ3__read, {get(c, stream, f_file), get(c, stream, f_base), get(c, stream, f_bufsiz)});
	set(c, stream, f_cnt, n);
	if (n == 0 || n == 0xFFFFFFFFu) {
		set(c, stream, f_flag, get(c, stream, f_flag) | (n ? ioerr : ioeof));
		set(c, stream, f_cnt, 0);
		return eof;
	}
	const uint32_t now = get(c, stream, f_flag);
	if (!(now & (iowrt | iorw))) {
		// _osfile_safe: a stream without a handle reads __badioinfo's flags
		// (FTEXT only).
		const uint32_t fh = get(c, stream, f_file);
		const uint32_t info = fh != no_handle ? ioinfo_block(c, fh) + (fh & 31) * ioinfo_size : civ3::globals::__badioinfo;
		if ((rc::rd8(c.mem, info + ioinfo_osfile) & (ftext | feoflag)) == (ftext | feoflag))
			set(c, stream, f_flag, now | ioctrlz);
	}
	// A relic of a runtime whose buffers were smaller: it enlarges the size
	// without the buffer, but nothing in this one makes a buffer of
	// _SMALL_BUFSIZ that it owns.
	if (get(c, stream, f_bufsiz) == small_bufsiz) {
		const uint32_t f = get(c, stream, f_flag);
		if ((f & iomybuf) && !(f & iosetvbuf)) set(c, stream, f_bufsiz, internal_bufsiz);
	}
	const uint32_t ptr = get(c, stream, f_ptr);
	set(c, stream, f_cnt, n - 1);
	const uint8_t ch = rc::rd8(c.mem, ptr);
	set(c, stream, f_ptr, ptr + 1);
	return ch;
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
	const uint32_t ch_at = c.esp + 4, written_at = c.esp + 8;
	const uint32_t stream = A(1);
	// The original saves ebp, ebx and esi, then edi.
	constexpr uint32_t depth = 0xc, inner = depth + 4;
	uint32_t flags = get(c, stream, f_flag);
	const uint32_t fh = get(c, stream, f_file);
	bool writable = (flags & (iowrt | iorw)) && !(flags & iostrg);
	if (writable && (flags & ioread)) {
		set(c, stream, f_cnt, 0);
		writable = flags & ioeof;
		if (writable) {
			set(c, stream, f_ptr, get(c, stream, f_base));
			flags &= ~ioread;
			set(c, stream, f_flag, flags);
		}
	}
	if (!writable) {
		set(c, stream, f_flag, flags | ioerr);
		return eof;
	}
	flags = get(c, stream, f_flag);
	set(c, stream, f_cnt, 0);
	rc::wr32(c.mem, written_at, 0);
	flags = (flags & ~ioeof) | iowrt;
	set(c, stream, f_flag, flags);
	// The original holds its frame pointer in ebp, which _lock saves, the
	// handle in ebx, which the heap saves, and the bytes it writes in edi,
	// which the I/O functions save.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), ebx(c, &rc::Cpu::ebx, fh);
	if (!(flags & anybuf)) {
		const bool console = (stream == stdout_stream() || stream == stderr_stream()) &&
		                     civ3::call_at(c, depth, civ3__isatty, {fh}) != 0;
		if (!console) civ3::call_at(c, depth, civ3__getbuf, {stream});
	}
	uint32_t n;
	if (get(c, stream, f_flag) & (iomybuf | ioyourbuf)) {
		const uint32_t base = get(c, stream, f_base);
		n = get(c, stream, f_ptr) - base;
		const civ3::Holding edi(c, &rc::Cpu::edi, n);
		set(c, stream, f_ptr, base + 1);
		set(c, stream, f_cnt, get(c, stream, f_bufsiz) - 1);
		if (static_cast<int32_t>(n) > 0) {
			rc::wr32(c.mem, written_at, civ3::call_at(c, inner, civ3__write, {fh, base, n}));
		} else {
			// _osfile_safe, as in _filbuf.
			const uint32_t info =
				fh != no_handle ? ioinfo_block(c, fh) + (fh & 31) * ioinfo_size : civ3::globals::__badioinfo;
			if (rc::rd8(c.mem, info + ioinfo_osfile) & fappend) civ3::call_at(c, inner, civ3__lseek, {fh, 0, seek_end});
		}
		rc::wr8(c.mem, get(c, stream, f_base), rc::rd8(c.mem, ch_at));
	} else {
		n = 1;
		const civ3::Holding edi(c, &rc::Cpu::edi, n);
		rc::wr32(c.mem, written_at, civ3::call_at(c, inner, civ3__write, {fh, ch_at, n}));
	}
	if (rd32(c, written_at) != n) {
		set(c, stream, f_flag, get(c, stream, f_flag) | ioerr);
		return eof;
	}
	return rd32(c, ch_at) & 0xFF;
}

// Before printf and the like write to stdout or stderr on a console, which
// have no buffer of their own (_flsbuf), lends them one of the two buffers
// in _stdbuf, allocated on first use, or the two bytes of _charbuf if there
// is no memory, until _ftbuf takes it back (_IOFLRTN). Returns 1 if it lent
// one, else 0. The count of buffers (_cflush) goes up for a console's stdout
// or stderr even when the stream has a buffer already.
CIV3_CDECL(_stbuf) {
	const uint32_t stream = A(0);
	// The original saves esi, then ebx and edi.
	if (!civ3::call_at(c, 4, civ3__isatty, {get(c, stream, f_file)})) return 0;
	if (stream != stdout_stream() && stream != stderr_stream()) return 0;
	const uint32_t slot = civ3::globals::_stdbuf + (stream == stdout_stream() ? 0 : 4);
	count_buffer(c);
	if (get(c, stream, f_flag) & anybuf) return 0;
	uint32_t buffer = rd32(c, slot);
	if (!buffer) {
		// The original holds the size in ebx and the slot in edi, which the
		// heap saves.
		const civ3::Holding ebx(c, &rc::Cpu::ebx, internal_bufsiz), edi(c, &rc::Cpu::edi, slot);
		buffer = civ3::call_at(c, 0xc, civ3_malloc, {internal_bufsiz});
		rc::wr32(c.mem, slot, buffer);
	}
	if (buffer) {
		// Read again from the slot, as the original does.
		buffer = rd32(c, slot);
		set(c, stream, f_bufsiz, internal_bufsiz);
		set(c, stream, f_base, buffer);
		set(c, stream, f_ptr, buffer);
		set(c, stream, f_cnt, internal_bufsiz);
	} else {
		set(c, stream, f_base, stream + f_charbuf);
		set(c, stream, f_ptr, stream + f_charbuf);
		set(c, stream, f_bufsiz, charbuf_size);
		set(c, stream, f_cnt, charbuf_size);
	}
	set(c, stream, f_flag, get(c, stream, f_flag) | ioflrtn | ioyourbuf | iowrt);
	return 1;
}

// After the call _stbuf lent a buffer for (flag is its result), writes the
// buffer out and takes it back. Returns _flush's result then, and otherwise
// leaves eax as it was.
CIV3_CDECL(_ftbuf) {
	const uint32_t flag = A(0), stream = A(1);
	if (!flag || !(get(c, stream, f_flag) & ioflrtn)) return c.eax;
	// The original saves esi first.
	const uint32_t r = civ3::call_at(c, 4, civ3__flush, {stream});
	set(c, stream, f_flag, get(c, stream, f_flag) & ~(ioflrtn | ioyourbuf));
	set(c, stream, f_bufsiz, 0);
	set(c, stream, f_ptr, 0);
	set(c, stream, f_base, 0);
	return r;
}

// Puts a character back into a stream that is read, or a read-write one not
// being written, giving it a buffer if it has none. At the start of the
// buffer there is room only if it is empty; a string (sscanf's) only takes
// back the character that is there. Returns the character as an unsigned
// byte, or EOF (also for an EOF character).
CIV3_CDECL(_ungetc_lk) {
	const uint32_t ch = A(0), stream = A(1);
	if (ch == eof) return eof;
	const uint32_t flags = get(c, stream, f_flag);
	if (!(flags & ioread) && (!(flags & iorw) || (flags & iowrt))) return eof;
	// The original saves ebx and esi, and holds the character in ebx, which
	// the heap saves.
	if (!get(c, stream, f_base)) {
		const civ3::Holding ebx(c, &rc::Cpu::ebx, ch);
		civ3::call_at(c, 8, civ3__getbuf, {stream});
	}
	const uint32_t ptr = get(c, stream, f_ptr);
	if (ptr == get(c, stream, f_base)) {
		if (get(c, stream, f_cnt)) return eof;
		set(c, stream, f_ptr, ptr + 1);
	}
	set(c, stream, f_ptr, get(c, stream, f_ptr) - 1);
	const uint32_t at = get(c, stream, f_ptr);
	if (!(get(c, stream, f_flag) & iostrg)) {
		rc::wr8(c.mem, at, static_cast<uint8_t>(ch));
	} else if (rc::rd8(c.mem, at) != static_cast<uint8_t>(ch)) {
		set(c, stream, f_ptr, at + 1);
		return eof;
	}
	const uint32_t now = get(c, stream, f_flag);
	set(c, stream, f_cnt, get(c, stream, f_cnt) + 1);
	set(c, stream, f_flag, (now & ~ioeof) | ioread);
	return ch & 0xFF;
}

// Opens a file for fopen and _fsopen, with the share flag given, on a free
// stream: the mode's first character ('r', 'w' or 'a') and its options ('+',
// 'b', 't', 'c', 'n', 'S', 'R', 'T', 'D'), up to the first one that is not
// one of them or repeats one (or contradicts 'b' or 't', 'c' or 'n', 'S' or
// 'R'), which ends the mode without an error. The stream starts with no
// buffer and _commode's commit flag unless the mode says otherwise. Returns
// the stream, or null for another first character or if the file does not
// open.
CIV3_CDECL(_openfile) {
	constexpr uint32_t self = civ3::entries::_openfile;
	const uint32_t filename = A(0), mode = A(1), shflag = A(2), stream = A(3);
	uint32_t streamflag = rd32(c, civ3::globals::_commode), oflag;
	switch (rc::rd8(c.mem, mode)) {
	case 'a':
		oflag = o_wronly | o_creat | o_append;
		streamflag |= iowrt;
		break;
	case 'r':
		oflag = o_rdonly;
		streamflag |= ioread;
		break;
	case 'w':
		oflag = o_wronly | o_creat | o_trunc;
		streamflag |= iowrt;
		break;
	default:
		return 0;
	}
	bool commodeset = false, scanset = false;
	uint32_t at = mode + 1;
	for (bool more = true; more; ++at) {
		const uint8_t option = rc::rd8(c.mem, at);
		if (!option) break;
		switch (option) {
		case '+':
			if (oflag & o_rdwr) {
				more = false;
			} else {
				oflag = (oflag & ~o_wronly) | o_rdwr;
				streamflag = (streamflag & ~(ioread | iowrt)) | iorw;
			}
			break;
		case 'b':
		case 't':
			if (oflag & (o_text | o_binary))
				more = false;
			else
				oflag |= option == 'b' ? o_binary : o_text;
			break;
		case 'c':
		case 'n':
			if (commodeset) {
				more = false;
			} else {
				commodeset = true;
				streamflag = option == 'c' ? streamflag | iocommit : streamflag & ~iocommit;
			}
			break;
		case 'S':
		case 'R':
			if (scanset) {
				more = false;
			} else {
				scanset = true;
				oflag |= option == 'S' ? o_sequential : o_random;
			}
			break;
		case 'T':
			if (oflag & o_short_lived)
				more = false;
			else
				oflag |= o_short_lived;
			break;
		case 'D':
			if (oflag & o_temporary)
				more = false;
			else
				oflag |= o_temporary;
			break;
		default:
			more = false;
		}
	}
	// The original's frame: ebp, two locals and three saved registers, which
	// hold 0, the stream's flags and where the mode ended, as _sopen saves
	// them. Later code reads _sopen's arguments and return address.
	const civ3::Holding ebx(c, &rc::Cpu::ebx, 0), esi(c, &rc::Cpu::esi, streamflag), edi(c, &rc::Cpu::edi, at);
	const uint32_t fh = civ3::call_at(c, 0x18, civ3__sopen, {filename, oflag, shflag, pmode_0644}, self + 0x144);
	if (static_cast<int32_t>(fh) < 0) return 0;
	count_buffer(c);
	set(c, stream, f_flag, streamflag);
	set(c, stream, f_cnt, 0);
	set(c, stream, f_ptr, 0);
	set(c, stream, f_base, 0);
	set(c, stream, f_tmpfname, 0);
	set(c, stream, f_file, fh);
	return stream;
}
