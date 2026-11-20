// The scroll bar's making, drawing and input: its constructor, reset and
// creation with its arrow buttons (unless its style has bit 1), its thumb's
// place, its draw, the pointer's presses, drags and repeats, its keys and
// its arrows' steps.
//
// Its size comes from its jgl surface (+0x278), whose slots 0xd8 and 0xdc
// give its width and height (0 without one); a bar wider than high runs
// across. The originals ask the surface again each time they need a size,
// and the tests compare those calls, so this code asks as often.
//
// The parent is told of a change through its slot 0xe4 (a step, a key, the
// end of a drag) or 0xe8 (during a drag or a repeat), with the bar's id and
// its value (the position, or the reverse for bounds given descending), and
// the bar's callbacks (+0x13b8, +0x13bc) the same; its event hooks 28 and
// 29 through their slot 0x1c.
#include "platform/timer.h"
#include "civ3/override.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/screen_lifetimes.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(scroll_bar_create_vertical);
CIV3_HAND_WRITTEN(scroll_bar_create_horizontal);
CIV3_HAND_WRITTEN(scroll_bar_thumb_rect);
CIV3_HAND_WRITTEN(engine_primary_mouse_down);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(feedback_stop);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_from_pointer);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_tile_sprite);
CIV3_HAND_WRITTEN(sprite_draw);

namespace {

using civ3::ScrollBar;
using civ3::Window;
namespace ws = civ3::ui::window_state;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t state(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, civ3::globals::ui_defaults + at); }
void set_state(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + at, v); }

constexpr uint32_t width_slot = 0xd8, height_slot = 0xdc;
constexpr uint32_t first_at = offsetof(civ3::ScrollBarLayout, first), last_at = offsetof(civ3::ScrollBarLayout, last);

// The jgl surface's width or height, 0 without one.
int32_t size(rc::Cpu& c, const ScrollBar& self, uint32_t slot, uint32_t depth = 0) {
	const uint32_t surface = rc::rd32(c.mem, self.addr + 0x278);
	return surface ? s32(civ3::virtual_at(c, depth, surface, slot)) : 0;
}

uint32_t parent_of(const ScrollBar& self) { return self.form().window().parent(); }

// The scroll bar's defaults, which its constructor and its reset set.
void set_defaults(rc::Cpu& c, const ScrollBar& self) {
	const auto g = [&](uint32_t a) { return rc::rd32(c.mem, a); };
	const uint32_t image = civ3::globals::scroll_bar_image_defaults, live = civ3::globals::scroll_bar_live_defaults;
	self.background() = g(live);
	self.border() = s32(g(image + 0xc));
	self.reversed() = 0;
	self.minimum() = s32(g(live + 4));
	self.maximum() = s32(g(image + 0x10));
	self.position() = s32(g(live + 4));
	self.drag() = -1;
	self.repeating() = 0;
	self.track_image() = g(image + 8);
	self.thumb_image() = g(image + 4);
	self.page() = s32(g(image));
	self.repeat_direction() = 0;
	self.thumb().left() = 0;
	self.thumb().top() = 0;
	self.thumb().right() = 0;
	self.thumb().bottom() = 0;
	self.initial_delay() = s32(g(image + 0x14));
	self.repeat_delay() = s32(g(image + 0x18));
	for (uint32_t k = 0; k < 4; ++k) self.settings()[k] = g(image + 0x1c + 4 * k);
	for (uint32_t k = 0; k < 3; ++k) {
		self.colors()[2 + k] = g(live + 8 + 4 * k);
		self.colors()[5 + k] = g(live + 0x14 + 4 * k);
		self.colors()[8 + k] = g(live + 0x20 + 4 * k);
		self.colors()[11 + k] = g(live + 0x2c + 4 * k);
	}
	self.colors()[0] = g(live + 0x3c);
	self.colors()[1] = g(live + 0x40);
	self.on_change() = 0;
	rc::wr32(c.mem, self.addr + 0x13bc, 0);
}

