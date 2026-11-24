#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t biq_record_destruct(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::biq_record_destruct, biq_record_destruct);
