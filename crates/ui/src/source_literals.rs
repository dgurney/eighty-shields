//! Civ3Conquests.exe literals that several of the interface's files use.

pub const mp_setup_rules: [i32; 18] = [
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144,
];
pub const player_setup_rule_bits: [i32; 19] = [
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144,
	131072,
];
pub const str_art_city_background: &[u8] = b"art\\City Screen\\background.pcx";
pub const str_askgold: &[u8] = b"ASKGOLD";
pub const str_bad_city_name: &[u8] = b"BADCITYNAME";
pub const str_cancel: &[u8] = b"Cancel";
pub const str_cant_confirm_war: &[u8] = b"CANTCONFIRMWAR";
pub const str_colon: &[u8] = b":  ";
pub const str_colon_short: &[u8] = b":";
civ3_base::string!(pub str_comma = b",");
civ3_base::string!(pub str_concepts_large = b"art\\Civilopedia\\Icons\\concepts large.pcx");
civ3_base::string!(pub str_concepts_small = b"art\\Civilopedia\\Icons\\concepts small.pcx");
pub const str_confirm_war: &[u8] = b"CONFIRMWAR";
pub const str_customgender: &[u8] = b"CUSTOMGENDER";
pub const str_customnames: &[u8] = b"CUSTOMNAMES";
pub const str_dash: &[u8] = b" - ";
pub const str_diplomacy_file: &[u8] = b"Text\\diplomacy.txt";
pub const str_four_texts: &[u8] = b"%s %s %s %s";
pub const str_gcon_agreements: &[u8] = b"GCON_Agreements";
pub const str_gcon_commerce: &[u8] = b"GCON_Commerce";
pub const str_gcon_culture: &[u8] = b"GCON_Culture";
pub const str_gcon_embassies: &[u8] = b"GCON_Embassies";
pub const str_gcon_espionage: &[u8] = b"GCON_Espionage";
pub const str_gcon_food: &[u8] = b"GCON_Food";
pub const str_gcon_happy_faces: &[u8] = b"GCON_Happy_Faces";
pub const str_gcon_maintenance: &[u8] = b"GCON_Maintenance";
pub const str_gcon_research: &[u8] = b"GCON_Research";
pub const str_gcon_resources_luxury: &[u8] = b"GCON_ResourcesL";
pub const str_gcon_resources_strategic: &[u8] = b"GCON_ResourcesS";
pub const str_gcon_shields: &[u8] = b"GCON_Shields";
pub const str_gcon_trade: &[u8] = b"GCON_Trade";
pub const str_hyphen: &[u8] = b"-";
civ3_base::string!(pub str_indent = b"   ");
pub const str_limit_advance: &[u8] = b"LIMIT_ADVANCE";
pub const str_limit_city: &[u8] = b"LIMIT_CITY";
pub const str_limit_civ: &[u8] = b"LIMIT_CIV";
pub const str_limit_conquest: &[u8] = b"LIMIT_CONQUEST";
pub const str_limit_domp: &[u8] = b"LIMIT_DOMP";
pub const str_limit_domt: &[u8] = b"LIMIT_DOMT";
pub const str_limit_elim: &[u8] = b"LIMIT_ELIM";
pub const str_limit_goldcap: &[u8] = b"LIMIT_GOLDCAP";
pub const str_limit_kills: &[u8] = b"LIMIT_KILLS";
pub const str_limit_turn: &[u8] = b"LIMIT_TURN";
pub const str_limit_vp: &[u8] = b"LIMIT_VP";
pub const str_limit_vpcap: &[u8] = b"LIMIT_VPCAP";
pub const str_limit_vploc: &[u8] = b"LIMIT_VPLOC";
pub const str_limit_wonder: &[u8] = b"LIMIT_WONDER";
pub const str_lobby_buttons: &[u8] = b"art\\Multiplayer\\x_all buttons.pcx";
pub const str_location: &[u8] = b"Location";
civ3_base::string!(pub str_main_gui_labels = b"text\\labels.txt");
pub const str_mouseoverdoubleclick: &[u8] = b"mouseoverdoubleclick";
pub const str_mouseoverleftright: &[u8] = b"mouseoverleft/right";
civ3_base::string!(pub str_mouseoverright = b"mouseoverright");
civ3_base::string!(pub str_mousescroll = b"mousescroll");
pub const str_mp_connect_failed: &[u8] = b"MP_CONNECT_FAILED";
pub const str_mp_no_load_while_loading: &[u8] = b"MP_NO_LOAD_WHILE_LOADING";
pub const str_net_name: &[u8] = b"Net Name";
pub const str_no_diplomacy: &[u8] = b"NODIPLOMACY";
pub const str_number: &[u8] = b"%d";
pub const str_ok: &[u8] = b"OK";
pub const str_ping_filters: &[u8] = b"PingFilters";
pub const str_player_filters: &[u8] = b"PlayerFilters";
pub const str_plus_number: &[u8] = b"+%d";
pub const str_rules_filters: &[u8] = b"RulesFilters";
civ3_base::string!(pub str_star = b"*");
pub const str_state_filters: &[u8] = b"StateFilters";
pub const str_type_filters: &[u8] = b"TypeFilters";
