#include "civ3/ui/controls.h"
#include "civ3/ui/window_defaults.h"
#include "civ3/ui/control_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window_hooks.h"

CIV3_HAND_WRITTEN(window_hooks_construct);
CIV3_HAND_WRITTEN(table_construct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(region_map_clear);
CIV3_HAND_WRITTEN(window_hooks_reset);
CIV3_HAND_WRITTEN(window_contains);
CIV3_HAND_WRITTEN(window_reset);
CIV3_HAND_WRITTEN(window_destruct);
CIV3_HAND_WRITTEN(window_unregister_control);
CIV3_HAND_WRITTEN(window_remove_child);
CIV3_RECOMPILED(window_unregister_root);
CIV3_RECOMPILED(tooltip_hide);

namespace {

void defaults(rc::Cpu& c, civ3::Window window) {
	const civ3::WindowResourceDefaults resources(c, civ3::globals::window_resource_defaults);
	const civ3::WindowFrameDefaults frame(c, civ3::globals::window_frame_settings);
	window.title_font() = resources.title_font();
	window.background_sprite() = resources.background_sprite();
	window.background_color() = frame.background_color();
	window.title_colors()[0] = static_cast<int32_t>(resources.title_color().get());
	for (uint32_t i = 0; i < 3; ++i) window.title_colors()[i + 1] = frame.title_colors()[i];
	window.frame_width() = frame.title_height();
	window.frame_top() = frame.border();
	window.frame_bottom() = frame.bottom_border();
	window.frame_light() = frame.frame_light();
	window.frame_dark() = resources.frame_dark();
	window.frame_margin() = frame.margin();
}

void rectangle(civ3::UiRect rect) {
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = 0;
	rect.bottom() = 0;
}

void clear_geometry(civ3::Window window) {
	window.area_left() = 0;
	window.area_top() = 0;
	window.area_right() = 0;
	window.area_bottom() = 0;
	window.left() = 0;
	window.top() = 0;
	window.right() = 0;
	window.bottom() = 0;
	rectangle(window.initial_area());
	window.caption_hit_height() = 0;
	window.resize_hit_width() = 0;
	for (uint32_t i = 0; i < 4; ++i) window.resize_parameters()[i] = 1;
}

void clear_cursor(civ3::Window window) {
	window.cursor_flags() = 0;
	window.cursor_image() = 0;
	window.cursor_x() = 0;
	window.cursor_y() = 0;
	window.cursor_214() = 0;
	window.system_cursor() = 0;
	window.layout_state() = 0;
}

void clear_input(civ3::Window window) {
	window.resize_callback() = 0;
	window.unknown_234() = 0;
	window.unknown_238() = 0;
	for (uint32_t i = 0; i < 11; ++i) window.input_callbacks()[i] = 0;
	window.unknown_268() = 0;
}

void clear_fields(rc::Cpu& c, civ3::Window window) {
	window.flags() = 0;
	window.style() = 0;
	for (uint32_t i = 0; i < 3; ++i) window.routing_args()[i] = 0;
	window.routing_root() = window.addr;
	for (uint32_t i = 0; i < 2; ++i) window.routing_related()[i] = 0;
	window.parent() = 0;
	window.refreshed_with() = 0;
	window.unknown_160() = 0;
	window.unknown_19c() = 0;
	window.unknown_1a0() = 1;
	window.minimum_frame_width() = 0;
	window.minimum_frame_height() = 0;
	clear_geometry(window);
	clear_cursor(window);
	clear_input(window);
	window.state() = 2;
	window.descendant_count() = 0;
	defaults(c, window);
}

} // namespace

CIV3_THISCALL(window_construct, 0) {
	const civ3::Window window(c, c.ecx);
	civ3::call_method(c, civ3_window_hooks_construct, window.addr);
	civ3::call_method(c, civ3_table_construct, window.regions().addr);
	const civ3::ControlList controls = window.controls();
	controls.vtable() = civ3::globals::control_list_vtable;
	controls.first() = 0;
	controls.cursor() = 0;
	controls.count() = 0;
	controls.index() = 0;
	controls.arena() = 0;
	window.vtable() = civ3::globals::window_vtable;
	clear_fields(c, window);
	window.descendants().set(0);
	window.descendant_capacity() = 0;
	window.title().set(0);
	for (uint32_t i = 0; i < 3; ++i) window.caption_buttons()[i] = 0;
	for (uint32_t i = 0; i < 4; ++i) window.frame_surfaces()[i] = 0;
	window.unknown_12c() = 0;
	window.title_indent() = 0;
	window.scroll_v() = 0;
	window.scroll_h() = 0;
	return window.addr;
}

CIV3_THISCALL(window_reset, 0) {
	const civ3::Window window(c, c.ecx);
	civ3::call_method(c, civ3_region_map_clear, window.regions().addr);
	const uint32_t first_hovered = rc::rd32(c.mem, civ3::globals::engine_hovered_window);
	const uint32_t hovered = first_hovered ? first_hovered : rc::rd32(c.mem, civ3::globals::engine_hovered_window2);
	if (hovered == window.addr || civ3::call_method(c, civ3_window_contains, window.addr, {hovered})) {
		rc::wr32(c.mem, civ3::globals::engine_hovered_window, 0);
		rc::wr32(c.mem, civ3::globals::engine_hovered_window2, 0);
	}
	constexpr uint32_t input = civ3::globals::ui_defaults + civ3::ui::window_state::input;
	constexpr uint32_t input2 = civ3::globals::ui_defaults + civ3::ui::window_state::input2;
	if (rc::rd32(c.mem, input) == window.addr) {
		rc::wr32(c.mem, input, 0);
		civ3::call_virtual(c, window.addr, civ3::Window::released);
	}
	if (rc::rd32(c.mem, input2) == window.addr) rc::wr32(c.mem, input2, 0);
	if (rc::rd32(c.mem, civ3::globals::tooltip_owner) == window.addr) civ3::call(c, civ3_tooltip_hide);
	if (rc::rd32(c.mem, civ3::globals::ui_defaults + 0x28) == window.addr)
		rc::wr32(c.mem, civ3::globals::ui_defaults + 0x28, 0);
	civ3::call_virtual(c, window.addr, civ3::Window::close);
	for (civ3::Field<uint32_t> bar : {window.scroll_v(), window.scroll_h()}) {
		if (!bar) continue;
		if (window.flags() & 0x40) bar = civ3::call_virtual(c, window.addr, 0x1c, {bar.get()});
		if (bar) {
			civ3::call_virtual(c, bar, 0, {1});
			bar = 0;
		}
	}
	if (window.flags() & 0x100000) civ3::call_method(c, civ3_window_unregister_control, window.addr);
	// A child reset can remove itself and shorten this very array. The
	// original advances its index anyway, so retain that iteration order.
	for (int32_t i = 0; i < window.descendant_count(); ++i)
		civ3::call_method(c, civ3_window_reset, window.descendants()[i]);
	if (const uint32_t parent = window.parent()) civ3::call_method(c, civ3_window_remove_child, parent, {window.addr});
	else civ3::call(c, civ3_window_unregister_root, {window.addr});
	window.parent() = 0;
	window.layout_state() = 0;
	for (uint32_t i = 0; i < 2; ++i) window.routing_related()[i] = 0;
	window.minimum_frame_width() = 0;
	window.minimum_frame_height() = 0;
	window.routing_root() = window.addr;
	clear_cursor(window);
	window.refreshed_with() = 0;
	civ3::ui::clear_control_list(c, window.controls());
	window.unknown_19c() = 0;
	window.unknown_1a0() = 1;
	defaults(c, window);
	if (const uint32_t title = window.title().get()) {
		civ3::direct<civ3::crt::free>(c, title);
		window.title().set(0);
	}
	for (uint32_t i = 0; i < 3; ++i) {
		if (const uint32_t button = window.caption_buttons()[i]) {
			civ3::call_virtual(c, button, 0, {1});
			window.caption_buttons()[i] = 0;
		}
	}
	window.unknown_160() = 0;
	window.flags() = 0;
	clear_geometry(window);
	clear_input(window);
	window.state() = 2;
	window.style() = 0;
	for (uint32_t i = 0; i < 3; ++i) window.routing_args()[i] = 0;
	window.descendant_count() = 0;
	for (uint32_t i = 0; i < 4; ++i) {
		if (const uint32_t surface = window.frame_surfaces()[i]) {
			civ3::call_virtual(c, surface, 0x0c, {1});
			window.frame_surfaces()[i] = 0;
		}
	}
	return civ3::call_method(c, civ3_window_hooks_reset, window.addr);
}

CIV3_THISCALL(window_destruct, 0) {
	const civ3::Window window(c, c.ecx);
	window.vtable() = civ3::globals::window_vtable;
	civ3::call_method(c, civ3_window_reset, window.addr);
	window.controls().vtable() = civ3::globals::control_list_vtable;
	civ3::ui::clear_control_list(c, window.controls());
	civ3::call_method(c, civ3_table_destruct, window.regions().addr);
	window.vtable() = civ3::globals::window_hooks_vtable;
	return civ3::call_method(c, civ3_window_hooks_reset, window.addr);
}

CIV3_THISCALL(window_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_window_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}

CIV3_THISCALL(window_hooks_destruct, 0) {
	const civ3::WindowHooks hooks(c, c.ecx);
	hooks.vtable() = civ3::globals::window_hooks_vtable;
	return civ3::call_method(c, civ3_window_hooks_reset, hooks.addr);
}

CIV3_THISCALL(window_hooks_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::WindowHooks(c, self).vtable() = civ3::globals::window_hooks_vtable;
	civ3::call_method(c, civ3_window_hooks_reset, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
