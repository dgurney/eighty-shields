#pragma once

#include "civ3/guest/native.h"

uint32_t cpu_info(rc::Cpu& c, uint32_t flags, civ3::gaddr<void> result);

CIV3_NATIVE(cdecl, cpu_info, cpu_info);
