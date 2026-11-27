#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Form form_construct(civ3::Form form);
uint32_t form_destruct(civ3::Form form);
uint32_t form_reset(civ3::Form form);
uint32_t form_measure_frame(civ3::Form form);

civ3::Form form_delete(civ3::Form form, uint32_t flags);
civ3::Form form_surface_delete(civ3::Surface surface, uint32_t flags);

void form_blit_rect(Form, UiRect);
void form_draw_to_screen(Form, UiRect);
uint32_t form_resize_surface(Form, uint32_t how, uint32_t width, uint32_t height);
uint32_t form_draw_frame_parts(civ3::Form form, int32_t which);

} // namespace civ3::engine