// The value the parent is told: the position, or its reverse.
uint32_t value(const ScrollBar& self) {
	if (!self.reversed()) return u32(self.position());
	return u32(self.minimum()) - u32(self.position()) + u32(self.maximum());
}

// The parent and the callback told of the value (slot 0xe4 with the change
// callback and hook 28, or 0xe8 with the drag callback and hook 29).
void tell(rc::Cpu& c, const ScrollBar& self, bool dragging) {
	civ3::call_virtual(c, parent_of(self), dragging ? 0xe8 : 0xe4, {u32(self.id()), value(self)});
	const uint32_t callback = rc::rd32(c.mem, self.addr + (dragging ? 0x13bc : 0x13b8));
	if (callback) civ3::call_indirect(c, callback, {u32(self.id()), value(self)});
	const uint32_t hook = rc::rd32(c.mem, parent_of(self) + offsetof(civ3::WindowLayout, event_hooks) +
	                                         4 * (dragging ? 29 : 28));
	if (hook) civ3::call_virtual(c, hook, 0x1c);
}

void refresh(rc::Cpu& c, const ScrollBar& self) { civ3::call_virtual(c, self.addr, Window::refresh); }

// The settings, delay and pictures that an arrow button takes from the bar.
void set_arrow(rc::Cpu& c, const ScrollBar& self, uint32_t at, uint32_t images) {
	const civ3::Button arrow(c, self.addr + at);
	for (uint32_t k = 0; k < 3; ++k) arrow.images()[k] = rc::rd32(c.mem, images + 4 * k);
	const civ3::Control control = arrow.control();
	control.setting_5fc() = self.repeat_delay();
	control.setting_608() = s32(self.settings()[1]);
	control.setting_600() = s32(self.settings()[2]);
	control.setting_604() = s32(self.settings()[3]);
	control.min_press() = 0;
	control.repeat_delay() = 50;
	civ3::call_virtual(c, arrow.addr, 8);
}

int32_t divide(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

} // namespace

// ------------------------------------------------------------ making

CIV3_THISCALL(scroll_bar_construct, 0) {
	const ScrollBar self(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, self.addr);
	civ3::call_method(c, civ3_button_construct, self.addr + first_at);
	civ3::call_method(c, civ3_button_construct, self.addr + last_at);
	self.form().window().vtable() = civ3::globals::scroll_bar_vtable;
	self.form().surface().vtable() = civ3::globals::scroll_bar_part_vtable;
	set_defaults(c, self);
	rc::wr8(c.mem, self.addr + offsetof(civ3::ScrollBarLayout, unknown_5d4), 0);
	return self.addr;
}

// The reset: the defaults, its arrows' resets (their slot 0x170) and the
// cursor refreshed.
CIV3_THISCALL(scroll_bar_reset, 0) {
	const ScrollBar self(c, c.ecx);
	set_defaults(c, self);
	civ3::call_virtual(c, self.addr + first_at, 0x170);
	civ3::call_virtual(c, self.addr + last_at, 0x170);
	return civ3::call_method(c, civ3_form_reset, self.addr);
}

// The destructor: its vtables, its reset, its two arrows' destructors
// inlined, the last's first, and its form's.
CIV3_THISCALL(scroll_bar_destruct, 0) {
	civ3::ui::destruct_scroll_bar<true>(c, c.ecx);
	return c.eax;
}

