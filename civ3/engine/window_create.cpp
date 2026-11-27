// Making a window: its frame's four surfaces, its place (negative coordinates
// count from its parent's or the screen's far side), its registration as a
// root or a child, its frame and client rectangles, its title and frame, its
// scroll bars; a form's frame sprites, background surface and its own surface
// at its client size.
#include "civ3/crt/host.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/window_control_registration.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_lifecycle.h"
#include "civ3/engine/native/window_manager.h"

namespace {
namespace source_literals {

CIV3_STRING(str_increase_max_parents, "Increase #define MAX_PARENTS");
CIV3_STRING(str_too_many_parents, "Too many parents");

} // namespace source_literals
} // namespace

#include "platform/dialog.h"
#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"


namespace {

CIV3_GLOBAL(root_window_count, window_root_count, int32_t);
CIV3_GLOBAL(frame_sprite_defaults, window_frame_defaults, civ3::gaddr<civ3::Sprite>[11]);
CIV3_GLOBAL(window_handling, window_handling, civ3::gaddr<civ3::Window>);
CIV3_GLOBAL(window_palette, window_palette, civ3::gaddr<civ3::Palette>);

using civ3::Form;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }

// A new object of this view's layout, or the null view if its heap allocation fails.
template <class View, auto Construct>
View make(rc::Cpu& c) {
	const civ3::gaddr<void> memory = civ3::direct<civ3::crt::operator_new>(c, sizeof(typename View::Layout));
	const View view = View(c, memory.as<View>());
	return view ? civ3::direct<Construct>(c, view) : view;
}

constexpr int32_t out_of_memory = 4, not_a_form = 3;
// The roots' array's size (MAX_PARENTS).
constexpr int32_t max_roots = 0x80;

} // namespace

// A window made (x, y, width, height, title, flags, parent, refreshed_with,
// frame): the result 0, or 4 without memory, 3 for a form's flags
// (0xf0000000) on a plain window, or refreshed_with's slot 0x170's error.
// Its four frame surfaces first; then its place, where a negative x or y
// counts from the far side of its parent's area or of the screen, and a
// window without a parent takes the host window (window_host) as its
// parent; its registration in its parent, or as a root (the program ends
// with a message where there are already 0x80); its style's frame bit 2
// (flags 0x1d, not 0x80); its outer and client rectangles; its title and
// frame (slot 0x134); refreshed_with told (slot 0x170); its caption's and
// resize edge's heights; its scroll bars (flags 4 and 8), its own (slot
// 0x18) for flag 0x40; its caption buttons released; it becomes the
// dispatch's window, a control of its parent for flag 0x100000, and made.
uint32_t civ3::engine::window_create_base(rc::Cpu& c, Window w, int32_t x, int32_t y, int32_t width, int32_t height,
                                          gaddr<const char> title, uint32_t flags, Window parent, Window refreshed,
                                          WindowFrameMetrics frame) {
	direct<window_reset>(c, w);
	if (frame) {
		w.frame_width() = frame.title_height();
		w.frame_top() = frame.border();
		w.frame_bottom() = frame.bottom_border();
	}
	w.state() |= Window::opened;
	for (uint32_t i = 0; i < 4; ++i) {
		const Surface surface = make<Surface, surface_construct>(c);
		w.frame_surfaces()[i] = surface;
		if (!surface) return out_of_memory;
	}
	if ((flags & 0xf0000000) && !w.has_drawing_surface(c)) return not_a_form;
	if (flags & 0x80000) flags |= 0x20;
	const Ptr<WindowGraphics> graphics = window_graphics(c);
	if (x < 0) {
		if (parent) {
			x = s(u(x) + (u(parent.area_right()) - u(parent.area_left()) - u(width)));
		} else if (graphics) {
			x = s(u(x) + (graphics->width(c) - u(width)));
		} else {
			x = s(u(x) - u(width));
		}
	}
	if (y < 0) {
		if (parent) {
			y = s(u(y) + (u(parent.area_bottom()) - u(parent.area_top()) - u(height)));
		} else if (graphics) {
			y = s(u(y) + (graphics->height(c) - u(height)));
		} else {
			y = s(u(y) - u(height));
		}
	}
	if (!parent) parent = *host_window(c);
	w.flags() = flags;
	w.parent() = parent.as<Form>();
	w.refreshed_with() = refreshed;
	if (title && Bytes(c, title).at<uint8_t>(0) && !(flags & 0x400080)) w.flags() = flags | 0x10;
	if (parent) {
		direct<window_add_child>(c, parent, w);
	} else {
		if (root_window_count(c) == max_roots) {
			direct<window_reset>(c, w);
			platform::dialog::message(c, 0, civ3::host_text(c, ::source_literals::str_too_many_parents.ptr()), civ3::host_text(c, ::source_literals::str_increase_max_parents.ptr()), 0);
			civ3::direct<civ3::crt::exit>(c, 4);
		}
		civ3::direct<civ3::engine::window_register_root>(c, w);
	}
	if (const uint32_t f = w.flags(); (f & 0x80) || !(f & 0x1d)) {
		w.style() &= ~Window::child;
		w.flags() = f & 0xfffffbee;
	} else {
		w.style() |= Window::child;
	}
	const UiRect area = civ3::cast<UiRect>(c, w.area_left()), outer(c, w.left().ptr().as<UiRect>());
	auto put = [](UiRect rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
	};
	const int32_t right = s(u(x) + u(width)), bottom = s(u(y) + u(height));
	if (!(w.flags() & 0x800) && (w.style() & Window::child)) {
		put(outer, x, y, right, bottom);
		put(area, x, y, right, bottom);
		direct<window_inner_rect>(c, w, area);
	} else {
		put(area, x, y, right, bottom);
		if (w.style() & Window::child) {
			put(outer, x, y, right, bottom);
			direct<window_outer_rect>(c, w, outer);
		}
	}
	if (w.style() & Window::child) {
		const int32_t ol = w.left(), ot = w.top();
		w.area_left() = s(u(w.area_left()) - u(ol));
		w.area_right() = s(u(w.area_right()) - u(ol));
		w.area_top() = s(u(w.area_top()) - u(ot));
		w.area_bottom() = s(u(w.area_bottom()) - u(ot));
	}
	w.initial_area().left() = w.area_left();
	w.initial_area().top() = w.area_top();
	w.initial_area().right() = w.area_right();
	w.initial_area().bottom() = w.area_bottom();
	direct<window_set_title>(c, w, title);
	w.draw_frame(c);
	if (refreshed) {
		if (const uint32_t error = refreshed.attach_window(c, w.as<Window>())) {
			direct<window_reset>(c, w);
			return error;
		}
	}
	flags = w.flags();
	if (flags & 0x10) w.caption_hit_height() = w.frame_width();
	else if (!(flags & 0x20)) w.caption_hit_height() = w.frame_top();
	w.resize_hit_width() = (flags & 0x400) ? w.frame_top() : 0;
	const uint32_t bar = scroll_bar_width(c).get();
	if (flags & 4) {
		if (flags & 0x40) w.scroll_h() = w.inherited_scroll_bar(c);
		if (!w.scroll_h()) {
			const ScrollBar scroll = make<ScrollBar, ui::scroll_bar_construct>(c);
			w.scroll_h() = scroll.as<Window>();
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 8) ? u(w.area_right()) - u(w.area_left()) - bar
			                                       : u(w.area_right()) - u(w.area_left());
			direct<ui::scroll_bar_create_child_horizontal>(c, scroll, 0, s(u(w.area_bottom()) - bar),
			                                                s(span), w.ptr().as<Window>(), -2);
			w.scroll_h()->open(c, 0);
		}
	}
	if (w.flags() & 8) {
		if (w.flags() & 0x40) w.scroll_v() = w.inherited_scroll_bar(c);
		if (!w.scroll_v()) {
			const ScrollBar scroll = make<ScrollBar, ui::scroll_bar_construct>(c);
			w.scroll_v() = scroll.as<Window>();
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 4) ? u(w.area_bottom()) - u(w.area_top()) - bar
			                                       : u(w.area_bottom()) - u(w.area_top());
			direct<ui::scroll_bar_create_child_vertical>(c, scroll, s(u(w.area_right()) - bar), 0,
			                                              s(span), w.ptr().as<Window>(), -1);
			w.scroll_v()->open(c, 0);
		}
	}
	civ3::direct<civ3::engine::window_clear_caption_buttons>(c, w);
	window_handling(c) = w;
	if (w.flags() & 0x100000) direct<window_register_control>(c, w, parent);
	w.style() |= Window::made;
	return 0;
}

