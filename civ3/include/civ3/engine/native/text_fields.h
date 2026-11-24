#pragma once

#include "civ3/engine/files.h"

namespace civ3::engine {

gaddr<char> text_buffer_check_ptr(rc::Cpu& c, StringPool pool, gaddr<const char> text);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::text_buffer_check_ptr, text_buffer_check_ptr);
