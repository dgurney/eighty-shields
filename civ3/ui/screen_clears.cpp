// The advisors' states cleared (civ3/include/civ3/ui/screen_clears.h).

#include "civ3/ui/screen_clears.h"

#include "civ3/ui/advisor_domestic.h"

#include "civ3/guest/override.h"

namespace civ3::ui {

namespace {

void zero(rc::Cpu& c, uint32_t at) { rc::wr32(c.mem, at, 0); }

// `count` dwords from `at` -1, as the originals' rep stos leaves them.
void none(rc::Cpu& c, uint32_t at, uint32_t count) {
	for (uint32_t k = 0; k < count; ++k) rc::wr32(c.mem, at + 4 * k, ~0u);
}

} // namespace

void domestic_advisor_reset_for_game(rc::Cpu& c, uint32_t self) {
	// Its first row shown and its rows' count, and the ids by row, two to a
	// dword.
	rc::wr16(c.mem, self + domestic::top_at, 0);
	rc::wr16(c.mem, self + domestic::count_at, 0);
	none(c, self + domestic::ids_at, 0x100);
}

void trade_advisor_reset_for_game(rc::Cpu& c, uint32_t self) {
	for (const uint32_t at : {0x222cu, 0x2230u, 0x2234u, 0x22e0u}) zero(c, self + at);
	none(c, self + 0x2238, 0x23);
}

void military_advisor_reset_for_game(rc::Cpu& c, uint32_t self) {
	for (uint32_t at = 0x35b4; at <= 0x35e4; at += 4) zero(c, self + at);
	// The civilization shown.
	rc::wr32(c.mem, self + 0x35c4, ~0u);
	// Its lists' four scrolls and two limits, six each.
	for (uint32_t k = 0; k < 6; ++k)
		for (const uint32_t at : {0x3cd8u, 0x3cf0u, 0x3d08u, 0x3d20u, 0x28cf4u, 0x28d0cu}) zero(c, self + at + 4 * k);
	for (const uint32_t at : {0x3d38u, 0x3d3cu, 0x3d40u, 0x3d44u, 0x28ce4u, 0x28ce8u, 0x28cecu, 0x28cf0u, 0x28d24u, 0x28d28u,
	                          0x28d2cu, 0x28d30u})
		zero(c, self + at);
}

void foreign_advisor_reset_for_game(rc::Cpu& c, uint32_t self) {
	zero(c, self + 0x5d4);
	none(c, self + 0x3758, 0x20);
	if (rc::rd8(c.mem, globals::loading)) return;
	for (uint32_t k = 0; k < 6; ++k) rc::wr8(c.mem, self + 0x600 + k, k < 2 ? 1 : 0);
	for (uint32_t k = 0; k < 3; ++k) rc::wr8(c.mem, self + 0x606 + k, k < 2 ? 1 : 0);
}

void culture_advisor_reset_for_game(rc::Cpu& c, uint32_t self) {
	for (const uint32_t at : {0x2948u, 0x294cu, 0x3150u, 0x3154u, 0x3158u, 0x3178u, 0x317cu}) zero(c, self + at);
	none(c, self + 0x2950, 0x200);
	none(c, self + 0x315c, 7);
}

} // namespace civ3::ui

CIV3_ADAPTER(domestic_advisor_reset_for_game, civ3::ui::domestic_advisor_reset_for_game);
CIV3_ADAPTER(trade_advisor_reset_for_game, civ3::ui::trade_advisor_reset_for_game);
CIV3_ADAPTER(military_advisor_reset_for_game, civ3::ui::military_advisor_reset_for_game);
CIV3_ADAPTER(foreign_advisor_reset_for_game, civ3::ui::foreign_advisor_reset_for_game);
CIV3_ADAPTER(culture_advisor_reset_for_game, civ3::ui::culture_advisor_reset_for_game);