// create(x, y, width, height, parent, id, style): the bar's window in
// `parent`, of `style`'s bits added to its background's (1 makes it a
// child window, 2 leaves out its arrows), running across if wider than
// high; its arrows (ids 1 and 2) at its ends. 3 without a parent or a size,
// or the error of a window or button that is not made.
CIV3_THISCALL(scroll_bar_create, 7) {
	const ScrollBar self(c, c.ecx);
	const uint32_t x = A(0), y = A(1), parent = A(4);
	const int32_t width = s32(A(2)), height = s32(A(3));
	if (!parent || !width || !height) return 3;
	civ3::call_method(c, civ3_scroll_bar_reset, self.addr);
	self.background() |= A(6);
	self.id() = s32(A(5));
	self.minimum() = 0;
	const bool across = width > height;
	civ3::direct<civ3::ui::scroll_bar_set_button_size>(c, self, across ? height : width);
	const uint32_t colors = self.addr + offsetof(civ3::ScrollBarLayout, colors);
	const uint32_t first_images = colors + 4 * (across ? 2 : 5), last_images = colors + 4 * (across ? 8 : 11);
	self.maximum() = (across ? width : height) - 2 * (across ? height : width);
	uint32_t style = self.background() & 1 ? 0x80000 : 0;
	style |= rc::rd32(c.mem, civ3::globals::scroll_bar_child) ? 0x9020 : 0x1020;
	if (const uint32_t error = civ3::call_method(c, civ3_window_create, self.addr,
	                                             {x, y, u32(width), u32(height), 0, style, parent, 0, 0}))
		return error;
	if (!(self.background() & 2)) {
		const bool inset = self.border() != -1;
		const int32_t bs = self.button_size();
		const int32_t side = inset ? bs - 2 : bs;
		const uint32_t at = inset ? 1 : 0;
		if (const uint32_t error = civ3::call_method(c, civ3_button_create, self.addr + first_at,
		                                             {0, 1, at, at, u32(side), u32(side), self.addr, 0}))
			return error;
		set_arrow(c, self, first_at, first_images);
		int32_t lx, ly;
		if (!inset) {
			ly = across ? 0 : size(c, self, height_slot) - self.button_size();
			lx = across ? size(c, self, width_slot) - self.button_size() : 0;
		} else {
			ly = across ? 1 : size(c, self, height_slot) - self.button_size() + 1;
			lx = across ? size(c, self, width_slot) - self.button_size() + 1 : 1;
		}
		const int32_t lside = inset ? self.button_size() - 2 : self.button_size();
		if (const uint32_t error = civ3::call_method(c, civ3_button_create, self.addr + last_at,
		                                             {0, 2, u32(lx), u32(ly), u32(lside), u32(lside), self.addr, 0}))
			return error;
		set_arrow(c, self, last_at, last_images);
	}
	self.drag() = -1;
	self.position() = self.minimum();
	civ3::call_virtual(c, self.addr, Window::open, {0});
	if (!(self.background() & 2)) {
		civ3::call_virtual(c, self.addr + first_at, Window::open, {0});
		civ3::call_virtual(c, self.addr + last_at, Window::open, {0});
	}
	rc::wr32(c.mem, civ3::globals::scroll_bar_child, 0);
	return 0;
}

// A bar of the system's thickness, up and down (x, y, height, parent, id)
// or across (x, y, width, parent, id); 3 without a parent or a length.
CIV3_THISCALL(scroll_bar_create_vertical, 5) {
	if (!A(3) || !A(2)) return 3;
	const uint32_t thickness = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
	return civ3::call_method(c, civ3_scroll_bar_create, c.ecx, {A(0), A(1), thickness, A(2), A(3), A(4), 0});
}
CIV3_THISCALL(scroll_bar_create_horizontal, 5) {
	if (!A(3) || !A(2)) return 3;
	const uint32_t thickness = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
	return civ3::call_method(c, civ3_scroll_bar_create, c.ecx, {A(0), A(1), A(2), thickness, A(3), A(4), 0});
}

