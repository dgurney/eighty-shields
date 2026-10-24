// The C runtime's low-level I/O on handles (civ3/crt/lowio.cpp), as native
// functions (civ3/native.h) with MSVC 6's C signatures: what the streams
// above them and the runtime's other functions call. A handle is an index
// of the runtime's handle table (__pioinfo), whose entries hold the
// platform's files (platform/file.h); -1 is a failure, with errno set.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3::crt {

int32_t _sopen(rc::Cpu& c, gaddr<const char> path, int32_t oflag, int32_t shflag, int32_t pmode);
int32_t _close_lk(rc::Cpu& c, int32_t fh);
int32_t _lseek_lk(rc::Cpu& c, int32_t fh, int32_t offset, int32_t origin);
int32_t _read_lk(rc::Cpu& c, int32_t fh, gaddr<void> buffer, uint32_t count);
int32_t _write_lk(rc::Cpu& c, int32_t fh, gaddr<const void> buffer, uint32_t count);
int32_t _chsize_lk(rc::Cpu& c, int32_t fh, int32_t size);
int32_t _commit(rc::Cpu& c, int32_t fh);

} // namespace civ3::crt

CIV3_NATIVE(cdecl, civ3::crt::_sopen, _sopen);
CIV3_NATIVE(cdecl, civ3::crt::_close_lk, _close_lk);
CIV3_NATIVE(cdecl, civ3::crt::_lseek_lk, _lseek_lk);
CIV3_NATIVE(cdecl, civ3::crt::_read_lk, _read_lk);
CIV3_NATIVE(cdecl, civ3::crt::_write_lk, _write_lk);
CIV3_NATIVE(cdecl, civ3::crt::_chsize_lk, _chsize_lk);
CIV3_NATIVE(cdecl, civ3::crt::_commit, _commit);
