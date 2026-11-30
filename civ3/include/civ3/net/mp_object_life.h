// The network object's life (globals::mp_object, civ3/include/civ3/net/
// mp_object.h): its static object's construction and end, its destructors,
// its record's read and the reset of a new game.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"

namespace civ3::net {

// (0x00468100, mp_object_construct) The DataIO "PEER" with the steps'
// fields as its block (0x20 to 0x37), the held messages' list, the
// attacks' and the pending deal's lists empty, the clock's fields clear
// but 0x2c, -1, and no block at 0x2164.
MpObject* construct(MpObject* self);
// (0x004680d0, mp_object_init) The static object's construction, with its
// end (mp_object_end) registered with atexit; returns atexit's result.
int32_t init();
// (0x004680f0, mp_object_end) The static object's destructor.
void end();

} // namespace civ3::net

