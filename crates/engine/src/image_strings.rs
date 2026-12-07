//! Civ3Conquests.exe string addresses and their target strings, and the
//! tables of them that the engine state's members point to; with the file
//! names that those members take, which `civ3-base` does not declare.

use civ3_base::literals::Text;

civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_0 = b"BLANK");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_1 = b"DEFAULT");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_2 = b"RUN");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_3 = b"ATTACK1");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_4 = b"ATTACK2");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_5 = b"ATTACK3");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_6 = b"DEATH");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_7 = b"FORTIFY");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_8 = b"FIDGET");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_9 = b"VICTORY");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_10 = b"CAPTURE");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_11 = b"FORTRESS");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_12 = b"BUILD");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_13 = b"ROAD");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_14 = b"MINE");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_15 = b"IRRIGATE");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_16 = b"JUNGLE");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_17 = b"FOREST");
civ3_base::string!(pub STR_ANIMATION_KIND_NAMES_18 = b"PLANT");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_0 = b"xs");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_1 = b"ys");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_2 = b"x ");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_3 = b"y ");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_4 = b"col ");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_5 = b"caption");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_6 = b"checkbox");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_7 = b"editbox");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_8 = b"listbox");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_9 = b"active");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_10 = b"text");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_11 = b"itemlist");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_12 = b"itemindex");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_13 = b"button");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_14 = b"extra");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_15 = b"wave");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_16 = b"vol");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_17 = b"pitch");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_18 = b"fade");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_19 = b"pan");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_20 = b"sprite");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_21 = b"comment");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_22 = b"ok_text");
civ3_base::string!(pub STR_SCRIPT_KEYWORDS_23 = b"cancel_text");
civ3_base::string!(pub STR_BIC_IN_TMP_NAME_TEXT = b"bic__in_.tmp");
civ3_base::string!(pub STR_BIC_OUT_TMP_NAME_TEXT = b"bic__out.tmp");
civ3_base::string!(pub STR_LABELS_FILE_TEXT = b"text\\Labels.txt");
civ3_base::string!(pub STR_SCRIPT_FILE_TEXT = b"text\\script.txt");

/// The animation kinds' names (`EngineState::animation_kind_names`'s
/// initial value), by kind.
pub const ANIMATION_KIND_NAMES: [Text; 19] = [
	STR_ANIMATION_KIND_NAMES_0,
	STR_ANIMATION_KIND_NAMES_1,
	STR_ANIMATION_KIND_NAMES_2,
	STR_ANIMATION_KIND_NAMES_3,
	STR_ANIMATION_KIND_NAMES_4,
	STR_ANIMATION_KIND_NAMES_5,
	STR_ANIMATION_KIND_NAMES_6,
	STR_ANIMATION_KIND_NAMES_7,
	STR_ANIMATION_KIND_NAMES_8,
	STR_ANIMATION_KIND_NAMES_9,
	STR_ANIMATION_KIND_NAMES_10,
	STR_ANIMATION_KIND_NAMES_11,
	STR_ANIMATION_KIND_NAMES_12,
	STR_ANIMATION_KIND_NAMES_13,
	STR_ANIMATION_KIND_NAMES_14,
	STR_ANIMATION_KIND_NAMES_15,
	STR_ANIMATION_KIND_NAMES_16,
	STR_ANIMATION_KIND_NAMES_17,
	STR_ANIMATION_KIND_NAMES_18,
];

/// The script's keywords (`EngineState::script_keywords`'s initial value).
pub const SCRIPT_KEYWORDS: [Text; 24] = [
	STR_SCRIPT_KEYWORDS_0,
	STR_SCRIPT_KEYWORDS_1,
	STR_SCRIPT_KEYWORDS_2,
	STR_SCRIPT_KEYWORDS_3,
	STR_SCRIPT_KEYWORDS_4,
	STR_SCRIPT_KEYWORDS_5,
	STR_SCRIPT_KEYWORDS_6,
	STR_SCRIPT_KEYWORDS_7,
	STR_SCRIPT_KEYWORDS_8,
	STR_SCRIPT_KEYWORDS_9,
	STR_SCRIPT_KEYWORDS_10,
	STR_SCRIPT_KEYWORDS_11,
	STR_SCRIPT_KEYWORDS_12,
	STR_SCRIPT_KEYWORDS_13,
	STR_SCRIPT_KEYWORDS_14,
	STR_SCRIPT_KEYWORDS_15,
	STR_SCRIPT_KEYWORDS_16,
	STR_SCRIPT_KEYWORDS_17,
	STR_SCRIPT_KEYWORDS_18,
	STR_SCRIPT_KEYWORDS_19,
	STR_SCRIPT_KEYWORDS_20,
	STR_SCRIPT_KEYWORDS_21,
	STR_SCRIPT_KEYWORDS_22,
	STR_SCRIPT_KEYWORDS_23,
];
