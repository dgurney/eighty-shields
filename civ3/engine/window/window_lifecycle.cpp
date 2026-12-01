#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/state.h"
#include "civ3/engine/window_defaults.h"
#include "civ3/ui/control_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"

#include <unordered_set>

namespace {

// The windows that have ended. A window's destructor resets its children,
// but as the original's it skips every other one as they take themselves
// out of its list, so a child can outlive its parent and still name it. The
// original's reset of that child later calls the ended parent's
// remove_child, which finds no child there (the parent's reset left its
// count 0) and at most shrinks the parent's array, which nothing reads
// again; the rewrite does not reach into an ended window for it.
// Never destroyed: the game's own exit destroys windows after the host's
// statics are gone.
std::unordered_set<const civ3::Window*>& ended_windows() {
	static auto* const windows = new std::unordered_set<const civ3::Window*>;
	return *windows;
}


void defaults(civ3::Window* window) {
	civ3::WindowResourceDefaults* resources = &civ3::window_resources();
	civ3::WindowFrameDefaults* frame = &civ3::window_frame_settings();
	window->title_font = resources->title_font;
	window->background_sprite = resources->background_sprite;
	window->background_color = frame->background_color;
	window->title_colors[0] = static_cast<int32_t>(resources->title_color);
	for (uint32_t i = 0; i < 3; ++i) window->title_colors[static_cast<int32_t>(i + 1)] = frame->title_colors[i];
	window->frame_width = frame->title_height;
	window->frame_top = frame->border;
	window->frame_bottom = frame->bottom_border;
	window->frame_light = frame->frame_light;
	window->frame_dark = resources->frame_dark;
	window->frame_margin = frame->margin;
}

void rectangle(civ3::UiRect* rect) {
	rect->left = 0;
	rect->top = 0;
	rect->right = 0;
	rect->bottom = 0;
}

void clear_geometry(civ3::Window* window) {
	window->area_left = 0;
	window->area_top = 0;
	window->area_right = 0;
	window->area_bottom = 0;
	window->left = 0;
	window->top = 0;
	window->right = 0;
	window->bottom = 0;
	rectangle(&window->initial_area);
	window->caption_hit_height = 0;
	window->resize_hit_width = 0;
	for (uint32_t i = 0; i < 4; ++i) window->resize_parameters[i] = 1;
}

void clear_cursor(civ3::Window* window) {
	window->cursor_flags = 0;
	window->cursor_image = 0;
	window->cursor_x = 0;
	window->cursor_y = 0;
	window->cursor_214 = 0;
	window->system_cursor = 0;
	window->layout_state = 0;
}

void clear_input(civ3::Window* window) {
	window->resize_callback = nullptr;
	window->unknown_234 = 0;
	window->unknown_238 = nullptr;
	for (uint32_t i = 0; i < 11; ++i) window->input_callbacks[i] = nullptr;
	window->unknown_268 = 0;
}

void clear_fields(civ3::Window* window) {
	window->flags = 0;
	window->style = 0;
	window->blit_alpha = 0;
	window->blit_filter = 0;
	window->blit_shade = 0;
	window->routing_root = window;
	for (uint32_t i = 0; i < 2; ++i) window->routing_related[i] = 0;
	window->parent = 0;
	window->refreshed_with = 0;
	window->client_background_color = 0;
	window->client_background_surface = nullptr;
	window->center_client_background = 1;
	window->minimum_frame_width = 0;
	window->minimum_frame_height = 0;
	clear_geometry(window);
	clear_cursor(window);
	clear_input(window);
	window->state = 2;
	window->descendant_count = 0;
	defaults(window);
}

} // namespace

