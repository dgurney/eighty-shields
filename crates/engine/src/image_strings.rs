//! Civ3Conquests.exe string addresses and their target strings, and the
//! tables of them that the engine state's members point to; with the file
//! names that those members take, which `civ3-base` does not declare.

use civ3_base::literals::Text;

civ3_base::string!(pub str_animation_kind_names_0 = b"BLANK");
civ3_base::string!(pub str_animation_kind_names_1 = b"DEFAULT");
civ3_base::string!(pub str_animation_kind_names_2 = b"RUN");
civ3_base::string!(pub str_animation_kind_names_3 = b"ATTACK1");
civ3_base::string!(pub str_animation_kind_names_4 = b"ATTACK2");
civ3_base::string!(pub str_animation_kind_names_5 = b"ATTACK3");
civ3_base::string!(pub str_animation_kind_names_6 = b"DEATH");
civ3_base::string!(pub str_animation_kind_names_7 = b"FORTIFY");
civ3_base::string!(pub str_animation_kind_names_8 = b"FIDGET");
civ3_base::string!(pub str_animation_kind_names_9 = b"VICTORY");
civ3_base::string!(pub str_animation_kind_names_10 = b"CAPTURE");
civ3_base::string!(pub str_animation_kind_names_11 = b"FORTRESS");
civ3_base::string!(pub str_animation_kind_names_12 = b"BUILD");
civ3_base::string!(pub str_animation_kind_names_13 = b"ROAD");
civ3_base::string!(pub str_animation_kind_names_14 = b"MINE");
civ3_base::string!(pub str_animation_kind_names_15 = b"IRRIGATE");
civ3_base::string!(pub str_animation_kind_names_16 = b"JUNGLE");
civ3_base::string!(pub str_animation_kind_names_17 = b"FOREST");
civ3_base::string!(pub str_animation_kind_names_18 = b"PLANT");
civ3_base::string!(pub str_script_keywords_0 = b"xs");
civ3_base::string!(pub str_script_keywords_1 = b"ys");
civ3_base::string!(pub str_script_keywords_2 = b"x ");
civ3_base::string!(pub str_script_keywords_3 = b"y ");
civ3_base::string!(pub str_script_keywords_4 = b"col ");
civ3_base::string!(pub str_script_keywords_5 = b"caption");
civ3_base::string!(pub str_script_keywords_6 = b"checkbox");
civ3_base::string!(pub str_script_keywords_7 = b"editbox");
civ3_base::string!(pub str_script_keywords_8 = b"listbox");
civ3_base::string!(pub str_script_keywords_9 = b"active");
civ3_base::string!(pub str_script_keywords_10 = b"text");
civ3_base::string!(pub str_script_keywords_11 = b"itemlist");
civ3_base::string!(pub str_script_keywords_12 = b"itemindex");
civ3_base::string!(pub str_script_keywords_13 = b"button");
civ3_base::string!(pub str_script_keywords_14 = b"extra");
civ3_base::string!(pub str_script_keywords_15 = b"wave");
civ3_base::string!(pub str_script_keywords_16 = b"vol");
civ3_base::string!(pub str_script_keywords_17 = b"pitch");
civ3_base::string!(pub str_script_keywords_18 = b"fade");
civ3_base::string!(pub str_script_keywords_19 = b"pan");
civ3_base::string!(pub str_script_keywords_20 = b"sprite");
civ3_base::string!(pub str_script_keywords_21 = b"comment");
civ3_base::string!(pub str_script_keywords_22 = b"ok_text");
civ3_base::string!(pub str_script_keywords_23 = b"cancel_text");
civ3_base::string!(pub str_bic_in_tmp_name_text = b"bic__in_.tmp");
civ3_base::string!(pub str_bic_out_tmp_name_text = b"bic__out.tmp");
civ3_base::string!(pub str_labels_file_text = b"text\\Labels.txt");
civ3_base::string!(pub str_script_file_text = b"text\\script.txt");

/// The animation kinds' names (`EngineState::animation_kind_names`'s
/// initial value), by kind.
pub const animation_kind_names: [Text; 19] = [
	str_animation_kind_names_0,
	str_animation_kind_names_1,
	str_animation_kind_names_2,
	str_animation_kind_names_3,
	str_animation_kind_names_4,
	str_animation_kind_names_5,
	str_animation_kind_names_6,
	str_animation_kind_names_7,
	str_animation_kind_names_8,
	str_animation_kind_names_9,
	str_animation_kind_names_10,
	str_animation_kind_names_11,
	str_animation_kind_names_12,
	str_animation_kind_names_13,
	str_animation_kind_names_14,
	str_animation_kind_names_15,
	str_animation_kind_names_16,
	str_animation_kind_names_17,
	str_animation_kind_names_18,
];

/// The script's keywords (`EngineState::script_keywords`'s initial value).
pub const script_keywords: [Text; 24] = [
	str_script_keywords_0,
	str_script_keywords_1,
	str_script_keywords_2,
	str_script_keywords_3,
	str_script_keywords_4,
	str_script_keywords_5,
	str_script_keywords_6,
	str_script_keywords_7,
	str_script_keywords_8,
	str_script_keywords_9,
	str_script_keywords_10,
	str_script_keywords_11,
	str_script_keywords_12,
	str_script_keywords_13,
	str_script_keywords_14,
	str_script_keywords_15,
	str_script_keywords_16,
	str_script_keywords_17,
	str_script_keywords_18,
	str_script_keywords_19,
	str_script_keywords_20,
	str_script_keywords_21,
	str_script_keywords_22,
	str_script_keywords_23,
];

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn strings() {
		assert_eq!(animation_kind_names[7].get(), b"FORTIFY");
		assert_eq!(script_keywords[23].get(), b"cancel_text");
		assert_eq!(str_labels_file_text.get(), b"text\\Labels.txt");
	}
}
