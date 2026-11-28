// Making a window: its frame's four surfaces, its place (negative coordinates
// count from its parent's or the screen's far side), its registration as a
// root or a child, its frame and client rectangles, its title and frame, its
// scroll bars; a form's frame sprites, background surface and its own surface
// at its client size.
#include "civ3/crt/host.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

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


// A new object of this view's layout, or the null view if its heap allocation fails.
template <class View, auto Construct>
View make() {
	const civ3::gaddr<void> memory = civ3::crt::operator_new(sizeof(typename View::Layout));
	const View view = View(memory.as<View>());
	return view ? Construct(view) : view;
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
uint32_t civ3::engine::window_create_base(Window w, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> title, uint32_t flags, Window parent, Window refreshed, WindowFrameMetrics frame) {
	window_reset(w);
	if (frame) {
		w.frame_width() = frame.title_height();
		w.frame_top() = frame.border();
		w.frame_bottom() = frame.bottom_border();
	}
	w.state() |= Window::opened;
	for (uint32_t i = 0; i < 4; ++i) {
		const Surface surface = make<Surface, surface_construct>();
		w.frame_surfaces()[i] = surface;
		if (!surface) return out_of_memory;
	}
	if ((flags & 0xf0000000) && !w.has_drawing_surface()) return not_a_form;
	if (flags & 0x80000) flags |= 0x20;
	const Ptr<WindowGraphics> graphics = window_graphics();
	if (x < 0) {
		if (parent) {
			x = static_cast<int32_t>(static_cast<uint32_t>(x) + (static_cast<uint32_t>(parent.area_right()) - static_cast<uint32_t>(parent.area_left()) - static_cast<uint32_t>(width)));
		} else if (graphics) {
			x = static_cast<int32_t>(static_cast<uint32_t>(x) + (graphics->width() - static_cast<uint32_t>(width)));
		} else {
			x = static_cast<int32_t>(static_cast<uint32_t>(x) - static_cast<uint32_t>(width));
		}
	}
	if (y < 0) {
		if (parent) {
			y = static_cast<int32_t>(static_cast<uint32_t>(y) + (static_cast<uint32_t>(parent.area_bottom()) - static_cast<uint32_t>(parent.area_top()) - static_cast<uint32_t>(height)));
		} else if (graphics) {
			y = static_cast<int32_t>(static_cast<uint32_t>(y) + (graphics->height() - static_cast<uint32_t>(height)));
		} else {
			y = static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(height));
		}
	}
	if (!parent) parent = *host_window();
	w.flags() = flags;
	w.parent() = parent.as<Form>();
	w.refreshed_with() = refreshed;
	if (title && Bytes(title).at<uint8_t>(0) && !(flags & 0x400080)) w.flags() = flags | 0x10;
	if (parent) {
		window_add_child(parent, w);
	} else {
		if (root_window_count() == max_roots) {
			window_reset(w);
			platform::dialog::message(0, civ3::host_text(::source_literals::str_too_many_parents.ptr()), civ3::host_text(::source_literals::str_increase_max_parents.ptr()), 0);
			civ3::crt::exit(4);
		}
		civ3::engine::window_register_root(w);
	}
	if (const uint32_t f = w.flags(); (f & 0x80) || !(f & 0x1d)) {
		w.style() &= ~Window::child;
		w.flags() = f & 0xfffffbee;
	} else {
		w.style() |= Window::child;
	}
	const UiRect area = civ3::cast<UiRect>(w.area_left()), outer(w.left().ptr().as<UiRect>());
	auto put = [](UiRect rect, int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
	};
	const int32_t right = static_cast<int32_t>(static_cast<uint32_t>(x) + static_cast<uint32_t>(width)), bottom = static_cast<int32_t>(static_cast<uint32_t>(y) + static_cast<uint32_t>(height));
	if (!(w.flags() & 0x800) && (w.style() & Window::child)) {
		put(outer, x, y, right, bottom);
		put(area, x, y, right, bottom);
		window_inner_rect(w, area);
	} else {
		put(area, x, y, right, bottom);
		if (w.style() & Window::child) {
			put(outer, x, y, right, bottom);
			window_outer_rect(w, outer);
		}
	}
	if (w.style() & Window::child) {
		const int32_t ol = w.left(), ot = w.top();
		w.area_left() = static_cast<int32_t>(static_cast<uint32_t>(w.area_left()) - static_cast<uint32_t>(ol));
		w.area_right() = static_cast<int32_t>(static_cast<uint32_t>(w.area_right()) - static_cast<uint32_t>(ol));
		w.area_top() = static_cast<int32_t>(static_cast<uint32_t>(w.area_top()) - static_cast<uint32_t>(ot));
		w.area_bottom() = static_cast<int32_t>(static_cast<uint32_t>(w.area_bottom()) - static_cast<uint32_t>(ot));
	}
	w.initial_area().left() = w.area_left();
	w.initial_area().top() = w.area_top();
	w.initial_area().right() = w.area_right();
	w.initial_area().bottom() = w.area_bottom();
	window_set_title(w, title);
	w.draw_frame();
	if (refreshed) {
		if (const uint32_t error = refreshed.attach_window(w.as<Window>())) {
			window_reset(w);
			return error;
		}
	}
	flags = w.flags();
	if (flags & 0x10) w.caption_hit_height() = w.frame_width();
	else if (!(flags & 0x20)) w.caption_hit_height() = w.frame_top();
	w.resize_hit_width() = (flags & 0x400) ? w.frame_top() : 0;
	const uint32_t bar = scroll_bar_width().get();
	if (flags & 4) {
		if (flags & 0x40) w.scroll_h() = w.inherited_scroll_bar();
		if (!w.scroll_h()) {
			const ScrollBar scroll = make<ScrollBar, ui::scroll_bar_construct>();
			w.scroll_h() = scroll.as<Window>();
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 8) ? static_cast<uint32_t>(w.area_right()) - static_cast<uint32_t>(w.area_left()) - bar
			                                       : static_cast<uint32_t>(w.area_right()) - static_cast<uint32_t>(w.area_left());
			ui::scroll_bar_create_child_horizontal(scroll, 0, static_cast<int32_t>(static_cast<uint32_t>(w.area_bottom()) - bar), static_cast<int32_t>(span), w.ptr().as<Window>(), -2);
			w.scroll_h()->open(0);
		}
	}
	if (w.flags() & 8) {
		if (w.flags() & 0x40) w.scroll_v() = w.inherited_scroll_bar();
		if (!w.scroll_v()) {
			const ScrollBar scroll = make<ScrollBar, ui::scroll_bar_construct>();
			w.scroll_v() = scroll.as<Window>();
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 4) ? static_cast<uint32_t>(w.area_bottom()) - static_cast<uint32_t>(w.area_top()) - bar
			                                       : static_cast<uint32_t>(w.area_bottom()) - static_cast<uint32_t>(w.area_top());
			ui::scroll_bar_create_child_vertical(scroll, static_cast<int32_t>(static_cast<uint32_t>(w.area_right()) - bar), 0, static_cast<int32_t>(span), w.ptr().as<Window>(), -1);
			w.scroll_v()->open(0);
		}
	}
	civ3::engine::window_clear_caption_buttons(w);
	window_handling() = w;
	if (w.flags() & 0x100000) window_register_control(w, parent);
	w.style() |= Window::made;
	return 0;
}

