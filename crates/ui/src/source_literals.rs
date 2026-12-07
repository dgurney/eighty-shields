//! Civ3Conquests.exe literals that several of the interface's files use.

pub const MP_SETUP_RULES: [i32; 18] = [
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144,
];
pub const PLAYER_SETUP_RULE_BITS: [i32; 19] = [
	1, 2, 4, 8, 16, 65536, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 131072, 262144,
	131072,
];
pub const STR_ART_CITY_BACKGROUND: &[u8] = b"art\\City Screen\\background.pcx";
pub const STR_ASKGOLD: &[u8] = b"ASKGOLD";
pub const STR_BAD_CITY_NAME: &[u8] = b"BADCITYNAME";
pub const STR_CANCEL: &[u8] = b"Cancel";
pub const STR_CANT_CONFIRM_WAR: &[u8] = b"CANTCONFIRMWAR";
pub const STR_COLON: &[u8] = b":  ";
pub const STR_COLON_SHORT: &[u8] = b":";
civ3_base::string!(pub STR_COMMA = b",");
civ3_base::string!(pub STR_CONCEPTS_LARGE = b"art\\Civilopedia\\Icons\\concepts large.pcx");
civ3_base::string!(pub STR_CONCEPTS_SMALL = b"art\\Civilopedia\\Icons\\concepts small.pcx");
pub const STR_CONFIRM_WAR: &[u8] = b"CONFIRMWAR";
pub const STR_CUSTOMGENDER: &[u8] = b"CUSTOMGENDER";
pub const STR_CUSTOMNAMES: &[u8] = b"CUSTOMNAMES";
pub const STR_DASH: &[u8] = b" - ";
pub const STR_DIPLOMACY_FILE: &[u8] = b"Text\\diplomacy.txt";
pub const STR_FOUR_TEXTS: &[u8] = b"%s %s %s %s";
pub const STR_GCON_AGREEMENTS: &[u8] = b"GCON_Agreements";
pub const STR_GCON_COMMERCE: &[u8] = b"GCON_Commerce";
pub const STR_GCON_CULTURE: &[u8] = b"GCON_Culture";
pub const STR_GCON_EMBASSIES: &[u8] = b"GCON_Embassies";
pub const STR_GCON_ESPIONAGE: &[u8] = b"GCON_Espionage";
pub const STR_GCON_FOOD: &[u8] = b"GCON_Food";
pub const STR_GCON_HAPPY_FACES: &[u8] = b"GCON_Happy_Faces";
pub const STR_GCON_MAINTENANCE: &[u8] = b"GCON_Maintenance";
pub const STR_GCON_RESEARCH: &[u8] = b"GCON_Research";
pub const STR_GCON_RESOURCES_LUXURY: &[u8] = b"GCON_ResourcesL";
pub const STR_GCON_RESOURCES_STRATEGIC: &[u8] = b"GCON_ResourcesS";
pub const STR_GCON_SHIELDS: &[u8] = b"GCON_Shields";
pub const STR_GCON_TRADE: &[u8] = b"GCON_Trade";
pub const STR_HYPHEN: &[u8] = b"-";
civ3_base::string!(pub STR_INDENT = b"   ");
pub const STR_LIMIT_ADVANCE: &[u8] = b"LIMIT_ADVANCE";
pub const STR_LIMIT_CITY: &[u8] = b"LIMIT_CITY";
pub const STR_LIMIT_CIV: &[u8] = b"LIMIT_CIV";
pub const STR_LIMIT_CONQUEST: &[u8] = b"LIMIT_CONQUEST";
pub const STR_LIMIT_DOMP: &[u8] = b"LIMIT_DOMP";
pub const STR_LIMIT_DOMT: &[u8] = b"LIMIT_DOMT";
pub const STR_LIMIT_ELIM: &[u8] = b"LIMIT_ELIM";
pub const STR_LIMIT_GOLDCAP: &[u8] = b"LIMIT_GOLDCAP";
pub const STR_LIMIT_KILLS: &[u8] = b"LIMIT_KILLS";
pub const STR_LIMIT_TURN: &[u8] = b"LIMIT_TURN";
pub const STR_LIMIT_VP: &[u8] = b"LIMIT_VP";
pub const STR_LIMIT_VPCAP: &[u8] = b"LIMIT_VPCAP";
pub const STR_LIMIT_VPLOC: &[u8] = b"LIMIT_VPLOC";
pub const STR_LIMIT_WONDER: &[u8] = b"LIMIT_WONDER";
pub const STR_LOBBY_BUTTONS: &[u8] = b"art\\Multiplayer\\x_all buttons.pcx";
pub const STR_LOCATION: &[u8] = b"Location";
civ3_base::string!(pub STR_MAIN_GUI_LABELS = b"text\\labels.txt");
pub const STR_MOUSEOVERDOUBLECLICK: &[u8] = b"mouseoverdoubleclick";
pub const STR_MOUSEOVERLEFTRIGHT: &[u8] = b"mouseoverleft/right";
civ3_base::string!(pub STR_MOUSEOVERRIGHT = b"mouseoverright");
civ3_base::string!(pub STR_MOUSESCROLL = b"mousescroll");
pub const STR_MP_CONNECT_FAILED: &[u8] = b"MP_CONNECT_FAILED";
pub const STR_MP_NO_LOAD_WHILE_LOADING: &[u8] = b"MP_NO_LOAD_WHILE_LOADING";
pub const STR_NET_NAME: &[u8] = b"Net Name";
pub const STR_NO_DIPLOMACY: &[u8] = b"NODIPLOMACY";
pub const STR_NUMBER: &[u8] = b"%d";
pub const STR_OK: &[u8] = b"OK";
pub const STR_PING_FILTERS: &[u8] = b"PingFilters";
pub const STR_PLAYER_FILTERS: &[u8] = b"PlayerFilters";
pub const STR_PLUS_NUMBER: &[u8] = b"+%d";
pub const STR_RULES_FILTERS: &[u8] = b"RulesFilters";
civ3_base::string!(pub STR_STAR = b"*");
pub const STR_STATE_FILTERS: &[u8] = b"StateFilters";
pub const STR_TYPE_FILTERS: &[u8] = b"TypeFilters";
