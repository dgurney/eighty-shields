// The scenario's version as the section readers compare it (docs/re/bic.md,
// "The readers"): `major + minor * 0.01f` on the x87, which they compare
// with float constants, one test per older version they set up records
// for, unrounded or after storing it as a float. The code goes
// through the x87 model as the original's instructions do, so that its
// registers and status word end as the original's; the releases test the
// status word in other ways, which differ only for a NaN.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/override.h"

namespace civ3::biq {

class Version {
public:
	// `fild qword` of the minor version (as an unsigned dword), `fmul` by
	// 0.01f and `fiadd` of the major (signed): the version on the x87 stack.
	Version(rc::Cpu& c, const Scenario& s) : c_(c) {
		rc::fpush(c, static_cast<double>(static_cast<int64_t>(s.version().minor().get())));
		rc::farith(c, 0, static_cast<double>(0.01f), '*', false);
		rc::farith(c, 0, static_cast<double>(static_cast<int32_t>(s.version().major().get())), '+', false);
	}

	// The version a caller computed, as a float at `slot` (GAME's reader's
	// argument).
	Version(rc::Cpu& c, uint32_t slot) : c_(c), slot_(slot) {}

	// `fst` to `slot`: the float that `below` and `at_most` load, with the
	// unrounded version left on the stack.
	void keep(uint32_t slot) {
		rc::Cpu& c = c_;
		slot_ = slot;
		rc::wrf32(c.mem, slot, static_cast<float>(FST(0)));
	}

	// `fstp` to `slot`.
	void store(uint32_t slot) {
		keep(slot);
		rc::fpop(c_);
	}

	// The float's bits, as the readers pass them on.
	uint32_t bits() const { return rc::rd32(c_.mem, slot_); }

	// `fld` of the float, `fcomp` with `limit` and `fnstsw ax`, which puts
	// the status word in eax's low half: whether the version is below it.
	// Steam tests it with `test ah, 1; je` and GOG with `test ah, 5; jp`,
	// which differ only for an unordered comparison: the version is made
	// of two integers, never a NaN.
	bool below(uint32_t& eax, float limit) const {
		rc::fpush(c_, rc::ldf32(c_.mem, slot_));
		return unrounded_below(eax, limit);
	}

	// The same with `test ah, 0x41` (Steam's `je`, GOG's `jp`, the same
	// for a version): whether the version is at most `limit`.
	bool at_most(uint32_t& eax, float limit) const {
		rc::fpush(c_, rc::ldf32(c_.mem, slot_));
		return unrounded_at_most(eax, limit);
	}

	// The tests of the unrounded version on the stack, which their `fcomp`
	// pops.
	bool unrounded_below(uint32_t& eax, float limit) const {
		const uint8_t ah = compare(eax, limit);
		return (ah & c0) != 0;
	}
	bool unrounded_at_most(uint32_t& eax, float limit) const {
		const uint8_t ah = compare(eax, limit);
		return (ah & (c0 | c3)) != 0;
	}

private:
	// The condition codes in the status word's high byte.
	static constexpr uint8_t c0 = 0x01, c3 = 0x40;

	uint8_t compare(uint32_t& eax, float limit) const {
		rc::Cpu& c = c_;
		rc::fcom(c, FST(0), static_cast<double>(limit));
		rc::fpop(c);
		const uint16_t sw = rc::fsw(c);
		eax = (eax & 0xFFFF0000u) | sw;
		return static_cast<uint8_t>(sw >> 8);
	}

	rc::Cpu& c_;
	uint32_t slot_ = 0;
};

} // namespace civ3::biq
