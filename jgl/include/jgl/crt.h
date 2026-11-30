#pragma once

#include "civ3/guest/jgl_override.h"
#include "civ3/guest/native.h"

namespace jgl::crt {
void* malloc(uint32_t size);
void* operator_new(uint32_t size);
uint32_t free(void* block);
uint32_t operator_delete(void* block);
[[noreturn]] void exit(uint32_t status);

} // namespace jgl::crt

