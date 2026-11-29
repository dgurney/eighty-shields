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
#include "civ3/guest/frame.h"
#include "civ3/engine/state.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "platform/timer.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/state.h"

namespace {

CIV3_GLOBAL(scroll_bar_child, scroll_bar_child, uint32_t);
using civ3::ScrollBar;
using civ3::Window;
namespace eng = civ3::engine;
using eng::window_system;

enum class Dimension { width, height };
constexpr Dimension width_slot = Dimension::width, height_slot = Dimension::height;

// The jgl surface's dimensions, 0 without one.
int32_t size(ScrollBar self, Dimension dimension) {
	const civ3::JglSurface surface = civ3::drawing_surface(self.form().surface());
	if (!surface) return 0;
	return static_cast<int32_t>(dimension == Dimension::width ? surface.width() : surface.height());
}

// Its window's parent, a form, as a window (the form's first part).
civ3::Window parent_of(const ScrollBar& self) { return self.form().window().parent()->window(); }

// The scroll bar's defaults, which its constructor and its reset set.
void set_defaults(const ScrollBar& self) {
	const civ3::ScrollBarImageDefaults image = civ3::the_scroll_bar_image_defaults();
	const civ3::ScrollBarLiveDefaults live = civ3::the_scroll_bar_live_defaults();
	self.background() = live.background();
	self.border() = image.border();
	self.reversed() = 0;
	self.minimum() = live.minimum();
	self.maximum() = image.maximum();
	self.position() = live.minimum();
	self.drag() = -1;
	self.repeating() = 0;
	self.arrow_repeat_interval() = image.arrow_repeat_interval();
	self.arrow_repeats_per_second() = image.arrow_repeats_per_second();
	self.page() = image.page();
	self.repeat_direction() = 0;
	self.thumb().left() = 0;
	self.thumb().top() = 0;
	self.thumb().right() = 0;
	self.thumb().bottom() = 0;
	self.initial_delay() = image.initial_delay();
	self.repeat_delay() = image.repeat_delay();
	for (uint32_t k = 0; k < 4; ++k) self.settings()[k] = image.settings()[k];
	for (uint32_t k = 0; k < 3; ++k) {
		self.colors()[2 + k] = live.arrows()[k].get();
		self.colors()[5 + k] = live.arrows()[3 + k].get();
		self.colors()[8 + k] = live.arrows()[6 + k].get();
		self.colors()[11 + k] = live.arrows()[9 + k].get();
	}
	self.colors()[0] = live.thumb().get();
	self.colors()[1] = live.track().get();
	self.on_change() = nullptr;
	self.on_drag() = nullptr;
}

// The value the parent is told: the position, or its reverse.
uint32_t value(const ScrollBar& self) {
	if (!self.reversed()) return static_cast<uint32_t>(self.position());
	return static_cast<uint32_t>(self.minimum()) - static_cast<uint32_t>(self.position()) + static_cast<uint32_t>(self.maximum());
}

// The parent and the callback told of the value (slot 0xe4 with the change
// callback and hook 28, or 0xe8 with the drag callback and hook 29).
void tell(const ScrollBar& self, bool dragging) {
	const Window parent = parent_of(self);
	if (dragging) parent.scroll(self.id().get(), static_cast<int32_t>(value(self)));
	else parent.scroll_tracked(self.id().get(), static_cast<int32_t>(value(self)));
	const civ3::Code<void(uint32_t, uint32_t)> callback = dragging ? self.on_drag().get() : self.on_change().get();
	if (callback) callback(static_cast<uint32_t>(self.id()), value(self));
	const civ3::WindowEventHook hook = *parent_of(self).event_hooks()[dragging ? 29 : 28];
	if (hook) hook.notify();
}

void refresh(const ScrollBar& self) { self.as<::civ3::Window>().refresh(); }

// The settings, delay and pictures that an arrow button takes from the bar.
void set_arrow(ScrollBar self, civ3::Button arrow, uint32_t first_image) {
	for (uint32_t k = 0; k < 3; ++k) arrow.images()[k] = self.colors()[first_image + k].get();
	const civ3::Control control = arrow.control();
	control.setting_5fc() = self.repeat_delay();
	control.setting_608() = static_cast<int32_t>(self.settings()[1]);
	control.setting_600() = static_cast<int32_t>(self.settings()[2]);
	control.setting_604() = static_cast<int32_t>(self.settings()[3]);
	control.min_press() = 0;
	control.repeat_delay() = 50;
	control.form().window().close();
}

} // namespace

