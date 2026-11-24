// Civ3Conquests.exe string addresses and their target strings.
// source_literals checks the pointer slots and string bytes independently.
#pragma once

#include "civ3/image_strings.h"

namespace civ3::image_strings {

CIV3_STRING(str_animation_kind_names_0, "BLANK");
CIV3_STRING(str_animation_kind_names_1, "DEFAULT");
CIV3_STRING(str_animation_kind_names_2, "RUN");
CIV3_STRING(str_animation_kind_names_3, "ATTACK1");
CIV3_STRING(str_animation_kind_names_4, "ATTACK2");
CIV3_STRING(str_animation_kind_names_5, "ATTACK3");
CIV3_STRING(str_animation_kind_names_6, "DEATH");
CIV3_STRING(str_animation_kind_names_7, "FORTIFY");
CIV3_STRING(str_animation_kind_names_8, "FIDGET");
CIV3_STRING(str_animation_kind_names_9, "VICTORY");
CIV3_STRING(str_animation_kind_names_10, "CAPTURE");
CIV3_STRING(str_animation_kind_names_11, "FORTRESS");
CIV3_STRING(str_animation_kind_names_12, "BUILD");
CIV3_STRING(str_animation_kind_names_13, "ROAD");
CIV3_STRING(str_animation_kind_names_14, "MINE");
CIV3_STRING(str_animation_kind_names_15, "IRRIGATE");
CIV3_STRING(str_animation_kind_names_16, "JUNGLE");
CIV3_STRING(str_animation_kind_names_17, "FOREST");
CIV3_STRING(str_animation_kind_names_18, "PLANT");
CIV3_STRING(str_script_keywords_0, "xs");
CIV3_STRING(str_script_keywords_1, "ys");
CIV3_STRING(str_script_keywords_2, "x ");
CIV3_STRING(str_script_keywords_3, "y ");
CIV3_STRING(str_script_keywords_4, "col ");
CIV3_STRING(str_script_keywords_5, "caption");
CIV3_STRING(str_script_keywords_6, "checkbox");
CIV3_STRING(str_script_keywords_7, "editbox");
CIV3_STRING(str_script_keywords_8, "listbox");
CIV3_STRING(str_script_keywords_9, "active");
CIV3_STRING(str_script_keywords_10, "text");
CIV3_STRING(str_script_keywords_11, "itemlist");
CIV3_STRING(str_script_keywords_12, "itemindex");
CIV3_STRING(str_script_keywords_13, "button");
CIV3_STRING(str_script_keywords_14, "extra");
CIV3_STRING(str_script_keywords_15, "wave");
CIV3_STRING(str_script_keywords_16, "vol");
CIV3_STRING(str_script_keywords_17, "pitch");
CIV3_STRING(str_script_keywords_18, "fade");
CIV3_STRING(str_script_keywords_19, "pan");
CIV3_STRING(str_script_keywords_20, "sprite");
CIV3_STRING(str_script_keywords_21, "comment");
CIV3_STRING(str_script_keywords_22, "ok_text");
CIV3_STRING(str_script_keywords_23, "cancel_text");
CIV3_IMAGE_SLOTS(animation_kind_names, gaddr<const char>[19], {
	str_animation_kind_names_0.ptr(),
	str_animation_kind_names_1.ptr(),
	str_animation_kind_names_2.ptr(),
	str_animation_kind_names_3.ptr(),
	str_animation_kind_names_4.ptr(),
	str_animation_kind_names_5.ptr(),
	str_animation_kind_names_6.ptr(),
	str_animation_kind_names_7.ptr(),
	str_animation_kind_names_8.ptr(),
	str_animation_kind_names_9.ptr(),
	str_animation_kind_names_10.ptr(),
	str_animation_kind_names_11.ptr(),
	str_animation_kind_names_12.ptr(),
	str_animation_kind_names_13.ptr(),
	str_animation_kind_names_14.ptr(),
	str_animation_kind_names_15.ptr(),
	str_animation_kind_names_16.ptr(),
	str_animation_kind_names_17.ptr(),
	str_animation_kind_names_18.ptr()
});
CIV3_IMAGE_SLOTS(script_keywords, gaddr<const char>[24], {
	str_script_keywords_0.ptr(),
	str_script_keywords_1.ptr(),
	str_script_keywords_2.ptr(),
	str_script_keywords_3.ptr(),
	str_script_keywords_4.ptr(),
	str_script_keywords_5.ptr(),
	str_script_keywords_6.ptr(),
	str_script_keywords_7.ptr(),
	str_script_keywords_8.ptr(),
	str_script_keywords_9.ptr(),
	str_script_keywords_10.ptr(),
	str_script_keywords_11.ptr(),
	str_script_keywords_12.ptr(),
	str_script_keywords_13.ptr(),
	str_script_keywords_14.ptr(),
	str_script_keywords_15.ptr(),
	str_script_keywords_16.ptr(),
	str_script_keywords_17.ptr(),
	str_script_keywords_18.ptr(),
	str_script_keywords_19.ptr(),
	str_script_keywords_20.ptr(),
	str_script_keywords_21.ptr(),
	str_script_keywords_22.ptr(),
	str_script_keywords_23.ptr()
});

} // namespace civ3::image_strings
