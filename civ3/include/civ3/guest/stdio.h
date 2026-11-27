// The file slots passed to the original C runtime's stream entry points.
#pragma once

#include "civ3/crt/runtime.h"

namespace civ3 {

// MSVC 6 FILE handle layout used by the CRT stream wrappers and formatters.
struct CrtFileLayout {
	gaddr<uint8_t> next;               // 0x00 (_ptr)
	int32_t cnt;                       // 0x04
	gaddr<uint8_t> base;               // 0x08
	uint32_t flag;                     // 0x0c
	uint32_t file;                     // 0x10
	uint32_t charbuf;                  // 0x14
	uint32_t bufsiz;                   // 0x18
	uint32_t tmpfname;                 // 0x1c
};
struct CrtFile : View<CrtFile, CrtFileLayout> {
	using View::View;
	CIV3_FIELDS(next, cnt, base, flag, file, charbuf, bufsiz, tmpfname)

	// MSVC FILE::_flag bits (_IOREAD, _IOWRT, _IOEOF, _IOERR, _IORW).
	static constexpr uint32_t read = 0x1, write = 0x2, eof = 0x10, error = 0x20, update = 0x80;
};

namespace crt {

uint32_t _filbuf(CrtFile file);
uint32_t _flsbuf(uint32_t byte, CrtFile file);
uint32_t _ungetc_lk(uint32_t byte, CrtFile file);
uint32_t _filelength(uint32_t handle);

} // namespace crt

} // namespace civ3