// ------------------------------------------------------------ making

civ3::ScrollBar civ3::ui::scroll_bar_construct(const civ3::ScrollBar self) {
	eng::form_construct(self.form());
	civ3::ui::button_construct(self.first());
	civ3::ui::button_construct(self.last());
	self.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	set_defaults(self);
	self.pointer_entered() = 0;
	return self;
}
// The reset: the defaults, its arrows' resets (their slot 0x170) and the
// cursor refreshed.
uint32_t civ3::ui::scroll_bar_reset(const civ3::ScrollBar self) {
	set_defaults(self);
	self.first().control().form().window().reset();
	self.last().control().form().window().reset();
	return eng::form_reset(self.form());
}
// The destructor: its vtables, its reset, its two arrows' destructors
// inlined, the last's first, and its form's.
void civ3::ui::scroll_bar_destruct(ScrollBar self) {
	civ3::ui::destruct_scroll_bar(self);
}
// create(x, y, width, height, parent, id, style): the bar's window in
// `parent`, of `style`'s bits added to its background's (1 makes it a
// child window, 2 leaves out its arrows), running across if wider than
// high; its arrows (ids 1 and 2) at its ends. 3 without a parent or a size,
// or the error of a window or button that is not made.
uint32_t civ3::ui::scroll_bar_create(ScrollBar self, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<Window> parent, int32_t id, uint32_t flags) {
	if (!parent || !width || !height) return 3;
	civ3::ui::scroll_bar_reset(self);
	self.background() |= flags;
	self.id() = id;
	self.minimum() = 0;
	const bool across = width > height;
	civ3::ui::scroll_bar_set_button_size(self, across ? height : width);
	const uint32_t first_images = across ? 2 : 5, last_images = across ? 8 : 11;
	self.maximum() = (across ? width : height) - 2 * (across ? height : width);
	uint32_t style = self.background() & 1 ? 0x80000 : 0;
	style |= scroll_bar_child() ? 0x9020 : 0x1020;
	if (const uint32_t error = eng::window_create(self.form(), x, y, width, height, civ3::gaddr<const char>(nullptr), style, Window(parent), Window::none(), eng::WindowFrameMetrics::none()))
		return error;
	if (!(self.background() & 2)) {
		const bool inset = self.border() != -1;
		const int32_t bs = self.button_size();
		const int32_t side = inset ? bs - 2 : bs;
		const uint32_t at = inset ? 1 : 0;
		if (const uint32_t error = static_cast<uint32_t>(civ3::ui::button_create(self.first(), nullptr, 1, static_cast<int32_t>(at), static_cast<int32_t>(at), side, side, self.ptr(), 0)))
			return error;
		set_arrow(self, self.first(), first_images);
		int32_t lx, ly;
		if (!inset) {
			ly = across ? 0 : size(self, height_slot) - self.button_size();
			lx = across ? size(self, width_slot) - self.button_size() : 0;
		} else {
			ly = across ? 1 : size(self, height_slot) - self.button_size() + 1;
			lx = across ? size(self, width_slot) - self.button_size() + 1 : 1;
		}
		const int32_t lside = inset ? self.button_size() - 2 : self.button_size();
		if (const uint32_t error = static_cast<uint32_t>(civ3::ui::button_create(self.last(), nullptr, 2, lx, ly, lside, lside, self.ptr(), 0)))
			return error;
		set_arrow(self, self.last(), last_images);
	}
	self.drag() = -1;
	self.position() = self.minimum();
	self.as<::civ3::Window>().open(0);
	if (!(self.background() & 2)) {
		self.first().control().form().window().open(0);
		self.last().control().form().window().open(0);
	}
	scroll_bar_child() = 0;
	return 0;
}
// A bar of the system's thickness, up and down or across.
uint32_t civ3::ui::scroll_bar_create_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id) {
	if (!parent || !height) return 3;
	return scroll_bar_create(self, x, y, civ3::scroll_bar_width().get(), height, parent, id, 0);
}
uint32_t civ3::ui::scroll_bar_create_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id) {
	if (!parent || !width) return 3;
	return scroll_bar_create(self, x, y, width, civ3::scroll_bar_width().get(), parent, id, 0);
}
// The same as a child window (the windows' scroll bars).
uint32_t civ3::ui::scroll_bar_create_child_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id) {
	scroll_bar_child() = 1;
	return scroll_bar_create_vertical(self, x, y, height, parent, id);
}
uint32_t civ3::ui::scroll_bar_create_child_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id) {
	scroll_bar_child() = 1;
	return scroll_bar_create_horizontal(self, x, y, width, parent, id);
}
// ------------------------------------------------------------ the thumb and the draw

