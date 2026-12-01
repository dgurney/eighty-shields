// The network object's life (globals::mp_object, civ3/include/civ3/net/
// mp_object.h): its static object's construction and end, its destructors,
// its record's read and the reset of a new game.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/by_value.h"
#include "civ3/net/mp_object.h"

namespace civ3::net {

// (0x004680d0, mp_object_init) The static object's construction, with its
// end (mp_object_end) registered with atexit; returns atexit's result.
int32_t init();
// (0x004680f0, mp_object_end) The static object's destructor.
void end();

} // namespace civ3::net

