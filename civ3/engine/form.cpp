#include "civ3/engine/native/form.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/flc.h"

#include <algorithm>
#include "civ3/crt/runtime.h"


namespace {

using BackgroundHook = civ3::Code<void(civ3::gaddr<civ3::Form>, civ3::gaddr<const char>, uint32_t)>;
CIV3_GLOBAL(default_background_hook, popup_background_hook, BackgroundHook);

void vtables(civ3::Form form) {
	form.window().vtable() = CIV3_VTABLE(form_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(form_surface_vtable).addr;
}

void clear_frame(rc::Cpu& c, civ3::Form form) {
	form.draw_hook() = 0;
	form.window().minimum_frame_width() = 0;
	form.window().minimum_frame_height() = 0;
	for (uint32_t i = 0; i < 15; ++i) form.frame_sprites()[i] = 0;
	form.background_hook() = default_background_hook(c).get().addr;
}

} // namespace

civ3::Form civ3::engine::form_construct(rc::Cpu& c, const civ3::Form form) {
	civ3::direct<civ3::engine::window_construct>(c, civ3::Window(c, form.addr));
	direct<surface_construct>(c, form.surface());
	vtables(form);
	clear_frame(c, form);
	form.background_surface() = 0;
	return form;
}
CIV3_ADAPTER(form_construct, civ3::engine::form_construct);

uint32_t civ3::engine::form_destruct(rc::Cpu& c, const civ3::Form form) {
	vtables(form);
	form.draw_hook() = 0;
	direct<surface_destruct>(c, form.surface());
	return civ3::direct<civ3::engine::window_destruct>(c, civ3::Window(c, form.addr));
}
CIV3_ADAPTER(form_destruct, civ3::engine::form_destruct);

civ3::Form civ3::engine::form_delete(rc::Cpu& c, Form form, uint32_t flags) {
	direct<form_destruct>(c, form);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(form.addr));
	return form;
}
CIV3_ADAPTER(form_delete, civ3::engine::form_delete);

// The surface entry at 0x00603310 is reached with the embedded surface as this.
civ3::Form civ3::engine::form_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<form_delete>(c, Form::from_surface(surface), flags);
}
CIV3_ADAPTER(form_surface_delete, civ3::engine::form_surface_delete);

uint32_t civ3::engine::form_reset(rc::Cpu& c, const civ3::Form form) {
	civ3::direct<civ3::engine::window_reset>(c, civ3::Window(c, form.addr));
	direct<surface_release>(c, form.surface());
	clear_frame(c, form);
	if (const uint32_t background = form.background_surface()) {
		Surface(c, background).delete_owned(c, 1);
		form.background_surface() = 0;
	}
	return 0;
}
CIV3_ADAPTER(form_reset, civ3::engine::form_reset);

uint32_t civ3::engine::form_measure_frame(rc::Cpu& c, const civ3::Form form) {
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
CIV3_ADAPTER(form_measure_frame, civ3::engine::form_measure_frame);
