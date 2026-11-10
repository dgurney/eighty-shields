// The shadow check's known differences (civ3/state/shadow.cpp): a call
// whose only differences are bytes of these is "same but for known
// differences". Each entry is as narrow as its evidence: the departures
// (docs/re/departures.md) by title, with the addresses that decide them.

#include "shadow_known.h"

namespace civ3::shadow {

namespace {

constexpr Known table[] = {
	{"city_set_up", Reg::ecx, 0x36c, 4,
	 "the city's teleports this turn, which neither the original's constructors nor its set-up (0x004ae2a0) set "
	 "before the first upkeep clears them (0x004be999), and the rewrite's set-up sets to 0 (docs/re/departures.md, "
	 "\"A new city's teleports\")"},
	{"civilopedia_section_construct", Reg::ecx, 0x134, 4,
	 "a head's chosen row, which the original's constructor (0x004d5c30) leaves as the heap had it and the "
	 "rewrite's sets to none, -1 (docs/re/departures.md, \"A section's head's chosen row\")"},
};

} // namespace

std::span<const Known> known() { return table; }

} // namespace civ3::shadow
