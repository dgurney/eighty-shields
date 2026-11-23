// The scenario's version as the section readers compare it: `major + minor *
// 0.01f`, compared with float constants, unrounded or after storing it as a
// float.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

#include <bit>

namespace civ3::biq {

class Version {
public:
	// Minor (as an unsigned dword) * 0.01f + major (signed).
	explicit Version(const Scenario& s)
	    : unrounded_(static_cast<double>(static_cast<int64_t>(s.version().minor().get())) * static_cast<double>(0.01f) +
	                 static_cast<double>(static_cast<int32_t>(s.version().major().get()))),
	      rounded_(static_cast<float>(unrounded_)) {}

	// The version a caller computed, as a float at `slot` (GAME's reader's
	// argument).
	Version(const rc::Cpu& c, uint32_t slot)
	    : unrounded_(static_cast<double>(civ3::load<float>(c.mem, slot))),
	      rounded_(civ3::load<float>(c.mem, slot)) {}

	// The float's bits, as the readers pass them on.
	uint32_t bits() const { return std::bit_cast<uint32_t>(rounded_); }

	// Plain comparisons match the original's `test ah, 5; jp` (<) and
	// `test ah, 0x41; jp` (<=) for both ordered values and NaN.
	bool below(float limit) const { return static_cast<double>(rounded_) < static_cast<double>(limit); }
	bool at_most(float limit) const { return static_cast<double>(rounded_) <= static_cast<double>(limit); }
	bool unrounded_below(float limit) const { return unrounded_ < static_cast<double>(limit); }
	bool unrounded_at_most(float limit) const { return unrounded_ <= static_cast<double>(limit); }

private:
	double unrounded_;
	float rounded_;
};

} // namespace civ3::biq
