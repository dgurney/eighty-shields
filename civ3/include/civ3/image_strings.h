// Civ3Conquests.exe string addresses and their target strings.
// source_literals checks the pointer slots and string bytes independently.
#pragma once

#include "civ3/guest/override.h"

namespace civ3::image_strings {

CIV3_STRING(ansi_empty, "");
CIV3_STRING(str_bic_in_tmp_name_text, "bic__in_.tmp");
CIV3_STRING(str_bic_out_tmp_name_text, "bic__out.tmp");
CIV3_STRING(str_labels_file_text, "text\\Labels.txt");
CIV3_STRING(str_script_file_text, "text\\script.txt");
CIV3_IMAGE_SLOTS(bic_in_tmp_name, gaddr<const char>, str_bic_in_tmp_name_text.ptr());
CIV3_IMAGE_SLOTS(bic_out_tmp_name, gaddr<const char>, str_bic_out_tmp_name_text.ptr());
CIV3_IMAGE_SLOTS(labels_file, gaddr<const char>, str_labels_file_text.ptr());
CIV3_IMAGE_SLOTS(script_file, gaddr<const char>, str_script_file_text.ptr());

} // namespace civ3::image_strings
