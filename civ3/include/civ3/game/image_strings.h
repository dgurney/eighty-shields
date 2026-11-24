// Civ3Conquests.exe string addresses and their target strings.
// source_literals checks the pointer slots and string bytes independently.
#pragma once

#include "civ3/image_strings.h"

namespace civ3::image_strings {

CIV3_STRING(str_haab_months_1, "Pop");
CIV3_STRING(str_haab_months_2, "Uo");
CIV3_STRING(str_haab_months_3, "Zip");
CIV3_STRING(str_haab_months_4, "Zotz");
CIV3_STRING(str_haab_months_5, "Tzec");
CIV3_STRING(str_haab_months_6, "Xul");
CIV3_STRING(str_haab_months_7, "Yaxkin");
CIV3_STRING(str_haab_months_8, "Mol");
CIV3_STRING(str_haab_months_9, "Chen");
CIV3_STRING(str_haab_months_10, "Yax");
CIV3_STRING(str_haab_months_11, "Zac");
CIV3_STRING(str_haab_months_12, "Ceh");
CIV3_STRING(str_haab_months_13, "Mac");
CIV3_STRING(str_haab_months_14, "Kankin");
CIV3_STRING(str_haab_months_15, "Muan");
CIV3_STRING(str_haab_months_16, "Pax");
CIV3_STRING(str_haab_months_17, "Kayab");
CIV3_STRING(str_haab_months_18, "Cumku");
CIV3_STRING(str_haab_months_19, "Uayeb");
CIV3_STRING(str_tzolkin_days_1, "Imix");
CIV3_STRING(str_tzolkin_days_2, "Ik");
CIV3_STRING(str_tzolkin_days_3, "Akbal");
CIV3_STRING(str_tzolkin_days_4, "Kan");
CIV3_STRING(str_tzolkin_days_5, "Chicchan");
CIV3_STRING(str_tzolkin_days_6, "Cimi");
CIV3_STRING(str_tzolkin_days_7, "Manik");
CIV3_STRING(str_tzolkin_days_8, "Lamat");
CIV3_STRING(str_tzolkin_days_9, "Muluc");
CIV3_STRING(str_tzolkin_days_10, "Oc");
CIV3_STRING(str_tzolkin_days_11, "Chuen");
CIV3_STRING(str_tzolkin_days_12, "Eb");
CIV3_STRING(str_tzolkin_days_13, "Ben");
CIV3_STRING(str_tzolkin_days_14, "Ix");
CIV3_STRING(str_tzolkin_days_15, "Men");
CIV3_STRING(str_tzolkin_days_16, "Cib");
CIV3_STRING(str_tzolkin_days_17, "Caban");
CIV3_STRING(str_tzolkin_days_18, "Etznab");
CIV3_STRING(str_tzolkin_days_19, "Cauac");
CIV3_STRING(str_tzolkin_days_20, "Ahau");
CIV3_STRING(str_holiday_unit_folders_0, "The King");
CIV3_STRING(str_holiday_unit_folders_1, "Santa");
CIV3_STRING(str_holiday_unit_folders_2, "Zombie");
CIV3_STRING(str_holiday_unit_folders_3, "Leprechaun");
CIV3_STRING(str_tutorial_keys_0, "TUT_FIRST_MESSAGE");
CIV3_STRING(str_tutorial_keys_1, "TUT_GOOD_CITY_SITE_RESOURCES");
CIV3_STRING(str_tutorial_keys_2, "TUT_GOOD_CITY_SITE_RESOURCES_FOOD");
CIV3_STRING(str_tutorial_keys_3, "TUT_GOOD_CITY_SITE_RESOURCES_COMMERCE");
CIV3_STRING(str_tutorial_keys_4, "TUT_GOOD_CITY_SITE_FRESHWATER");
CIV3_STRING(str_tutorial_keys_5, "TUT_GOOD_CITY_SITE_COASTAL");
CIV3_STRING(str_tutorial_keys_6, "TUT_FIRST_MOVE");
CIV3_STRING(str_tutorial_keys_7, "TUT_IRRIGATE");
CIV3_STRING(str_tutorial_keys_8, "TUT_MINE");
CIV3_STRING(str_tutorial_keys_9, "TUT_ROAD");
CIV3_STRING(str_tutorial_keys_10, "TUT_STRATEGIC_RESOURCE");
CIV3_STRING(str_tutorial_keys_11, "TUT_STRATEGIC_LUXURY");
CIV3_STRING(str_tutorial_keys_12, "TUT_CONNECT_CITIES");
CIV3_STRING(str_tutorial_keys_13, "TUT_FIRST_MILITARY_UNIT");
CIV3_STRING(str_tutorial_keys_14, "TUT_ONE_CITY");
CIV3_STRING(str_tutorial_keys_15, "TUT_CIVIL_DISORDER");
CIV3_STRING(str_tutorial_keys_16, "TUT_SHIP");
CIV3_STRING(str_tutorial_keys_17, "TUT_AIR_UNIT");
CIV3_STRING(str_tutorial_keys_18, "TUT_FIRST_CITY_MANAGEMENT");
CIV3_STRING(str_tutorial_keys_19, "TUT_PRODUCTION_BUTTON");
CIV3_STRING(str_tutorial_keys_20, "TUT_SHIELDS");
CIV3_STRING(str_tutorial_keys_21, "TUT_CITIZENS");
CIV3_STRING(str_scenario_extensions_0, "BIC");
CIV3_STRING(str_scenario_extensions_1, "BIX");
CIV3_STRING(str_scenario_extensions_2, "BIQ");
CIV3_STRING(str_autosave_folder_text, "saves\\auto\\");
CIV3_STRING(str_autosave_prefix_text, "Conquests ");
CIV3_STRING(str_campaign_record_file_text, ".\\CampaignRecord.hof");
CIV3_STRING(str_conquests_mb_name_text, "conquests.mb");
CIV3_STRING(str_prefs_file_text, ".\\conquests.ini");
CIV3_STRING(str_prefs_section_text, "Conquests");
CIV3_STRING(str_remark_group_main_text, "MAIN");
CIV3_STRING(str_save_extension_text, "SAV");
CIV3_STRING(str_temp_name_prefix_text, "save");
CIV3_STRING(str_temp_name_suffix_text, ".tmp");
CIV3_STRING(str_tutorial_txt, "text\\tutorial.txt");
CIV3_IMAGE_SLOTS(haab_months, gaddr<const char>[20], {
	0,
	str_haab_months_1.ptr(),
	str_haab_months_2.ptr(),
	str_haab_months_3.ptr(),
	str_haab_months_4.ptr(),
	str_haab_months_5.ptr(),
	str_haab_months_6.ptr(),
	str_haab_months_7.ptr(),
	str_haab_months_8.ptr(),
	str_haab_months_9.ptr(),
	str_haab_months_10.ptr(),
	str_haab_months_11.ptr(),
	str_haab_months_12.ptr(),
	str_haab_months_13.ptr(),
	str_haab_months_14.ptr(),
	str_haab_months_15.ptr(),
	str_haab_months_16.ptr(),
	str_haab_months_17.ptr(),
	str_haab_months_18.ptr(),
	str_haab_months_19.ptr()
});
CIV3_IMAGE_SLOTS(tzolkin_days, gaddr<const char>[21], {
	0,
	str_tzolkin_days_1.ptr(),
	str_tzolkin_days_2.ptr(),
	str_tzolkin_days_3.ptr(),
	str_tzolkin_days_4.ptr(),
	str_tzolkin_days_5.ptr(),
	str_tzolkin_days_6.ptr(),
	str_tzolkin_days_7.ptr(),
	str_tzolkin_days_8.ptr(),
	str_tzolkin_days_9.ptr(),
	str_tzolkin_days_10.ptr(),
	str_tzolkin_days_11.ptr(),
	str_tzolkin_days_12.ptr(),
	str_tzolkin_days_13.ptr(),
	str_tzolkin_days_14.ptr(),
	str_tzolkin_days_15.ptr(),
	str_tzolkin_days_16.ptr(),
	str_tzolkin_days_17.ptr(),
	str_tzolkin_days_18.ptr(),
	str_tzolkin_days_19.ptr(),
	str_tzolkin_days_20.ptr()
});
CIV3_IMAGE_SLOTS(holiday_unit_folders, gaddr<const char>[4], {
	str_holiday_unit_folders_0.ptr(),
	str_holiday_unit_folders_1.ptr(),
	str_holiday_unit_folders_2.ptr(),
	str_holiday_unit_folders_3.ptr()
});
CIV3_IMAGE_SLOTS(tutorial_keys, gaddr<const char>[22], {
	str_tutorial_keys_0.ptr(),
	str_tutorial_keys_1.ptr(),
	str_tutorial_keys_2.ptr(),
	str_tutorial_keys_3.ptr(),
	str_tutorial_keys_4.ptr(),
	str_tutorial_keys_5.ptr(),
	str_tutorial_keys_6.ptr(),
	str_tutorial_keys_7.ptr(),
	str_tutorial_keys_8.ptr(),
	str_tutorial_keys_9.ptr(),
	str_tutorial_keys_10.ptr(),
	str_tutorial_keys_11.ptr(),
	str_tutorial_keys_12.ptr(),
	str_tutorial_keys_13.ptr(),
	str_tutorial_keys_14.ptr(),
	str_tutorial_keys_15.ptr(),
	str_tutorial_keys_16.ptr(),
	str_tutorial_keys_17.ptr(),
	str_tutorial_keys_18.ptr(),
	str_tutorial_keys_19.ptr(),
	str_tutorial_keys_20.ptr(),
	str_tutorial_keys_21.ptr()
});
CIV3_IMAGE_SLOTS(scenario_extensions, gaddr<const char>[3], {
	str_scenario_extensions_0.ptr(),
	str_scenario_extensions_1.ptr(),
	str_scenario_extensions_2.ptr()
});
CIV3_IMAGE_SLOTS(autosave_folder, gaddr<const char>, str_autosave_folder_text.ptr());
CIV3_IMAGE_SLOTS(autosave_prefix, gaddr<const char>, str_autosave_prefix_text.ptr());
CIV3_IMAGE_SLOTS(campaign_record_file, gaddr<const char>, str_campaign_record_file_text.ptr());
CIV3_IMAGE_SLOTS(conquests_mb_name, gaddr<const char>, str_conquests_mb_name_text.ptr());
CIV3_IMAGE_SLOTS(conquests_mb_path, gaddr<const char>, str_conquests_mb_name_text.ptr());
CIV3_IMAGE_SLOTS(prefs_file, gaddr<const char>, str_prefs_file_text.ptr());
CIV3_IMAGE_SLOTS(prefs_section, gaddr<const char>, str_prefs_section_text.ptr());
CIV3_IMAGE_SLOTS(remark_group_main, gaddr<const char>, str_remark_group_main_text.ptr());
CIV3_IMAGE_SLOTS(save_extension, gaddr<const char>, str_save_extension_text.ptr());
CIV3_IMAGE_SLOTS(scenario_extension, gaddr<const char>, str_scenario_extensions_2.ptr());
CIV3_IMAGE_SLOTS(temp_name_prefix, gaddr<const char>, str_temp_name_prefix_text.ptr());
CIV3_IMAGE_SLOTS(temp_name_suffix, gaddr<const char>, str_temp_name_suffix_text.ptr());
CIV3_IMAGE_SLOTS(tutorial_file, gaddr<const char>, str_tutorial_txt.ptr());
CIV3_IMAGE_SLOTS(tutorial_key_citizens, gaddr<const char>, str_tutorial_keys_21.ptr());
CIV3_IMAGE_SLOTS(tutorial_key_civil_disorder, gaddr<const char>, str_tutorial_keys_15.ptr());
CIV3_IMAGE_SLOTS(tutorial_key_first_city_management, gaddr<const char>, str_tutorial_keys_18.ptr());
CIV3_IMAGE_SLOTS(tutorial_key_production_button, gaddr<const char>, str_tutorial_keys_19.ptr());
CIV3_IMAGE_SLOTS(tutorial_key_shields, gaddr<const char>, str_tutorial_keys_20.ptr());

} // namespace civ3::image_strings
