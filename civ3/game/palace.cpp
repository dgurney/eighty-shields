// The players' palaces (civ3/include/civ3/game/palace.h).

#include "civ3/game/palace.h"

namespace civ3::palaces {

int32_t stage(rc::Cpu&, Palace self) {
	const uint32_t built = self.built();
	// Places 1 to 16; the original tests them one by one from 16 down.
	constexpr uint32_t all = 0x1fffe;
	if ((built & all) == all) return 3;
	constexpr uint32_t some = 1u << 3 | 1u << 4 | 1u << 7 | 1u << 8 | 1u << 11 | 1u << 14;
	if (built & some) return 2;
	// The original adds them as the machine's integers wrap.
	const int32_t earned = static_cast<int32_t>(static_cast<uint32_t>(self.levels_to_build().get()) +
	                                            static_cast<uint32_t>(self.levels_built().get()));
	return earned > 0 ? 1 : 0;
}

} // namespace civ3::palaces

CIV3_ADAPTER(palace_stage, civ3::palaces::stage);
