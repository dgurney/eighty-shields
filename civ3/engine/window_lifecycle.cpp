#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/window_defaults.h"
#include "civ3/ui/control_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"


namespace {

CIV3_GLOBAL(window_resources, window_resource_defaults, civ3::WindowResourceDefaults);
CIV3_GLOBAL(window_frame, window_frame_settings, civ3::WindowFrameDefaults);
CIV3_GLOBAL(tooltip_owner, tooltip_owner, civ3::gaddr<civ3::Window>);

void defaults(rc::Cpu& c, civ3::Window window) {
	const civ3::WindowResourceDefaults resources = window_resources(c);
	const civ3::WindowFrameDefaults frame = window_frame(c);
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
	window.resize_callback() = nullptr;
	window.unknown_234() = 0;
	window.unknown_238() = 0;
	for (uint32_t i = 0; i < 11; ++i) window.input_callbacks()[i] = 0;
	window.unknown_268() = 0;
}

void clear_fields(rc::Cpu& c, civ3::Window window) {
	window.flags() = 0;
	window.style() = 0;
	window.blit_alpha() = 0;
	window.blit_filter() = 0;
	window.blit_shade() = 0;
	window.routing_root() = window.addr;
	for (uint32_t i = 0; i < 2; ++i) window.routing_related()[i] = 0;
	window.parent() = 0;
	window.refreshed_with() = 0;
	window.client_background_color() = 0;
	window.client_background_surface() = nullptr;
	window.center_client_background() = 1;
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

civ3::Window civ3::engine::window_construct(rc::Cpu& c, const civ3::Window window) {
	direct<window_hooks_construct>(c, WindowHooks(c, window.addr));
	civ3::direct<civ3::ui::table_construct>(c, window.regions());
	const civ3::ControlList controls = window.controls();
	controls.vtable() = CIV3_VTABLE(control_list_vtable);
	controls.first() = 0;
	controls.cursor() = 0;
	controls.count() = 0;
	controls.index() = 0;
	controls.arena() = 0;
	window.vtable() = CIV3_VTABLE(window_vtable).addr;
	clear_fields(c, window);
	window.descendants().set(0);
	window.descendant_capacity() = 0;
	window.title().set(0);
	for (uint32_t i = 0; i < 3; ++i) window.caption_buttons()[i] = 0;
	for (uint32_t i = 0; i < 4; ++i) window.frame_surfaces()[i] = 0;
	window.companion() = 0;
	window.title_indent() = 0;
	window.scroll_v() = 0;
	window.scroll_h() = 0;
	return window;
}
CIV3_ADAPTER(window_construct, civ3::engine::window_construct);

uint32_t civ3::engine::window_reset(rc::Cpu& c, const civ3::Window window) {
	civ3::direct<civ3::ui::region_map_clear>(c, window.regions());
	const WindowSystemState state = window_system(c);
	const Window first = *state.hovered_window();
	const Window hovered = first ? first : *state.secondary_hovered_window();
	if (hovered == window || direct<window_contains>(c, window, hovered)) {
		state.hovered_window() = nullptr;
		state.secondary_hovered_window() = nullptr;
	}
	if (*state.input_holder() == window) {
		state.input_holder() = nullptr;
		window.released(c);
	}
	if (*state.secondary_input_holder() == window) state.secondary_input_holder() = nullptr;
	if (*tooltip_owner(c) == window) direct<tooltip_hide>(c);
	if (*state.moved_over() == window) state.moved_over() = nullptr;
	window.close(c);
	for (civ3::Field<uint32_t> bar : {window.scroll_v(), window.scroll_h()}) {
		if (!bar) continue;
		if (window.flags() & 0x40) bar = window.detach_scroll_bar(c, gaddr<Window>(bar.get())).addr;
		if (bar) {
			Window(c, bar.get()).delete_instance(c, 1);
			bar = 0;
		}
	}
	if (window.flags() & 0x100000) direct<window_unregister_control>(c, window);
	// A child reset can remove itself and shorten this very array. The
	// original advances its index anyway, so retain that iteration order.
	for (int32_t i = 0; i < window.descendant_count(); ++i)
		civ3::direct<civ3::engine::window_reset>(c, civ3::Window(c, window.descendants()[i]));
	if (const uint32_t parent = window.parent()) direct<window_remove_child>(c, Window(c, parent), window);
	else civ3::direct<civ3::engine::window_unregister_root>(c, window.addr);
	window.parent() = 0;
	window.layout_state() = 0;
	for (uint32_t i = 0; i < 2; ++i) window.routing_related()[i] = 0;
	window.minimum_frame_width() = 0;
	window.minimum_frame_height() = 0;
	window.routing_root() = window.addr;
	clear_cursor(window);
	window.refreshed_with() = 0;
	civ3::ui::clear_control_list(c, window.controls());
	window.client_background_surface() = nullptr;
	window.center_client_background() = 1;
	defaults(c, window);
	if (const uint32_t title = window.title().get()) {
		civ3::direct<civ3::crt::free>(c, title);
		window.title().set(0);
	}
	for (uint32_t i = 0; i < 3; ++i) {
		if (const uint32_t button = window.caption_buttons()[i]) {
			Window(c, button).delete_instance(c, 1);
			window.caption_buttons()[i] = 0;
		}
	}
	window.client_background_color() = 0;
	window.flags() = 0;
	clear_geometry(window);
	clear_input(window);
	window.state() = 2;
	window.style() = 0;
	window.blit_alpha() = 0;
	window.blit_filter() = 0;
	window.blit_shade() = 0;
	window.descendant_count() = 0;
	for (uint32_t i = 0; i < 4; ++i) {
		if (const uint32_t surface = window.frame_surfaces()[i]) {
			Surface(c, surface).delete_owned(c, 1);
			window.frame_surfaces()[i] = 0;
		}
	}
	direct<window_hooks_reset>(c, WindowHooks(c, window.addr));
	return previous_result(c);
}
CIV3_ADAPTER(window_reset, civ3::engine::window_reset);

uint32_t civ3::engine::window_destruct(rc::Cpu& c, const civ3::Window window) {
	window.vtable() = CIV3_VTABLE(window_vtable).addr;
	civ3::direct<civ3::engine::window_reset>(c, civ3::Window(c, window.addr));
	window.controls().vtable() = CIV3_VTABLE(control_list_vtable);
	civ3::ui::clear_control_list(c, window.controls());
	civ3::direct<civ3::ui::table_destruct>(c, window.regions());
	window.vtable() = CIV3_VTABLE(window_hooks_vtable).addr;
	direct<window_hooks_reset>(c, WindowHooks(c, window.addr));
	return previous_result(c);
}
CIV3_ADAPTER(window_destruct, civ3::engine::window_destruct);

civ3::Window civ3::engine::window_delete(rc::Cpu& c, Window window, uint32_t flags) {
	direct<window_destruct>(c, window);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(window.addr));
	return window;
}
CIV3_ADAPTER(window_delete, civ3::engine::window_delete);

uint32_t civ3::engine::window_hooks_destruct(rc::Cpu& c, const civ3::WindowHooks hooks) {
	hooks.vtable() = CIV3_VTABLE(window_hooks_vtable);
	direct<window_hooks_reset>(c, hooks);
	return previous_result(c);
}
CIV3_ADAPTER(window_hooks_destruct, civ3::engine::window_hooks_destruct);

civ3::WindowHooks civ3::engine::window_hooks_delete(rc::Cpu& c, WindowHooks hooks, uint32_t flags) {
	hooks.vtable() = CIV3_VTABLE(window_hooks_vtable);
	direct<window_hooks_reset>(c, hooks);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(hooks.addr));
	return hooks;
}
CIV3_ADAPTER(window_hooks_delete, civ3::engine::window_hooks_delete);
