#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Form form_construct(rc::Cpu& c, civ3::Form form);
uint32_t form_destruct(rc::Cpu& c, civ3::Form form);
uint32_t form_reset(rc::Cpu& c, civ3::Form form);
uint32_t form_measure_frame(rc::Cpu& c, civ3::Form form);

civ3::Form form_delete(rc::Cpu& c, civ3::Form form, uint32_t flags);
civ3::Form form_surface_delete(rc::Cpu& c, civ3::Surface surface, uint32_t flags);

void form_blit_rect(rc::Cpu&, Form, UiRect);
void form_draw_to_screen(rc::Cpu&, Form, UiRect);
uint32_t form_resize_surface(rc::Cpu&, Form, uint32_t how, uint32_t width, uint32_t height);
uint32_t form_draw_frame_parts(rc::Cpu& c, civ3::Form form, int32_t which);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::form_construct, form_construct);
CIV3_NATIVE(thiscall, civ3::engine::form_destruct, form_destruct);
CIV3_NATIVE(thiscall, civ3::engine::form_reset, form_reset);
CIV3_NATIVE(thiscall, civ3::engine::form_measure_frame, form_measure_frame);
CIV3_NATIVE(thiscall, civ3::engine::form_delete, form_delete);
CIV3_NATIVE(thiscall, civ3::engine::form_surface_delete, form_surface_delete);

CIV3_NATIVE(thiscall, civ3::engine::form_draw_frame_parts, form_draw_frame_parts);
CIV3_NATIVE(thiscall, civ3::engine::form_blit_rect, form_blit_rect);
CIV3_NATIVE(thiscall, civ3::engine::form_draw_to_screen, form_draw_to_screen);
CIV3_NATIVE(thiscall, civ3::engine::form_resize_surface, form_resize_surface);
