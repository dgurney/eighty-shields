// The scenario's version as the section readers compare it (docs/re/bic.md,
// "PRTO, TERR and GOOD"): `major + minor * 0.01f` on the x87, stored as a
// float, which they load and compare with float constants, one test per
// older version they set up records for. The code goes through the x87
// model as the original's instructions do, so that its registers and status
// word end as the original's; the releases test the status word in other
// ways, which differ only for a NaN.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/override.h"

namespace civ3::biq {

class Version {
public:
	// `fild qword` of the minor version (as an unsigned dword), `fmul` by
	// 0.01f, `fiadd` of the major (signed), and `fstp` of the float to
	// `slot`; with `keep`, `fst`, which leaves the unrounded sum on the
	// stack for at_most.
	Version(rc::Cpu& c, const Scenario& s, uint32_t slot, bool keep = false) : c_(c), slot_(slot) {
		rc::fpush(c, static_cast<double>(static_cast<int64_t>(s.version().minor().get())));
		rc::farith(c, 0, static_cast<double>(0.01f), '*', false);
		rc::farith(c, 0, static_cast<double>(static_cast<int32_t>(s.version().major().get())), '+', false);
		rc::wrf32(c.mem, slot, static_cast<float>(FST(0)));
		if (!keep) rc::fpop(c);
	}

	// The float's bits, as the readers pass them on.
	uint32_t bits() const { return rc::rd32(c_.mem, slot_); }

	// `fld` of the float, `fcomp` with `limit` and `fnstsw ax`, which puts
	// the status word in eax's low half: whether the version is below it,
	// as Steam's `test ah, 1; je` and GOG's `test ah, 5; jp` read it.
	bool below(uint32_t& eax, float limit) const {
		rc::fpush(c_, rc::ldf32(c_.mem, slot_));
		const uint8_t ah = compare(eax, limit);
		return release_is_gog ? ((ah & c0) != 0) != ((ah & c2) != 0) : (ah & c0) != 0;
	}

	// `fcomp` of the unrounded sum that `keep` left with `limit`: whether
	// the version is at most it, as `test ah, 0x41` and Steam's `je` or
	// GOG's `jp` read it.
	bool at_most_unrounded(uint32_t& eax, float limit) const {
		const uint8_t ah = compare(eax, limit);
		return release_is_gog ? ((ah & c0) != 0) != ((ah & c3) != 0) : (ah & (c0 | c3)) != 0;
	}

private:
	// The condition codes in the status word's high byte.
	static constexpr uint8_t c0 = 0x01, c2 = 0x04, c3 = 0x40;

	uint8_t compare(uint32_t& eax, float limit) const {
		rc::Cpu& c = c_;
		rc::fcom(c, FST(0), static_cast<double>(limit));
		rc::fpop(c);
		const uint16_t sw = rc::fsw(c);
		eax = (eax & 0xFFFF0000u) | sw;
		return static_cast<uint8_t>(sw >> 8);
	}

	rc::Cpu& c_;
	uint32_t slot_;
};

} // namespace civ3::biq
