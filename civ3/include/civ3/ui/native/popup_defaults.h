#pragma once

#include "civ3/ui/popup.h"

namespace civ3::ui {

CIV3_GLOBAL(popup_choices_top, popup_choices_top, int32_t);
CIV3_GLOBAL(popup_choices_left, popup_choices_left, int32_t);

CIV3_GLOBAL(popup_style, popup_style, uint32_t);
CIV3_GLOBAL(popup_choices_shown, popup_choices_shown, uint8_t[0x118]);
CIV3_GLOBAL(popup_choices_hidden, popup_choices_hidden, uint8_t[0x118]);
CIV3_GLOBAL(popup_button_art, popup_button_art, gaddr<void>[10][3]);
CIV3_GLOBAL(popup_text_margins, popup_text_margins, int32_t[4]);
CIV3_GLOBAL_INIT(popup_text_flags, popup_text_flags, uint32_t[2], {10, 4});
CIV3_GLOBAL(popup_13dc, popup_13dc, gaddr<Surface>[3]);
CIV3_GLOBAL(popup_button_settings, popup_button_settings, int32_t[2]);
CIV3_GLOBAL(popup_parent, popup_parent, gaddr<Window>);
CIV3_GLOBAL(popup_button_images, popup_button_images, gaddr<Sprite>[2][3]);

} // namespace civ3::ui