// The same as a child window (the windows' scroll bars).
CIV3_THISCALL(scroll_bar_create_child_vertical, 5) {
	rc::wr32(c.mem, civ3::globals::scroll_bar_child, 1);
	return civ3::call_method(c, civ3_scroll_bar_create_vertical, c.ecx, {A(0), A(1), A(2), A(3), A(4)});
}
CIV3_THISCALL(scroll_bar_create_child_horizontal, 5) {
	rc::wr32(c.mem, civ3::globals::scroll_bar_child, 1);
	return civ3::call_method(c, civ3_scroll_bar_create_horizontal, c.ecx, {A(0), A(1), A(2), A(3), A(4)});
}

// ------------------------------------------------------------ the thumb and the draw

// The thumb's rectangle, also kept as the bar's: at its position along the
// track, or during a drag (drag the pointer's place), centred on the pointer
// within the track, the drag then over.
CIV3_THISCALL(scroll_bar_thumb_rect, 1) {
	const ScrollBar self(c, c.ecx);
	const civ3::UiRect rect(c, A(0));
	const civ3::UiRect thumb = self.thumb();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = thumb.right() - thumb.left();
	rect.bottom() = thumb.bottom() - thumb.top();
	if (self.border() != -1) {
		rect.left() += 1;
		rect.top() += 1;
		rect.right() += 1;
		rect.bottom() += 1;
	}
	const int32_t left = rect.left(), w = rect.right() - left;
	const bool bare = self.background() & 2;
	if (self.drag() == -1) {
		int32_t offset = bare ? 0 : w + 1;
		int32_t track = bare ? -1 - w : -1 - 3 * w;
		if (self.border() != -1) track -= 2;
		const int32_t across = size(c, self, width_slot) > size(c, self, height_slot);
		const int32_t length = size(c, self, across ? width_slot : height_slot);
		if (self.maximum() != self.minimum())
			offset += divide(c, s32(u32(self.position() - self.minimum()) * u32(length + track)),
			                 self.maximum() - self.minimum(), "scroll_bar_thumb_rect");
		if (across) {
			rect.left() += offset;
			rect.right() += offset;
		} else {
			rect.top() += offset;
			rect.bottom() += offset;
		}
	} else {
		const int32_t end = left + w;
		self.drag() = self.drag() + (w >> 1);
		const bool across = size(c, self, width_slot) > size(c, self, height_slot);
		const uint32_t slot = across ? width_slot : height_slot;
		const int32_t inner = bare ? end : 2 * end, lowest = bare ? 0 : end;
		const auto limit = [&] { return size(c, self, slot) - inner; };
		int32_t v = self.drag() < limit() ? self.drag() : limit();
		if (v < lowest) v = lowest;
		else v = self.drag() < limit() ? self.drag() : limit();
		self.drag() = v;
		if (across) {
			rect.left() += v;
			rect.right() += v;
		} else {
			rect.top() += v;
			rect.bottom() += v;
		}
		self.drag() = -1;
	}
	thumb.left() = rect.left();
	thumb.top() = rect.top();
	thumb.right() = rect.right();
	thumb.bottom() = rect.bottom();
	return c.eax;
}

