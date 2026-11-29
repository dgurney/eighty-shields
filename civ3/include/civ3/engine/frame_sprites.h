// The sprites of a window's frame, which the windows take as their
// defaults (window_frame_initial) and the interface's art loader fills.
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

namespace civ3::art_assets {

CIV3_GLOBAL(popup_border_bottom, popup_border_bottom, Sprite);
CIV3_GLOBAL(popup_border_bottom_left, popup_border_bottom_left, Sprite);
CIV3_GLOBAL(popup_border_bottom_right, popup_border_bottom_right, Sprite);
CIV3_GLOBAL(popup_border_left, popup_border_left, Sprite);
CIV3_GLOBAL(popup_border_right, popup_border_right, Sprite);
CIV3_GLOBAL(popup_border_top, popup_border_top, Sprite);
CIV3_GLOBAL(popup_border_top_left, popup_border_top_left, Sprite);
CIV3_GLOBAL(popup_border_top_right, popup_border_top_right, Sprite);

} // namespace civ3::art_assets
