#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

void deferred_deletions_flush(rc::Cpu& c);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::deferred_deletions_flush, deferred_deletions_flush);
