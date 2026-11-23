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
MpObject construct(rc::Cpu& c, MpObject self);
// (0x00468210, mp_object_destruct) The block at 0x2164 freed, the pending
// deal's and the attacks' lists' nodes deleted, the held messages' list's
// end and the DataIO's.
void destruct(rc::Cpu& c, MpObject self);
// (0x004681f0, mp_object_delete) The destructor, then the object freed
// where bit 0 of `flags` says so; the vtable's slot 0.
MpObject delete_object(rc::Cpu& c, MpObject self, uint32_t flags);
// (0x004695d0, mp_object_read) The record read as DataIO's read reads it,
// with a game of type 2 turned to type 0; its result is the read's.
int32_t read(rc::Cpu& c, MpObject self, gaddr<CrtFile> file);
// (0x00468330, mp_reset) The object made ready for a new game: its steps,
// clocks, pauses, replies, marks, meetings, the pending deal, the
// abandonments and both queues cleared, the held messages forgotten and the
// turn's interval worked out anew.
void reset(rc::Cpu& c, MpObject self);
// (0x004680d0, mp_object_init) The static object's construction, with its
// end (mp_object_end) registered with atexit; returns atexit's result.
int32_t init(rc::Cpu& c);
// (0x004680f0, mp_object_end) The static object's destructor.
void end(rc::Cpu& c);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::construct, mp_object_construct);
CIV3_NATIVE(thiscall, civ3::net::destruct, mp_object_destruct);
CIV3_NATIVE(thiscall, civ3::net::delete_object, mp_object_delete);
CIV3_NATIVE(thiscall, civ3::net::read, mp_object_read);
CIV3_NATIVE(thiscall, civ3::net::reset, mp_reset);
CIV3_NATIVE(cdecl, civ3::net::init, mp_object_init);
CIV3_NATIVE(cdecl, civ3::net::end, mp_object_end);
