// Civ3Conquests.exe string addresses and their target strings.
// source_literals checks the pointer slots and string bytes independently.
#pragma once

#include "civ3/image_strings.h"

namespace civ3::image_strings {

CIV3_STRING(str_mp_remark_group_text, "NetWork");
CIV3_STRING(str_mp_rules_temp_name_text, "MPRules.tmp");
CIV3_STRING(str_mp_save_temp_name_text, "iskeuvha.tmp");
CIV3_STRING(str_mp_scenario_tmp, "MPScenario.tmp");
CIV3_IMAGE_SLOTS(mp_remark_group, gaddr<const char>, str_mp_remark_group_text.ptr());
CIV3_IMAGE_SLOTS(mp_rules_temp_name, gaddr<const char>, str_mp_rules_temp_name_text.ptr());
CIV3_IMAGE_SLOTS(mp_save_temp_name, gaddr<const char>, str_mp_save_temp_name_text.ptr());
CIV3_IMAGE_SLOTS(mp_scenario_temp_name, gaddr<const char>, str_mp_scenario_tmp.ptr());

} // namespace civ3::image_strings
