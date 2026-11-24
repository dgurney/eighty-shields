// Civ3Conquests.exe literals used by multiple source files. The source_literals
// check verifies their bytes at the named image addresses.
#pragma once

#include "civ3/guest/override.h"

namespace civ3::source_literals {

CIV3_LITERAL(diagonal_dx, int32_t[4], {
	1, 1, -1, -1
});
CIV3_LITERAL(diagonal_dy, int32_t[4], {
	-1, 1, 1, -1
});
CIV3_LITERAL(float_1, float, 0x1.0000000000000p+0f);
CIV3_LITERAL(float_100, float, 0x1.9000000000000p+6f);
CIV3_LITERAL(float_half, float, 0x1.0000000000000p-1f);
CIV3_LITERAL(marketplace_luxury_faces, int32_t[12], {
	0, 1, 2, 4, 6, 9, 12, 16, 20, 24, 28, 32
});
CIV3_STRING(str_adding_remark_group, "Adding remark group #%d - \"%s\"");
CIV3_STRING(str_air_flak_intercepted, "AIRFLAKINTERCEPTED");
CIV3_STRING(str_air_sam_intercepted, "AIRSAMINTERCEPTED");
CIV3_STRING(str_backslash, "\\");
CIV3_STRING(str_blitzlimit, "BLITZLIMIT");
CIV3_STRING(str_caret, "^");
CIV3_STRING(str_change_government, "CHANGE_GOVERNMENT");
CIV3_STRING(str_city_net_update, "begin city net update...\n");
CIV3_STRING(str_civ3f_bix, "civ3F.bix");
CIV3_STRING(str_civilopedia_description_box, "art\\civilopedia\\descbox.pcx");
CIV3_STRING(str_civilopedia_file, "text\\Civilopedia.txt");
CIV3_STRING(str_close_paren, ")");
CIV3_STRING(str_colon_space, ": ");
CIV3_STRING(str_combatconquer, "COMBATCONQUER");
CIV3_STRING(str_comma_space, ", ");
CIV3_STRING(str_confirm_diplomacy, "CONFIRMDIPLOMACY");
CIV3_STRING(str_conquests_biq, "conquests.biq");
CIV3_STRING(str_dash_dash, "--");
CIV3_STRING(str_diplo_victory_vote, "DIPLOVICTORYVOTE");
CIV3_STRING(str_diplo_victory_vote_option, "DIPLOVICTORYVOTEOPTION");
CIV3_STRING(str_diplo_victory_vote_results, "DIPLOVICTORYVOTERESULTS");
CIV3_STRING(str_dot, ".");
CIV3_STRING(str_ellipsis, "...");
CIV3_STRING(str_fourcc_mismatch, "Fourcc mismatch in readData\n");
CIV3_STRING(str_game_over_man, "GAMEOVERMAN");
CIV3_STRING(str_gcon_treasury, "GCON_Treasury");
CIV3_STRING(str_grid_on, "GridOn");
CIV3_STRING(str_jackal_pcx, "jackal.pcx");
CIV3_STRING(str_labels_txt, "Text\\labels.txt");
CIV3_STRING(str_landconquer, "LANDCONQUER");
CIV3_STRING(str_latest_save, "Latest Save");
CIV3_STRING(str_link_close, ">");
CIV3_STRING(str_link_equals, "=");
CIV3_STRING(str_link_open, "$LINK<");
CIV3_STRING(str_maintshort, "MAINTSHORT");
CIV3_STRING(str_map_zoom, "MapZoom");
CIV3_STRING(str_meltdown, "MELTDOWN");
CIV3_STRING(str_mouseoverleft, "mouseoverleft");
CIV3_STRING(str_mp_enter_password, "MP_ENTER_PASSWORD");
CIV3_STRING(str_mp_invalid_password, "MP_INVALID_PASSWORD");
CIV3_STRING(str_mp_retrieve_password, "MP_RETRIEVE_PASSWORD");
CIV3_STRING(str_new_government_available, "NEW_GOVERNMENT_AVAILABLE");
CIV3_STRING(str_newcity, "NEWCITY");
CIV3_STRING(str_no_diplo_victory, "NODIPLOVICTORY");
CIV3_STRING(str_no_gold_to_upgrade_all, "NO_GOLD_TO_UPGRADE_ALL");
CIV3_STRING(str_no_sound, "NoSound");
CIV3_STRING(str_no_units_to_upgrade_all, "NO_UNITS_TO_UPGRADE_ALL");
CIV3_STRING(str_noncombatant, "NONCOMBATANT");
CIV3_STRING(str_none, "");
CIV3_STRING(str_notamphib, "NOTAMPHIB");
CIV3_STRING(str_notenoughgold, "NOTENOUGHGOLD");
CIV3_STRING(str_open_paren, "(");
CIV3_STRING(str_pcx, ".pcx");
CIV3_STRING(str_pedia_icons, "text\\PediaIcons.txt");
CIV3_STRING(str_pedia_icons_missing_entry, "PEDIAICONS_MISSING_ENTRY");
CIV3_STRING(str_period_spaces, ".  ");
CIV3_STRING(str_population_limit, "POPULATION_LIMIT");
CIV3_STRING(str_rb, "rb");
CIV3_STRING(str_scroll_speed, "ScrollSpeed");
CIV3_STRING(str_settlement_founded, "SETTLEMENT_FOUNDED");
CIV3_STRING(str_slash, "/");
CIV3_STRING(str_space, " ");
CIV3_STRING(str_start_loc_error, "START_LOC_ERROR");
CIV3_STRING(str_two_texts, "%s %s");
CIV3_STRING(str_unit_promotion_elite, "UNITPROMOTIONELITE");
CIV3_STRING(str_unit_promotion_regular, "UNITPROMOTIONREG");
CIV3_STRING(str_unit_promotion_veteran, "UNITPROMOTIONVET");
CIV3_STRING(str_upgrade_all, "UPGRADE_ALL");
CIV3_STRING(str_version_txt, "text\\version.txt");
CIV3_STRING(str_voice_quality, "Voice Quality");
CIV3_STRING(str_wb, "wb");
CIV3_STRING(str_we_convert_city, "WE_CONVERT_CITY");
CIV3_STRING(str_we_convert_city_with_wonder, "WE_CONVERT_CITY_WITH_WONDER");
CIV3_STRING(str_wonderchange, "WONDERCHANGE");
CIV3_STRING(str_writing, "WRITING");
CIV3_STRING(str_zero, "0");
CIV3_LITERAL(version_major, int32_t, 1);
CIV3_LITERAL(version_minor, int32_t, 22);
CIV3_LITERAL(version_letter, uint8_t, 32);

} // namespace civ3::source_literals
