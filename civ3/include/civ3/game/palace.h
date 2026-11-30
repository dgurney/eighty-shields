// Player palaces (PALV records).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct Palace : DataIO {
	// The DataIO base: 0x00, "PALV"
	const DataIO& io() const { return *this; }
	Palace();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
	uint32_t achievements;             // 0x1c, bit per achievement earned (0x0057ccd0)
	int32_t parts[32];                 // 0x20, built style per slot, -1 if empty
	int32_t levels_offered;            // 0xa0, total levels offered at last prompt (0x0057cd10)
	int32_t levels_built;              // 0xa4
	uint32_t built;                    // 0xa8, bit per built slot
	int32_t levels_to_build;           // 0xac, earned but unbuilt (max 32 total)
	CIV3_FIELDS(io, achievements, parts, levels_offered, levels_built, built, levels_to_build)
	CIV3_SAVE_FIELDS((achievements, 0x1c, 0x4), (parts, 0x20, 0x80), (levels_offered, 0xa0, 0x4), (levels_built, 0xa4, 0x4),
	                 (built, 0xa8, 0x4), (levels_to_build, 0xac, 0x4))

	static constexpr uint32_t count = 32;
};


inline constexpr SavedRange<Palace> palace_block = CIV3_SAVED(Palace, achievements, levels_to_build);


namespace palaces {

// 0x0057d6c0
int32_t stage(Palace* self);
// 0x0057ccd0
void earn_upgrade(Palace* self, uint32_t a);
// 0x0057cda0
void add_levels(Palace* self, int32_t player);
// (0x0057cd10) All the levels earned taken as offered.
void upgrade(Palace* self);
// (0x0057cd30) Whether a level earned is still to be offered: fewer offered
// than earned, and than the places of the view's styles (at least 17).
bool can_upgrade(Palace* self);
// (0x0057cd70) As a new game finds it: no achievements, no parts built and
// no levels; the levels offered are left.
void reset(Palace* self);

} // namespace palaces

} // namespace civ3
