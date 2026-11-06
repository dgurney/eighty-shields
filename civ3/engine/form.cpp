#include "civ3/ui/controls.h"
#include "civ3/engine/flc.h"

#include <algorithm>
#include "civ3/crt/runtime.h"

CIV3_RECOMPILED(window_construct);
CIV3_RECOMPILED(window_destruct);
CIV3_RECOMPILED(window_reset);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(form_delete);

namespace {

void vtables(civ3::Form form) {
	form.window().vtable() = civ3::globals::form_vtable;
	form.surface().vtable() = civ3::globals::form_surface_vtable;
}

void clear_frame(rc::Cpu& c, civ3::Form form) {
	form.draw_hook() = 0;
	form.window().minimum_frame_width() = 0;
	form.window().minimum_frame_height() = 0;
	for (uint32_t i = 0; i < 15; ++i) form.frame_sprites()[i] = 0;
	form.background_hook() = rc::rd32(c.mem, civ3::globals::popup_background_hook);
}

} // namespace

CIV3_THISCALL(popup_part_construct, 0) {
	const civ3::Form form(c, c.ecx);
	civ3::call_method(c, civ3_window_construct, form.addr);
	civ3::call_method(c, civ3_surface_construct, form.surface().addr);
	vtables(form);
	clear_frame(c, form);
	form.background_surface() = 0;
	return form.addr;
}

CIV3_THISCALL(popup_part_destruct, 0) {
	const civ3::Form form(c, c.ecx);
	vtables(form);
	form.draw_hook() = 0;
	civ3::call_method(c, civ3_surface_destruct, form.surface().addr);
	return civ3::call_method(c, civ3_window_destruct, form.addr);
}

CIV3_THISCALL(form_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_popup_part_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}

CIV3_THISCALL(form_surface_delete, 1) {
	const uint32_t self = c.ecx - civ3::Form::surface_at, flags = A(0);
	return civ3::call_method(c, civ3_form_delete, self, {flags});
}

CIV3_THISCALL(cursor_refresh, 0) {
	const civ3::Form form(c, c.ecx);
	civ3::call_method(c, civ3_window_reset, form.addr);
	civ3::call_method(c, civ3_surface_release, form.surface().addr);
	clear_frame(c, form);
	if (const uint32_t background = form.background_surface()) {
		civ3::call_virtual(c, background, 0x0c, {1});
		form.background_surface() = 0;
	}
	return 0;
}

CIV3_THISCALL(form_measure_frame, 0) {
	const civ3::Form form(c, c.ecx);
	const uint32_t first = form.window().flags() & 0x10 ? 0 : 8;
	const uint32_t second = first ? 9 : 2;
	const uint32_t top_left = form.frame_sprites()[first], top_right = form.frame_sprites()[second];
	const uint32_t bottom_left = form.frame_sprites()[1], bottom_right = form.frame_sprites()[3];
	if (!top_left || !top_right || !bottom_left || !bottom_right) return 0;
	const civ3::Sprite tl(c, top_left), tr(c, top_right), bl(c, bottom_left), br(c, bottom_right);
	const auto sum = [](int32_t a, int32_t b) {
		return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b));
	};
	form.window().minimum_frame_width() = std::max(sum(tl.width(), tr.width()), sum(bl.width(), br.width()));
	form.window().minimum_frame_height() = std::max(sum(tl.height(), bl.height()), sum(tr.height(), br.height()));
	return 0;
}