// A form made (window_create_base's arguments): its frame sprites from
// the defaults (flags 0x30000000), its background surface (0x40000000),
// the window, then its surface at its client size (with its scroll bars'
// room, or its outer size less its frame for flag 0x800), of 16 bits for
// flag 0x80000000, in the windows' palette. The original keeps the
// sizes in its arguments' slots.
uint32_t civ3::engine::window_create(rc::Cpu& c, Form form, int32_t x, int32_t y, int32_t width, int32_t height,
                                     gaddr<const char> title, uint32_t flags, Window parent, Window refreshed,
                                     WindowFrameMetrics frame) {
	int32_t height_slot_storage = height;
	int32_t width_slot_storage = width;
	civ3::direct<civ3::engine::form_reset>(c, form);
	if (flags & 0x30000000) {
		// The defaults' order: the title's corners and edge, the bottom's,
		// the sides', the top's.
		constexpr uint32_t from[] = {0, 1, 2, 3, 6, 7, 5, 4, 9, 8, 10};
		for (uint32_t i = 0; i < 11; ++i)
			form.frame_sprites()[i] = frame_sprite_defaults(c)[from[i]].get();
	}
	if (flags & 0x40000000) form.background_surface() = make<Surface, surface_construct>(c);
	if (const uint32_t error = direct<window_create_base>(c, form.window(), x, y, width, height,
	                                                          title, flags, parent, refreshed, frame))
		return error;
	civ3::direct<civ3::engine::form_measure_frame>(c, form);

	Local<int32_t> ws = civ3::local_view<int32_t>(width_slot_storage), hs = civ3::local_view<int32_t>(height_slot_storage);
	if (!(flags & 0x800)) {
		direct<window_inner_size>(c, form.window(), ws.ptr(), hs.ptr());
	} else {
		const uint32_t bar = scroll_bar_width(c).get();
		if (form.window().flags() & 8) ws = s(u(ws.get()) + bar);
		if (form.window().flags() & 4) hs = s(u(hs.get()) + bar);
	}
	const Surface surface = form.surface();
	if (const uint32_t error = direct<surface_init>(c, surface, u(ws.get()), u(hs.get()), flags >> 28 & 8, 1, 0, 0))
		return error;
	direct<surface_set_palette>(c, surface, *window_palette(c));
	return 0;
}

CIV3_ADAPTER(window_create_base, civ3::engine::window_create_base);
CIV3_ADAPTER(window_create, civ3::engine::window_create);
