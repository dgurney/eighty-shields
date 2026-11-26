// The file slots passed to the original C runtime's stream entry points.
#pragma once

#include "civ3/crt/runtime.h"

namespace civ3 {

// A stream, the C runtime's FILE, which the game holds as its handle on the
// platform's stream (civ3/crt/streams.cpp): the game reads _flag's end of
// the file and _file, and of the buffer's fields printf's and scanf's
// formatting read _cnt and _ptr.
struct CrtFileLayout {
	gaddr<uint8_t> next;               // 0x00, the buffer's next byte (MSVC's _ptr)
	int32_t cnt;                       // 0x04, and the bytes left from it
	gaddr<uint8_t> base;               // 0x08, the buffer
	uint32_t flag;                     // 0x0c
	uint32_t file;                     // 0x10, the stream's handle
	uint32_t charbuf;                  // 0x14
	uint32_t bufsiz;                   // 0x18
	uint32_t tmpfname;                 // 0x1c
};
static_assert(offsetof(CrtFileLayout, flag) == 0x0c);
static_assert(offsetof(CrtFileLayout, file) == 0x10);
static_assert(offsetof(CrtFileLayout, tmpfname) == 0x1c);
static_assert(sizeof(CrtFileLayout) == 0x20);

struct CrtFile : View<CrtFile, CrtFileLayout> {
	using View::View;
	CIV3_FIELDS(next, cnt, base, flag, file, charbuf, bufsiz, tmpfname)

	// _flag's bits: _IOREAD, _IOWRT and _IORW, how the stream is open;
	// _IOEOF, a read has reached the end of the file; _IOERR, a read or a
	// write failed.
	static constexpr uint32_t read = 0x1, write = 0x2, eof = 0x10, error = 0x20, update = 0x80;
};

namespace crt {

// The stream's byte operations and the runtime's standard-stream locks.
uint32_t _filbuf(rc::Cpu& c, CrtFile file);
uint32_t _flsbuf(rc::Cpu& c, uint32_t byte, CrtFile file);
uint32_t _ungetc_lk(rc::Cpu& c, uint32_t byte, CrtFile file);
uint32_t _filelength(rc::Cpu& c, uint32_t handle);

} // namespace crt

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::crt::_filbuf, _filbuf);
CIV3_NATIVE(cdecl, civ3::crt::_flsbuf, _flsbuf);
CIV3_NATIVE(cdecl, civ3::crt::_ungetc_lk, _ungetc_lk);
CIV3_NATIVE(cdecl, civ3::crt::_filelength, _filelength);
