// The shadow check's entry (civ3/state/shadow.cpp), which a shadow build's
// hand-written functions go through (civ3/guest/override.h, CIV3_SHADOW_RUN).
#pragma once

#include "rc/guest.h"

namespace civ3::shadow {

struct Counts;

// What the check has made of a function, for its calls to find without a
// look-up by name: set at its first call.
struct Site {
	bool resolved = false;
	Counts* entry = nullptr; // null where it is not shadowed
};

// `name` is one function's of all the modules (the recompiler refuses a name
// of jgl.dll's that the exe's overrides.toml has too).
void run(::rc::Cpu& c, Site& site, const char* name, ::rc::HostFn hand_written);

} // namespace civ3::shadow
