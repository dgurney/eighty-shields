#include "civ3/engine/native/form.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/flc.h"

#include <algorithm>
#include "civ3/crt/runtime.h"

namespace {

using BackgroundHook = civ3::Code<void(civ3::gaddr<civ3::Form>, civ3::gaddr<const char>, civ3::Surface)>;
CIV3_GLOBAL(default_background_hook, popup_background_hook, BackgroundHook);

void vtables(civ3::Form form) {
	form.window().vtable() = CIV3_VTABLE(form_vtable);
	form.surface().vtable() = CIV3_VTABLE(form_surface_vtable);
}

void clear_frame(civ3::Form form) {
	form.draw_hook() = 0;
	form.window().minimum_frame_width() = 0;
	form.window().minimum_frame_height() = 0;
	for (uint32_t i = 0; i < 15; ++i) form.frame_sprites()[i] = nullptr;
	form.background_hook() = default_background_hook().get();
}

} // namespace

civ3::Form civ3::engine::form_construct(const civ3::Form form) {
	civ3::engine::window_construct(form.as<civ3::Window>());
	surface_construct(form.surface());
	vtables(form);
	clear_frame(form);
	form.background_surface() = 0;
	return form;
}
uint32_t civ3::engine::form_destruct(const civ3::Form form) {
	vtables(form);
	form.draw_hook() = 0;
	surface_destruct(form.surface());
	return civ3::engine::window_destruct(form.as<civ3::Window>());
}
civ3::Form civ3::engine::form_delete(Form form, uint32_t flags) {
	form_destruct(form);
	if (flags & 1) crt::operator_delete(form.ptr());
	return form;
}
// The surface entry at 0x00603310 is reached with the embedded surface as this.
civ3::Form civ3::engine::form_surface_delete(Surface surface, uint32_t flags) {
	return form_delete(Form::from_surface(surface), flags);
}
uint32_t civ3::engine::form_reset(const civ3::Form form) {
	civ3::engine::window_reset(form.as<civ3::Window>());
	surface_release(form.surface());
	clear_frame(form);
	if (const Surface background = *form.background_surface()) {
		background.delete_owned(1);
		form.background_surface() = 0;
	}
	return 0;
}
uint32_t civ3::engine::form_measure_frame(const civ3::Form form) {
	const uint32_t first = form.window().flags() & 0x10 ? 0 : 8;
	const uint32_t second = first ? 9 : 2;
	const civ3::Sprite top_left = *form.frame_sprites()[first], top_right = *form.frame_sprites()[second];
	const civ3::Sprite bottom_left = *form.frame_sprites()[1], bottom_right = *form.frame_sprites()[3];
	if (!top_left || !top_right || !bottom_left || !bottom_right) return 0;
	const civ3::Sprite tl = top_left, tr = top_right, bl = bottom_left, br = bottom_right;
	const auto sum = [](int32_t a, int32_t b) {
		return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b));
	};
	form.window().minimum_frame_width() = std::max(sum(tl.width(), tr.width()), sum(bl.width(), br.width()));
	form.window().minimum_frame_height() = std::max(sum(tl.height(), bl.height()), sum(tr.height(), br.height()));
	return 0;
}
