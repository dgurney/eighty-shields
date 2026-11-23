#pragma once

#include "civ3/guest/jgl_override.h"
#include "civ3/guest/native.h"

namespace jgl::crt {
civ3::gaddr<void> malloc(rc::Cpu& c, uint32_t size);
civ3::gaddr<void> operator_new(rc::Cpu& c, uint32_t size);
uint32_t free(rc::Cpu& c, civ3::gaddr<void> block);
uint32_t operator_delete(rc::Cpu& c, civ3::gaddr<void> block);
[[noreturn]] void exit(rc::Cpu& c, uint32_t status);

} // namespace jgl::crt

JGL_NATIVE(cdecl, jgl::crt::exit, crt_exit);

JGL_NATIVE(cdecl, jgl::crt::malloc, crt_malloc);
JGL_NATIVE(cdecl, jgl::crt::operator_new, crt_operator_new);
JGL_NATIVE(cdecl, jgl::crt::free, crt_free);
JGL_NATIVE(cdecl, jgl::crt::operator_delete, crt_operator_delete);