// The draw: its arrows refreshed, its frame (inset by its border), the
// thumb's place, its track's picture tiled, the thumb's picture centred on
// it and the thumb's frames.
CIV3_THISCALL(scroll_bar_draw, 0) {
	const ScrollBar self(c, c.ecx);
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	civ3::call_virtual(c, self.addr + first_at, Window::refresh);
	civ3::call_virtual(c, self.addr + last_at, Window::refresh);
	civ3::method_at(c, 0x1c, civ3_form_clear, self.addr, {self.settings()[0]});
	const uint32_t surface = self.form().surface().addr;
	if (self.border() != -1) {
		const uint32_t jsurface = rc::rd32(c.mem, self.addr + 0x278);
		const uint32_t area = jsurface ? civ3::call_virtual(c, jsurface, 0xd4) : 0;
		const uint32_t border = u32(self.border()) & 0xff;
		civ3::method_at(c, 0x1c, civ3_surface_draw_frame_rect, surface, {area, border, border});
	}
	const civ3::UiRect rect(c, c.esp - 0x10);
	civ3::method_at(c, 0x1c, civ3_scroll_bar_thumb_rect, self.addr, {rect.addr});
	civ3::method_at(c, 0x1c, civ3_form_fill_area, self.addr, {rect.addr, self.settings()[0]});
	if (const uint32_t track = self.colors()[1]) {
		const int32_t h = size(c, self, height_slot, 0x1c);
		const int32_t w = size(c, self, width_slot, 0x1c);
		civ3::method_at(c, 0x1c, civ3_surface_tile_sprite, surface, {track, 0, 0, 0, 0, u32(w), u32(h)});
	}
	if (const uint32_t picture = self.colors()[0]) {
		const int32_t py = rect.top() + (rect.bottom() - s32(rc::rd32(c.mem, picture + 0x1c)) - rect.top()) / 2;
		const int32_t px = rect.left() + (rect.right() - s32(rc::rd32(c.mem, picture + 0x18)) - rect.left()) / 2;
		civ3::method_at(c, 0x1c, civ3_sprite_draw, picture, {surface, u32(px), u32(py), 0});
	}
	for (int32_t k = 0; k < s32(self.settings()[1]); ++k) {
		civ3::method_at(c, 0x1c, civ3_surface_draw_frame_rect, surface,
		                {rect.addr, self.settings()[2], self.settings()[3]});
		rect.left() += 1;
		rect.top() += 1;
		rect.right() -= 1;
		rect.bottom() -= 1;
	}
	return c.eax;
}

// The resize to width and height: the arrows' size, the last arrow resized
// (its slot 0xc) and moved to the far end.
CIV3_THISCALL(scroll_bar_resize, 2) {
	const ScrollBar self(c, c.ecx);
	const int32_t width = s32(A(0)), height = s32(A(1));
	self.button_size() = width > height ? height : width;
	civ3::direct<civ3::ui::scroll_bar_reset_thumb>(c, self);
	const uint32_t last = self.addr + last_at;
	const bool inset = self.border() != -1;
	const int32_t side = inset ? self.button_size() - 2 : self.button_size();
	civ3::call_virtual(c, last, 0xc, {u32(side), u32(side), 0, 0});
	const int32_t k = inset ? 1 : 0;
	const int32_t y = width > height ? k : height - self.button_size() + k;
	const int32_t x = width > height ? width - self.button_size() + k : k;
	return civ3::call_method(c, civ3_window_move, last, {u32(x), u32(y)});
}

// ------------------------------------------------------------ input

