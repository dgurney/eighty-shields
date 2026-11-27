// The popup of a Direct IP session's join (the global mp_connecting, which
// the static initialiser 0x0047aae0 constructs): a form, its place and the
// connect's state, as far as the join (mp_connect_direct, civ3/net/connect.cpp)
// reads and writes it. Its drawing and its poll are the lobby's (#283).
#pragma once

#include "civ3/ui/mp_joining.h"

namespace civ3::net {

// (0x0047aea0, mp_connect_direct) The session at `address` joined as `name`
// (the records emptied first), "IP is <address>, name is <name>" appended to
// IPLogfile.txt, and the popup run until the connect ends it. The line is
// made in 0x100 bytes of the original's frame, right below its return address
// (its sprintf at 0x0047af15), which an address and a name of 239 characters
// or more together overrun, the original then returning to an address of the
// line's text; the rewrite's frame is as deep as such a line
// (docs/re/departures.md, "The Direct IP log line past its frame"). Where it
// did not connect and nobody cancelled, the connect cancelled and the join
// tried again, on the other port, until one of them; the connect cancelled
// after a cancel too. Whether it connected.
uint8_t connect_direct(rc::Cpu& c, MpJoining self, gaddr<const char> name, gaddr<const char> address);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::connect_direct, mp_connect_direct);