// The thumb's rectangle, also kept as the bar's: at its position along the
// track, or during a drag (drag the pointer's place), centred on the pointer
// within the track, the drag then over.
uint32_t civ3::ui::scroll_bar_thumb_rect(const civ3::ScrollBar self, const civ3::UiRect rect) {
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
		const int32_t across = size(self, width_slot) > size(self, height_slot);
		const int32_t length = size(self, across ? width_slot : height_slot);
		if (self.maximum() != self.minimum())
			offset += civ3::checked_div(static_cast<int32_t>(static_cast<uint32_t>(self.position() - self.minimum()) * static_cast<uint32_t>(length + track)), self.maximum() - self.minimum(), "scroll_bar_thumb_rect");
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
		const bool across = size(self, width_slot) > size(self, height_slot);
		const Dimension slot = across ? width_slot : height_slot;
		const int32_t inner = bare ? end : 2 * end, lowest = bare ? 0 : end;
		const auto limit = [&] { return size(self, slot) - inner; };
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
	return 0u;
}
// The draw: its arrows refreshed, its frame (inset by its border), the
// thumb's place, its track's picture tiled, the thumb's picture centred on
// it and the thumb's frames.
void civ3::ui::scroll_bar_draw(ScrollBar self) {
	if (const civ3::JglObject jgl = *civ3::the_jgl()) jgl.set_sprite_scale(1u, 1u, 1u);
	self.first().control().form().window().refresh();
	self.last().control().form().window().refresh();
	eng::form_clear(self.form(), self.settings()[0].get());
	const civ3::Surface surface = self.form().surface();
	if (self.border() != -1) {
		const civ3::JglSurface jsurface = civ3::drawing_surface(surface);
		const civ3::Clip area = jsurface ? jsurface.bounds() : civ3::Clip(0);
		const uint32_t border = static_cast<uint32_t>(self.border()) & 0xff;
		eng::surface_draw_frame_rect(surface, area, border, border);
	}
	civ3::storage_t<civ3::UiRect> rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	civ3::ui::scroll_bar_thumb_rect(self, rect);
	eng::form_fill_area(self.form(), rect, self.settings()[0].get());
	if (const civ3::gaddr<civ3::Sprite> track = self.colors()[1]) {
		const int32_t h = size(self, height_slot);
		const int32_t w = size(self, width_slot);
		eng::surface_tile_sprite(surface, civ3::Sprite(track), 0u, 0u, 0u, 0u, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	}
	if (const civ3::Sprite picture(self.colors()[0]); picture) {
		const int32_t py = rect.top() + (rect.bottom() - picture.height() - rect.top()) / 2;
		const int32_t px = rect.left() + (rect.right() - picture.width() - rect.left()) / 2;
		eng::sprite_draw(picture, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), civ3::Palette::none());
	}
	for (int32_t k = 0; k < static_cast<int32_t>(self.settings()[1]); ++k) {
		eng::surface_draw_frame_rect(surface, rect.as<civ3::Clip>(), self.settings()[2].get(), self.settings()[3].get());
		rect.left() += 1;
		rect.top() += 1;
		rect.right() -= 1;
		rect.bottom() -= 1;
	}
}
// The resize to width and height: the arrows' size, the last arrow resized
// (its slot 0xc) and moved to the far end.
uint32_t civ3::ui::scroll_bar_resize(ScrollBar self, int32_t width, int32_t height) {
	self.button_size() = width > height ? height : width;
	civ3::ui::scroll_bar_reset_thumb(self);
	const Window last = self.last().control().form().window();
	const bool inset = self.border() != -1;
	const int32_t side = inset ? self.button_size() - 2 : self.button_size();
	last.resize(side, side, 0u, 0u);
	const int32_t k = inset ? 1 : 0;
	const int32_t y = width > height ? k : height - self.button_size() + k;
	const int32_t x = width > height ? width - self.button_size() + k : k;
	return eng::window_move(last, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}
// ------------------------------------------------------------ input

// The pointer moved while it holds the press: the thumb dragged to it, or
// the page's repeat (once its first delay has passed) while the pointer is
// past the thumb; the parent told of a change.
void civ3::ui::scroll_bar_mouse_move(ScrollBar self, int32_t input_px, int32_t input_py) {
	if (!self.pointer_entered()) {
		self.pointer_entered() = 1;
		if (eng::feedback_on()) eng::feedback_play(civ3::source_literals::str_mouseoverleft.ptr());
	}
	gaddr<civ3::Window> holder = window_system().hovered_window().get();
	if (!holder) holder = window_system().secondary_hovered_window().get();
	if (holder != self.ptr().as<civ3::Window>() || !window_system().left_pressed().get()) return;
	civ3::scroll_bar_keyed() = 0;
	const int32_t before = self.position();
	// The pointer's place, in the argument slots, which the drag changes
	// and the mouse's position fills.

	const civ3::Local<int32_t> px = civ3::local_view<int32_t>(input_px), py = civ3::local_view<int32_t>(input_py);
	const civ3::UiRect thumb = self.thumb();
	if (self.repeat_direction() == 0) {
		const int32_t w = thumb.right() - thumb.left();
		int32_t track = -3 * w;
		if (self.border() != -1) track -= 2;
		const int32_t width = size(self, width_slot);
		const bool across = width > size(self, height_slot);
		track += size(self, across ? width_slot : height_slot);
		const civ3::Local<int32_t> place = across ? px : py;
		int32_t p = place.get() - w;
		if (self.border() != -1) --p;
		place.set(p);
		const int32_t low = self.minimum(), high = self.maximum();
		self.position() = civ3::checked_div(static_cast<int32_t>(static_cast<uint32_t>(p - (w >> 1)) * static_cast<uint32_t>(high - low)), track, "scroll_bar_mouse_move") + low;
		self.drag() = p;
		const int32_t pos = self.position();
		self.position() = low > (high < pos ? high : pos) ? low : (high < pos ? high : pos);
	} else {
		const uint32_t since = self.repeating();
		const uint32_t elapsed = platform::timer::milliseconds() - since;
		if (since && static_cast<int32_t>(elapsed) < 2 * static_cast<int32_t>(self.arrow_repeat_interval())) {
			if (eng::engine_primary_mouse_down())
				eng::window_from_pointer(self.form().window(), px.ptr(), py.ptr());
			return;
		}
		if (!since) self.repeating() = static_cast<int32_t>(platform::timer::milliseconds());
		const int32_t width = size(self, width_slot);
		const bool across = width > size(self, height_slot);
		const int32_t p = (across ? px : py).get();
		const int32_t far = across ? thumb.right() : thumb.bottom(), near = across ? thumb.left() : thumb.top();
		if (p > far && self.repeat_direction() > 0) {
			self.position() = self.position() + self.page();
			if (self.position() > self.maximum()) self.position() = self.maximum();
		} else if (p < near && self.repeat_direction() < 0) {
			self.position() = self.position() - self.page();
			if (self.position() < self.minimum()) self.position() = self.minimum();
		}
		eng::window_from_pointer(self.form().window(), px.ptr(), py.ptr());
		eng::engine_primary_mouse_down();
	}
	civ3::engine::window_handling() = parent_of(self);
	if (before != self.position()) tell(self, true);
	refresh(self);
}
// The pointer has left it.
void civ3::ui::scroll_bar_mouse_leave(ScrollBar self, int32_t, int32_t) {
	self.pointer_entered() = 0;
}
// The press: on the track before or after the thumb, a page's repeat that
// way (the move's handler, slot 0x6c, at once); on the thumb, a drag. The
// sound, and the input held.
void civ3::ui::scroll_bar_press(ScrollBar self, int32_t x, int32_t y) {
	const int32_t width = size(self, width_slot);
	const bool across = width > size(self, height_slot);
	const int32_t p = across ? x : y;
	const civ3::UiRect thumb = self.thumb();
	const int32_t near = across ? thumb.left() : thumb.top(), far = across ? thumb.right() : thumb.bottom();
	if (p < near || p > far) {
		self.repeat_direction() = p < near ? -1 : 1;
		self.repeating() = 0;
		self.form().window().mouse_move(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	} else {
		self.repeat_direction() = 0;
	}
	if (eng::feedback_on()) eng::feedback_play(civ3::source_literals::str_mousescroll.ptr());
	const auto state = window_system();
	if (!state.input_holder()) {
		state.input_holder() = self.form().window();
		state.secondary_input_holder() = nullptr;
	}
}
// The release: refreshed, the sound stopped and the input let go.
void civ3::ui::scroll_bar_release(const civ3::ScrollBar self, uint32_t, uint32_t) {
	refresh(self);
	if (eng::feedback_on()) eng::feedback_stop(civ3::source_literals::str_mousescroll.ptr());
	const auto state = window_system();
	if (state.input_holder().get() == self.ptr().as<civ3::Window>()) {
		state.input_holder() = nullptr;
		self.form().window().released();
	}
	if (state.secondary_input_holder().get() == self.ptr().as<civ3::Window>()) state.secondary_input_holder() = nullptr;
	return;
}
// The end of a drag or a repeat: the parent told of the value.
void civ3::ui::scroll_bar_drop(const civ3::ScrollBar self, uint32_t, uint32_t) {
	civ3::scroll_bar_keyed() = 0;
	civ3::engine::window_handling() = parent_of(self);
	tell(self, false);
	self.drag() = -1;
	refresh(self);
	return;
}
// A key (unused, key): Home and End to the ends, and up and down Page Up and
// Page Down by a page; 1 if it moved, 0 for another key or an end already.
uint32_t civ3::ui::scroll_bar_key(ScrollBar self, uint32_t, uint32_t key) {
	civ3::scroll_bar_keyed() = 1;
	const int32_t width = size(self, width_slot);
	const bool across = width > size(self, height_slot);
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
	civ3::engine::window_handling() = parent_of(self);
	tell(self, false);
	self.drag() = -1;
	refresh(self);
	return 1;
}
// An arrow held (1 back, 2 on): a step at the arrows' rate (arrow_repeat_interval's
// word, a step at most each such ms after the first, and arrow_repeats_per_second's steps
// a second, the thread sleeping the rest), the parent told during it.
uint32_t civ3::ui::scroll_bar_arrow_repeat(ScrollBar self, uint32_t arrow) {
	const uint32_t start = platform::timer::milliseconds();
	const uint32_t since = static_cast<uint32_t>(self.repeating());
	if (since) {
		const uint32_t elapsed = platform::timer::milliseconds() - since;
		if (static_cast<int32_t>(elapsed) < static_cast<int32_t>(self.arrow_repeat_interval())) return 1;
	} else {
		self.repeating() = static_cast<int32_t>(platform::timer::milliseconds());
	}
	civ3::scroll_bar_keyed() = 0;
	const int32_t before = self.position();
	if (arrow == 1 && self.position() > self.minimum()) self.position() = before - 1;
	else if (arrow == 2 && self.position() < self.maximum()) self.position() = before + 1;
	civ3::engine::window_handling() = parent_of(self);
	if (before != self.position()) tell(self, true);
	self.drag() = -1;
	refresh(self);
	const uint32_t elapsed = platform::timer::milliseconds() - start;
	const uint32_t rate = self.arrow_repeats_per_second();
	if (!rate) civ3::divide_error("scroll_bar_arrow_repeat");
	const uint32_t wait = 1000 / rate;
	if (elapsed < wait) platform::timer::sleep(wait - elapsed);
	return 1;
}
// An arrow clicked (1 back, 2 on): a step, the parent told.
void civ3::ui::scroll_bar_arrow_click(ScrollBar self, uint32_t arrow) {
	self.repeating() = 0;
	civ3::engine::window_handling() = parent_of(self);
	civ3::scroll_bar_keyed() = 0;
	if (arrow == 1 && self.position() > self.minimum()) self.position() = self.position() - 1;
	else if (arrow == 2 && self.position() < self.maximum()) self.position() = self.position() + 1;
	tell(self, false);
	self.drag() = -1;
	refresh(self);
}