// The pointer moved while it holds the press: the thumb dragged to it, or
// the page's repeat (once its first delay has passed) while the pointer is
// past the thumb; the parent told of a change.
CIV3_THISCALL(scroll_bar_mouse_move, 2) {
	const ScrollBar self(c, c.ecx);
	const uint32_t entered = self.addr + offsetof(civ3::ScrollBarLayout, unknown_5d4);
	if (!rc::rd8(c.mem, entered)) {
		rc::wr8(c.mem, entered, 1);
		if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {civ3::globals::str_mouseoverleft});
	}
	uint32_t holder = state(c, ws::hovered_window);
	if (!holder) holder = state(c, ws::hovered_window2);
	if (holder != self.addr || !state(c, ws::left_pressed)) return c.eax;
	rc::wr32(c.mem, civ3::globals::scroll_bar_keyed, 0);
	const int32_t before = self.position();
	// The pointer's place, in the argument slots, which the drag changes
	// and the mouse's position fills.
	const uint32_t px = c.esp + 4, py = c.esp + 8;
	const civ3::UiRect thumb = self.thumb();
	if (self.repeat_direction() == 0) {
		const int32_t w = thumb.right() - thumb.left();
		int32_t track = -3 * w;
		if (self.border() != -1) track -= 2;
		const int32_t width = size(c, self, width_slot);
		const bool across = width > size(c, self, height_slot);
		track += size(c, self, across ? width_slot : height_slot);
		const uint32_t place = across ? px : py;
		int32_t p = s32(rc::rd32(c.mem, place)) - w;
		if (self.border() != -1) --p;
		rc::wr32(c.mem, place, u32(p));
		const int32_t low = self.minimum(), high = self.maximum();
		self.position() = divide(c, s32(u32(p - (w >> 1)) * u32(high - low)), track, "scroll_bar_mouse_move") + low;
		self.drag() = p;
		const int32_t pos = self.position();
		self.position() = low > (high < pos ? high : pos) ? low : (high < pos ? high : pos);
	} else {
		const uint32_t since = self.repeating();
		const uint32_t elapsed = civ3::call_import(c, civ3::imports::timeGetTime) - since;
		if (since && s32(elapsed) < 2 * s32(self.track_image())) {
			if (civ3::call_method(c, civ3_engine_primary_mouse_down, self.addr))
				return civ3::call_method(c, civ3_window_from_pointer, self.addr, {px, py});
			return c.eax;
		}
		if (!since) self.repeating() = s32(civ3::call_import(c, civ3::imports::timeGetTime));
		const int32_t width = size(c, self, width_slot);
		const bool across = width > size(c, self, height_slot);
		const int32_t p = s32(rc::rd32(c.mem, across ? px : py));
		const int32_t far = across ? thumb.right() : thumb.bottom(), near = across ? thumb.left() : thumb.top();
		if (p > far && self.repeat_direction() > 0) {
			self.position() = self.position() + self.page();
			if (self.position() > self.maximum()) self.position() = self.maximum();
		} else if (p < near && self.repeat_direction() < 0) {
			self.position() = self.position() - self.page();
			if (self.position() < self.minimum()) self.position() = self.minimum();
		}
		civ3::call_method(c, civ3_window_from_pointer, self.addr, {px, py});
		civ3::call_method(c, civ3_engine_primary_mouse_down, self.addr);
	}
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	if (before != self.position()) tell(c, self, true);
	refresh(c, self);
	return c.eax;
}

// The pointer has left it.
CIV3_THISCALL(scroll_bar_mouse_leave, 2) {
	rc::wr8(c.mem, c.ecx + offsetof(civ3::ScrollBarLayout, unknown_5d4), 0);
	return c.eax;
}

// The press: on the track before or after the thumb, a page's repeat that
// way (the move's handler, slot 0x6c, at once); on the thumb, a drag. The
// sound, and the input held.
CIV3_THISCALL(scroll_bar_press, 2) {
	const ScrollBar self(c, c.ecx);
	const int32_t x = s32(A(0)), y = s32(A(1));
	const int32_t width = size(c, self, width_slot);
	const bool across = width > size(c, self, height_slot);
	const int32_t p = across ? x : y;
	const civ3::UiRect thumb = self.thumb();
	const int32_t near = across ? thumb.left() : thumb.top(), far = across ? thumb.right() : thumb.bottom();
	if (p < near || p > far) {
		self.repeat_direction() = p < near ? -1 : 1;
		self.repeating() = 0;
		civ3::call_virtual(c, self.addr, 0x6c, {A(0), A(1)});
	} else {
		self.repeat_direction() = 0;
	}
	if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {civ3::globals::str_mousescroll});
	if (!state(c, ws::input)) {
		set_state(c, ws::input, self.addr);
		set_state(c, ws::input2, 0);
	}
	return c.eax;
}

// The release: refreshed, the sound stopped and the input let go.
CIV3_THISCALL(scroll_bar_release, 2) {
	const ScrollBar self(c, c.ecx);
	refresh(c, self);
	if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_stop, {civ3::globals::str_mousescroll});
	if (state(c, ws::input) == self.addr) {
		set_state(c, ws::input, 0);
		civ3::call_virtual(c, self.addr, 0x10);
	}
	if (state(c, ws::input2) == self.addr) set_state(c, ws::input2, 0);
	return c.eax;
}