// A form made (window_create_base's arguments): its frame sprites from
// the defaults (flags 0x30000000), its background surface (0x40000000),
// the window, then its surface at its client size (with its scroll bars'
// room, or its outer size less its frame for flag 0x800), of 16 bits for
// flag 0x80000000, in the windows' palette (form_make_surface). The
// original keeps the sizes in its arguments' slots.
uint32_t civ3::engine::window_create(Form form, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<const char> title, uint32_t flags, Window parent, Window refreshed, WindowFrameMetrics frame) {
	int32_t height_slot_storage = height;
	int32_t width_slot_storage = width;
	civ3::engine::form_reset(form);
	if (flags & 0x30000000) {
		// The defaults' order: the title's corners and edge, the bottom's,
		// the sides', the top's.
		constexpr uint32_t from[] = {0, 1, 2, 3, 6, 7, 5, 4, 9, 8, 10};
		for (uint32_t i = 0; i < 11; ++i)
			form.frame_sprites()[i] = frame_sprite_defaults()[from[i]].get();
	}
	if (flags & 0x40000000) form.background_surface() = make<Surface, surface_construct>();
	if (const uint32_t error = window_create_base(form.window(), x, y, width, height, title, flags, parent, refreshed, frame))
		return error;
	civ3::engine::form_measure_frame(form);
	return form_make_surface(form, width_slot_storage, height_slot_storage, flags);
}

uint32_t civ3::engine::form_make_surface(Form form, int32_t width, int32_t height, uint32_t flags) {
	int32_t height_slot_storage = height;
	int32_t width_slot_storage = width;
	Local<int32_t> ws = civ3::local_view<int32_t>(width_slot_storage), hs = civ3::local_view<int32_t>(height_slot_storage);
	if (!(flags & 0x800)) {
		window_inner_size(form.window(), ws.ptr(), hs.ptr());
	} else {
		const uint32_t bar = scroll_bar_width().get();
		if (form.window().flags() & 8) ws = static_cast<int32_t>(static_cast<uint32_t>(ws.get()) + bar);
		if (form.window().flags() & 4) hs = static_cast<int32_t>(static_cast<uint32_t>(hs.get()) + bar);
	}
	const Surface surface = form.surface();
	if (const uint32_t error = surface_init(surface, static_cast<uint32_t>(ws.get()), static_cast<uint32_t>(hs.get()), flags >> 28 & 8, 1, 0, 0))
		return error;
	surface_set_palette(surface, *window_palette());
	return 0;
}