// The window: its hooks, hit regions and control list, then its fields.
civ3::Window::Window() {
	Window* window = this;
	ended_windows().erase(window);
	clear_fields(window);
	window->descendants = 0;
	window->descendant_capacity = 0;
	window->title = 0;
	for (uint32_t i = 0; i < 3; ++i) window->caption_buttons[i] = 0;
	for (uint32_t i = 0; i < 4; ++i) window->frame_surfaces[i] = 0;
	window->companion = 0;
	window->title_indent = 0;
	window->scroll_v = 0;
	window->scroll_h = 0;
}
uint32_t civ3::Window::reset_window() {
	Window* window = this;
	civ3::ui::region_map_clear(&window->regions);
	engine::WindowSystemState* state = &engine::window_system();
	Window* first = state->hovered_window;
	Window* hovered = first ? first : state->secondary_hovered_window;
	if (hovered == window || window->Window::contains(hovered)) {
		state->hovered_window = nullptr;
		state->secondary_hovered_window = nullptr;
	}
	if (state->input_holder == window) {
		state->input_holder = nullptr;
		window->released();
	}
	if (state->secondary_input_holder == window) state->secondary_input_holder = nullptr;
	if (civ3::tooltip_owner() == window) engine::tooltip_hide();
	if (state->moved_over == window) state->moved_over = nullptr;
	window->close();
	for (civ3::Window** bar : {&window->scroll_v, &window->scroll_h}) {
		if (!*bar) continue;
		if (window->flags & 0x40) *bar = window->detach_scroll_bar(*bar);
		if (*bar) {
			(*bar)->delete_instance(1);
			*bar = nullptr;
		}
	}
	if (window->flags & 0x100000) window->Window::unregister_control();
	// A child reset can remove itself and shorten this very array. The
	// original advances its index anyway, so retain that iteration order.
	for (int32_t i = 0; i < window->descendant_count; ++i)
		static_cast<civ3::Window*>(window->descendants[i])->Window::reset_window();
	if (Window* parent = static_cast<Window*>(window->parent)) {
		if (!ended_windows().contains(parent)) parent->Window::remove_child(window);
	} else {
		civ3::engine::window_unregister_root(window);
	}
	window->parent = 0;
	window->layout_state = 0;
	for (uint32_t i = 0; i < 2; ++i) window->routing_related[i] = 0;
	window->minimum_frame_width = 0;
	window->minimum_frame_height = 0;
	window->routing_root = window;
	clear_cursor(window);
	window->refreshed_with = 0;
	civ3::ui::clear_control_list(&window->controls);
	window->client_background_surface = nullptr;
	window->center_client_background = 1;
	defaults(window);
	if (char* const title = window->title) {
		civ3::crt::free(title);
		window->title = 0;
	}
	for (uint32_t i = 0; i < 3; ++i) {
		if (Window* button = window->caption_buttons[i]) {
			button->delete_instance(1);
			window->caption_buttons[i] = 0;
		}
	}
	window->client_background_color = 0;
	window->flags = 0;
	clear_geometry(window);
	clear_input(window);
	window->state = 2;
	window->style = 0;
	window->blit_alpha = 0;
	window->blit_filter = 0;
	window->blit_shade = 0;
	window->descendant_count = 0;
	for (uint32_t i = 0; i < 4; ++i) {
		if (Surface* surface = window->frame_surfaces[i]) {
			surface->delete_owned(1);
			window->frame_surfaces[i] = 0;
		}
	}
	static_cast<WindowHooks*>(window)->WindowHooks::reset_hooks();
	return 0u;
}
// The destructor: the reset, then the control list's, the regions' and the
// hooks' destructors.
civ3::Window::~Window() {
	Window::reset_window();
	ended_windows().insert(this);
}
void civ3::Window::delete_instance(uint32_t flags) {
	Window* window = this;
	window->~Window();
	if (flags & 1) crt::operator_delete(window);
}
void civ3::WindowHooks::delete_instance(uint32_t flags) {
	WindowHooks* hooks = this;
	hooks->~WindowHooks();
	if (flags & 1) crt::operator_delete(hooks);
}