// The end of a drag or a repeat: the parent told of the value.
CIV3_THISCALL(scroll_bar_drop, 2) {
	const ScrollBar self(c, c.ecx);
	rc::wr32(c.mem, civ3::globals::scroll_bar_keyed, 0);
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	tell(c, self, false);
	self.drag() = -1;
	refresh(c, self);
	return c.eax;
}

// A key (unused, key): Home and End to the ends, and up and down Page Up and
// Page Down by a page; 1 if it moved, 0 for another key or an end already.
CIV3_THISCALL(scroll_bar_key, 2) {
	const ScrollBar self(c, c.ecx);
	rc::wr32(c.mem, civ3::globals::scroll_bar_keyed, 1);
	const int32_t width = size(c, self, width_slot);
	const bool across = width > size(c, self, height_slot);
	const uint32_t key = A(1);
	enum : uint32_t { page_up = 0x21, page_down = 0x22, end = 0x23, home = 0x24 };
	if (key == end) self.position() = self.maximum();
	else if (key == home) self.position() = self.minimum();
	else if (!across && key == page_up) {
		if (self.position() == self.minimum()) return 0;
		self.position() = self.position() - self.page();
		if (self.position() < self.minimum()) self.position() = self.minimum();
	} else if (!across && key == page_down) {
		if (self.position() == self.maximum()) return 0;
		self.position() = self.position() + self.page();
		if (self.position() > self.maximum()) self.position() = self.maximum();
	} else {
		return 0;
	}
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	tell(c, self, false);
	self.drag() = -1;
	refresh(c, self);
	return 1;
}

// An arrow held (1 back, 2 on): a step at the arrows' rate (track_image's
// word, a step at most each such ms after the first, and thumb_image's steps
// a second, the thread sleeping the rest), the parent told during it.
CIV3_THISCALL(scroll_bar_arrow_repeat, 1) {
	const ScrollBar self(c, c.ecx);
	const uint32_t start = civ3::call_import(c, civ3::imports::timeGetTime);
	const uint32_t since = u32(self.repeating());
	if (since) {
		const uint32_t elapsed = civ3::call_import(c, civ3::imports::timeGetTime) - since;
		if (s32(elapsed) < s32(self.track_image())) return 1;
	} else {
		self.repeating() = s32(civ3::call_import(c, civ3::imports::timeGetTime));
	}
	rc::wr32(c.mem, civ3::globals::scroll_bar_keyed, 0);
	const int32_t before = self.position();
	if (A(0) == 1 && self.position() > self.minimum()) self.position() = before - 1;
	else if (A(0) == 2 && self.position() < self.maximum()) self.position() = before + 1;
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	if (before != self.position()) tell(c, self, true);
	self.drag() = -1;
	refresh(c, self);
	const uint32_t elapsed = civ3::call_import(c, civ3::imports::timeGetTime) - start;
	const uint32_t rate = self.thumb_image();
	if (!rate) civ3::divide_error(c, "scroll_bar_arrow_repeat");
	const uint32_t wait = 1000 / rate;
	if (elapsed < wait) platform::timer::sleep(c, wait - elapsed);
	return 1;
}

// An arrow clicked (1 back, 2 on): a step, the parent told.
CIV3_THISCALL(scroll_bar_arrow_click, 1) {
	const ScrollBar self(c, c.ecx);
	self.repeating() = 0;
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	rc::wr32(c.mem, civ3::globals::scroll_bar_keyed, 0);
	if (A(0) == 1 && self.position() > self.minimum()) self.position() = self.position() - 1;
	else if (A(0) == 2 && self.position() < self.maximum()) self.position() = self.position() + 1;
	tell(c, self, false);
	self.drag() = -1;
	refresh(c, self);
	return c.eax;
}
