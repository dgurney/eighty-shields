#pragma once

#include "civ3/guest/jgl_override.h"
#include "civ3/guest/native.h"

namespace jgl::crt {
civ3::gaddr<void> malloc(uint32_t size);
civ3::gaddr<void> operator_new(uint32_t size);
uint32_t free(civ3::gaddr<void> block);
uint32_t operator_delete(civ3::gaddr<void> block);
[[noreturn]] void exit(uint32_t status);

} // namespace jgl::crt

