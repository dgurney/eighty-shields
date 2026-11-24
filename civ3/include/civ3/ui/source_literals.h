// Civ3Conquests.exe literals used by multiple source files. The source_literals
// check verifies their bytes at the named image addresses.
#pragma once

#include "civ3/guest/override.h"

namespace civ3::source_literals {

CIV3_LITERAL(mp_setup_rules, int32_t[18], {
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048,
	4096, 8192, 16384, 32768, 131072, 262144
});
CIV3_LITERAL(player_setup_rule_bits, int32_t[19], {
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048,
	4096, 8192, 16384, 32768, 131072, 262144, 131072
});
CIV3_STRING(str_art_city_background, "art\\City Screen\\background.pcx");
CIV3_STRING(str_askgold, "ASKGOLD");
CIV3_STRING(str_bad_city_name, "BADCITYNAME");
CIV3_STRING(str_cancel, "Cancel");
CIV3_STRING(str_cant_confirm_war, "CANTCONFIRMWAR");
CIV3_STRING(str_colon, ":  ");
CIV3_STRING(str_colon_short, ":");
CIV3_STRING(str_comma, ",");
CIV3_STRING(str_concepts_large, "art\\Civilopedia\\Icons\\concepts large.pcx");
CIV3_STRING(str_concepts_small, "art\\Civilopedia\\Icons\\concepts small.pcx");
CIV3_STRING(str_confirm_war, "CONFIRMWAR");
CIV3_STRING(str_customgender, "CUSTOMGENDER");
CIV3_STRING(str_customnames, "CUSTOMNAMES");
CIV3_STRING(str_dash, " - ");
CIV3_STRING(str_diplomacy_file, "Text\\diplomacy.txt");
CIV3_STRING(str_four_texts, "%s %s %s %s");
CIV3_STRING(str_gcon_agreements, "GCON_Agreements");
CIV3_STRING(str_gcon_commerce, "GCON_Commerce");
CIV3_STRING(str_gcon_culture, "GCON_Culture");
CIV3_STRING(str_gcon_embassies, "GCON_Embassies");
CIV3_STRING(str_gcon_espionage, "GCON_Espionage");
CIV3_STRING(str_gcon_food, "GCON_Food");
CIV3_STRING(str_gcon_happy_faces, "GCON_Happy_Faces");
CIV3_STRING(str_gcon_maintenance, "GCON_Maintenance");
CIV3_STRING(str_gcon_research, "GCON_Research");
CIV3_STRING(str_gcon_resources_luxury, "GCON_ResourcesL");
CIV3_STRING(str_gcon_resources_strategic, "GCON_ResourcesS");
CIV3_STRING(str_gcon_shields, "GCON_Shields");
CIV3_STRING(str_gcon_trade, "GCON_Trade");
CIV3_STRING(str_hyphen, "-");
CIV3_STRING(str_indent, "   ");
CIV3_STRING(str_limit_advance, "LIMIT_ADVANCE");
CIV3_STRING(str_limit_city, "LIMIT_CITY");
CIV3_STRING(str_limit_civ, "LIMIT_CIV");
CIV3_STRING(str_limit_conquest, "LIMIT_CONQUEST");
CIV3_STRING(str_limit_domp, "LIMIT_DOMP");
CIV3_STRING(str_limit_domt, "LIMIT_DOMT");
CIV3_STRING(str_limit_elim, "LIMIT_ELIM");
CIV3_STRING(str_limit_goldcap, "LIMIT_GOLDCAP");
CIV3_STRING(str_limit_kills, "LIMIT_KILLS");
CIV3_STRING(str_limit_turn, "LIMIT_TURN");
CIV3_STRING(str_limit_vp, "LIMIT_VP");
CIV3_STRING(str_limit_vpcap, "LIMIT_VPCAP");
CIV3_STRING(str_limit_vploc, "LIMIT_VPLOC");
CIV3_STRING(str_limit_wonder, "LIMIT_WONDER");
CIV3_STRING(str_lobby_buttons, "art\\Multiplayer\\x_all buttons.pcx");
CIV3_STRING(str_location, "Location");
CIV3_STRING(str_main_gui_labels, "text\\labels.txt");
CIV3_STRING(str_mouseoverdoubleclick, "mouseoverdoubleclick");
CIV3_STRING(str_mouseoverleftright, "mouseoverleft/right");
CIV3_STRING(str_mouseoverright, "mouseoverright");
CIV3_STRING(str_mousescroll, "mousescroll");
CIV3_STRING(str_mp_connect_failed, "MP_CONNECT_FAILED");
CIV3_STRING(str_mp_no_load_while_loading, "MP_NO_LOAD_WHILE_LOADING");
CIV3_STRING(str_net_name, "Net Name");
CIV3_STRING(str_no_diplomacy, "NODIPLOMACY");
CIV3_STRING(str_number, "%d");
CIV3_STRING(str_ok, "OK");
CIV3_STRING(str_ping_filters, "PingFilters");
CIV3_STRING(str_player_filters, "PlayerFilters");
CIV3_STRING(str_plus_number, "+%d");
CIV3_STRING(str_rules_filters, "RulesFilters");
CIV3_STRING(str_star, "*");
CIV3_STRING(str_state_filters, "StateFilters");
CIV3_STRING(str_type_filters, "TypeFilters");

} // namespace civ3::source_literals
