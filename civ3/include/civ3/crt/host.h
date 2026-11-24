// The host owns process lifetime and the CRT's internal locks.
#pragma once

#include "civ3/guest/code.h"

namespace civ3::crt {

int32_t atexit(rc::Cpu& c, Code<void()> callback);
[[noreturn]] void exit(rc::Cpu& c, uint32_t status);
uint32_t _lock(rc::Cpu& c, uint32_t index);
uint32_t _unlock(rc::Cpu& c, uint32_t index);

} // namespace civ3::crt

CIV3_NATIVE(cdecl, civ3::crt::atexit, atexit);
CIV3_NATIVE(cdecl, civ3::crt::exit, exit);
CIV3_NATIVE(cdecl, civ3::crt::_lock, _lock);
CIV3_NATIVE(cdecl, civ3::crt::_unlock, _unlock);
