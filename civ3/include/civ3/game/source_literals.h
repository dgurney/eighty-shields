// Civ3Conquests.exe literals used by multiple source files. The source_literals
// check verifies their bytes at the named image addresses.
#pragma once

#include "civ3/guest/override.h"

namespace civ3::source_literals {

CIV3_LITERAL(direction_next, int32_t[9], {
	0, 2, 3, 4, 5, 6, 7, 8, 1
});
CIV3_LITERAL(direction_previous, int32_t[9], {
	0, 8, 1, 2, 3, 4, 5, 6, 7
});
CIV3_LITERAL(float_0_51, float, 0x1.051eb80000000p-1f);
CIV3_LITERAL(float_1_1, float, 0x1.19999a0000000p+0f);
CIV3_LITERAL(float_1_4, float, 0x1.6666660000000p+0f);
CIV3_LITERAL(float_1_5, float, 0x1.8000000000000p+0f);
CIV3_LITERAL(float_minus_1, float, -0x1.0000000000000p+0f);
CIV3_LITERAL(path_opposite, int32_t[9], {
	0, 5, 6, 7, 8, 1, 2, 3, 4
});
CIV3_STRING(str_any_extension, "*.");
CIV3_STRING(str_bomb_failed, "BOMBFAILED");
CIV3_STRING(str_bombard_failed, "BOMBARDFAILED");
CIV3_STRING(str_building_trade_network, "Building trade network...\n");
CIV3_LITERAL(str_conquests_folder, char[12], "Conquests\\");
CIV3_STRING(str_ctzn, "Ctzn");
CIV3_STRING(str_facility_destroyed, "FACDESTROYED");
CIV3_STRING(str_gmrc, "GMRC");
CIV3_STRING(str_latest_scenario, "Latest Scenario");
CIV3_STRING(str_newline, "\n");
CIV3_STRING(str_noalliance_aggression, "NOALLIANCE_AGGRESSION");
CIV3_STRING(str_pedia_separator, "_");
CIV3_STRING(str_resistanceends, "RESISTANCEENDS");
CIV3_STRING(str_summary_golden_age, "SUMMARY_GOLDEN_AGE");
CIV3_STRING(str_their_bomb_failed, "THEIRBOMBFAILED");
CIV3_STRING(str_their_bombard_failed, "THEIRBOMBARDFAILED");
CIV3_STRING(str_tile, "Tile");
CIV3_STRING(str_unit_icon_scientific, "_SCI");
CIV3_STRING(str_vloc, "vloc");

} // namespace civ3::source_literals
