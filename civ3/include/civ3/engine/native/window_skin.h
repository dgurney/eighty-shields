#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/art_assets.h"

namespace civ3::engine {

CIV3_GLOBAL(window_frame_defaults, window_frame_defaults, gaddr<Sprite>[11]);
CIV3_GLOBAL_INIT(window_frame_initial, window_frame_initial, gaddr<Sprite>[11],
                 {global_ptr<&art_assets::popup_border_top_left>(), global_ptr<&art_assets::popup_border_top_right>(),
                  global_ptr<&art_assets::popup_border_bottom_left>(),
                  global_ptr<&art_assets::popup_border_bottom_right>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_left>(), global_ptr<&art_assets::popup_border_right>(),
                  global_ptr<&art_assets::popup_border_bottom>(), global_ptr<&art_assets::popup_border_top>(),
                  global_ptr<&art_assets::popup_border_top_left>(),
                  global_ptr<&art_assets::popup_border_top_right>()});

void window_frame_set_defaults(rc::Cpu& c, gaddr<const gaddr<Sprite>> source);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::window_frame_set_defaults, window_frame_set_defaults);
