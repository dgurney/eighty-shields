// The control's base and the button's input: its constructor, reset and
// destructor, its text and the defaults of its styles and fonts, and what it
// does as the pointer enters, leaves, presses and lets go of it, with its
// hover tooltip and the repeat of a held press.
//
// The parent (Window::parent) is told through its vtable: 0xc4 (hovered:
// id, 1 or 0), 0xc8 (pressed again: id; non-zero repeats), 0xcc (let go:
// id), 0xd0 (pressed: id), 0xd4 (clicked: id) and 0xd8 (state: id, state).
// Its event hooks 14 and 24 to 27 are told, through their slot 0x1c, of the
// pointer entering, of a press repeated, of a release, a press and a click.
#include "civ3/guest/frame.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/controls.h"

namespace {

using civ3::Button;
using civ3::Control;
using civ3::Code;
using civ3::Form;
using civ3::Window;
using civ3::engine::window_system;
namespace eng = civ3::engine;
namespace ui = civ3::ui;

CIV3_GLOBAL_INIT(control_defaults, control_defaults, uint32_t[2], {2, 2});
CIV3_GLOBAL(control_settings, control_settings, int32_t[5]);
CIV3_GLOBAL(control_setting_defaults, control_setting_defaults, int32_t[2]);
CIV3_GLOBAL(control_static_word, control_static_word, uint32_t);
CIV3_GLOBAL(button_hover_hook, button_hover_hook, Code<void()>);
CIV3_GLOBAL(ok_click_hook, ok_click_hook, Code<void()>);
CIV3_GLOBAL(cancel_click_hook, cancel_click_hook, Code<void()>);

namespace crt = civ3::crt;

// The window that holds the pointer: the hovered one, or its second.
civ3::gaddr<civ3::Window> pointer_window() {
	const auto state = window_system();
	const civ3::gaddr<civ3::Window> first = state.hovered_window().get();
	return first ? first : state.secondary_hovered_window().get();
}

Window parent_of(Control self) { return self.form().window().parent()->window(); }

// The callers read the parent's hook table without testing the parent.
void tell_hook(Control self, uint32_t kind) {
	const civ3::WindowEventHook hook = *parent_of(self).event_hooks()[kind];
	if (hook) hook.notify();
}
constexpr uint32_t hook_hover = 14, hook_repeat = 24, hook_release = 25, hook_press = 26, hook_click = 27;

void refresh(Control self) { self.form().window().refresh(); }

// The form's surface rectangle translated to the control's own coordinates.
void own_area(Control self, civ3::UiRect rect) {
	const eng::WindowSurface surface = civ3::cast<eng::WindowSurface>(self.form().surface().jgl_surface().get());
	if (surface) surface.get_bounds(rect);
	const int32_t left = rect.left(), top = rect.top();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = rect.right() - left;
	rect.bottom() = rect.bottom() - top;
}

bool contains(int32_t x, int32_t y, civ3::UiRect rect) {
	return ui::rect_contains(x, y, rect);
}

void leave(Control self) {
	eng::timer_stop(self.hover_timer());
	if (self.tooltip()) eng::tooltip_hide();
	self.hovered() = 0;
	if (const Window parent = parent_of(self)) parent.button_hovered(self.id().get(), 0u);
	refresh(self);
}

void release_input(Control self) {
	const auto state = window_system();
	if (civ3::same_place(state.input_holder().get(), self)) {
		state.input_holder() = nullptr;
		self.form().window().released();
	}
	if (civ3::same_place(state.secondary_input_holder().get(), self)) state.secondary_input_holder() = nullptr;
}

void start_repeat(Control self, uint32_t event, int32_t delay, bool window) {
	const civ3::TimerMethod timer = civ3::timer_method<&ui::button_timer>();
	if (window)
		eng::timer_set_window(self.repeat_timer(), timer, event, self, static_cast<uint32_t>(delay), 5u);
	else
		eng::timer_set_method(self.repeat_timer(), timer, event, self, static_cast<uint32_t>(delay), 5u);
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

// ------------------------------------------------------------ the base

// The control's constructor: its form, its two timers and its defaults.
civ3::Control civ3::ui::control_construct(const civ3::Control self) {
	eng::form_construct(self.form());
	eng::timer_construct(self.hover_timer());
	eng::timer_construct(self.repeat_timer());
	self.form().window().vtable() = CIV3_VTABLE(control_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(control_part_vtable);
	self.unknown_5ec() = control_defaults()[0].get();
	self.unknown_5f0() = control_defaults()[1].get();
	self.unknown_574() = 0;
	self.hovered() = 0;
	self.repeat_delay() = -1;
	self.repeat_interval() = -1;
	self.id() = 0;
	self.pressed() = 0;
	self.text() = nullptr;
	self.tooltip() = nullptr;
	self.group() = 0;
	self.quiet() = 0;
	self.click_callback() = nullptr;
	self.press_callback() = nullptr;
	self.setting_60c() = static_cast<int32_t>(control_setting_defaults()[0].get());
	self.setting_5fc() = static_cast<int32_t>(control_settings()[0].get());
	self.setting_600() = static_cast<int32_t>(control_settings()[1].get());
	self.setting_604() = static_cast<int32_t>(control_settings()[2].get());
	self.setting_608() = static_cast<int32_t>(control_settings()[3].get());
	self.setting_610() = static_cast<int32_t>(control_setting_defaults()[1].get());
	self.pressed_at() = 0;
	self.min_press() = control_settings()[4].get();
	return self;
}
// The reset (Window::reset_slot): the cursor refreshed, the defaults again and
// the text and tooltip freed.
uint32_t civ3::ui::control_reset(const civ3::Control self) {
	eng::form_reset(self.form());
	self.unknown_5ec() = control_defaults()[0].get();
	self.unknown_5f0() = control_defaults()[1].get();
	self.unknown_574() = 0;
	self.hovered() = 0;
	self.pressed() = 0;
	self.id() = 0;
	self.repeat_delay() = -1;
	self.repeat_interval() = -1;
	self.quiet() = 0;
	self.click_callback() = nullptr;
	self.press_callback() = nullptr;
	self.setting_60c() = static_cast<int32_t>(control_setting_defaults()[0].get());
	self.setting_5fc() = static_cast<int32_t>(control_settings()[0].get());
	self.setting_600() = static_cast<int32_t>(control_settings()[1].get());
	self.setting_604() = static_cast<int32_t>(control_settings()[2].get());
	self.setting_608() = static_cast<int32_t>(control_settings()[3].get());
	self.setting_610() = static_cast<int32_t>(control_setting_defaults()[1].get());
	self.pressed_at() = 0;
	self.min_press() = control_settings()[4].get();
	if (self.text()) {
		crt::free(civ3::gaddr<void>(self.text().get()));
		self.text() = nullptr;
	}
	if (self.tooltip()) {
		crt::free(civ3::gaddr<void>(self.tooltip().get()));
		self.tooltip() = nullptr;
	}
	self.group() = 0;
	return 0;
}
// The control's destructor: its reset, its timers' and its form's.
uint32_t civ3::ui::button_base_destruct(const civ3::Control self) {
	self.form().window().vtable() = CIV3_VTABLE(control_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(control_part_vtable);
	civ3::ui::control_reset(self);
	eng::timer_destruct(self.repeat_timer());
	eng::timer_destruct(self.hover_timer());
	return eng::form_destruct(self.form());
}
civ3::Control civ3::ui::control_delete(Control self, uint32_t flags) {
	button_base_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}
// The surface part's slot 3 adjusts to the enclosing control.
civ3::Control civ3::ui::control_part_delete(Surface surface, uint32_t flags) {
	return control_delete(Form::from_surface(surface).as<Control>(), flags);
}
// ------------------------------------------------------------ text and defaults

// The surface's text styles 0 to 2 (normal, braces, brackets) in the
// palette of the controls, once the control is in a parent.
uint32_t civ3::ui::button_set_text_style0(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(self)) return 0;
	const Surface surface = self.form().surface();
	eng::surface_set_palette(surface, *button_palette());
	eng::surface_set_style0(surface, colour, shadow, dx, dy);
	return 0u;
}
uint32_t civ3::ui::button_set_text_style1(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(self)) return 0;
	const Surface surface = self.form().surface();
	eng::surface_set_palette(surface, *button_palette());
	eng::surface_set_style_braces(surface, colour, shadow, dx, dy);
	return 0u;
}
uint32_t civ3::ui::button_set_text_style2(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(self)) return 0;
	const Surface surface = self.form().surface();
	eng::surface_set_palette(surface, *button_palette());
	eng::surface_set_style_brackets(surface, colour, shadow, dx, dy);
	return 0u;
}
// The buttons' default text style 0: colour, shadow colour and offsets.
int32_t civ3::ui::button_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	button_text_colors()[0] = color;
	button_shadow_colors()[0] = shadow;
	button_shadow_dx()[0] = dx;
	button_shadow_dy()[0] = dy;
	return dy;
}
// The buttons' default fonts: 3 without a main font; the main one kept
// where its jgl font is missing.
uint32_t civ3::ui::button_set_default_fonts(DrawingFont main, gaddr<DrawingFont> hover, gaddr<DrawingFont> pressed) {
	if (!main) return 3;
	if (main.jgl_font()) button_fonts()[0].set(main);
	button_fonts()[1].set(hover);
	button_fonts()[2].set(pressed);
	return 0;
}
// The text, a copy in the heap (none for null): 0, or 4 without room.
uint32_t civ3::ui::button_set_text(Control self, gaddr<const char> text) {
	if (self.text()) {
		crt::free(civ3::gaddr<void>(self.text().get()));
		self.text() = nullptr;
	}
	if (!text) return 0;
	const Bytes source(text);
	const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
	self.text().set(crt::malloc(size).as<int8_t>());
	if (!self.text()) return 4;
	Bytes(self.text()).copy(source, size);
	return 0;
}

// The static initializer of a word that nothing else reads.
void civ3::ui::control_static_init() {
	control_static_word() = 0;
	return;
}
// ------------------------------------------------------------ input

// The pointer moved to x, y: a drag while it holds the press, else its
// entering (the hover's sound, the parent told, the tooltip's timer or the
// tooltip) or leaving.
uint32_t civ3::ui::button_mouse_move(Button self, int32_t x, int32_t y) {
	const Control control = self.control();
	if (civ3::same_place(pointer_window(), self)) return button_drag(control, x, y);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	own_area(control, rect);
	const bool inside = contains(x, y, rect);
	if (!inside) {
		if (control.hovered() != 1) return 0u;
		eng::window_set_cursor(control.form().window(), 0x7f00u);
		leave(control);
		return 0u;
	}
	if (control.hovered()) return 0u;
	if (const auto hook = button_hover_hook().get()) hook();
	control.hovered() = 1;
	tell_hook(control, hook_hover);
	const gaddr<const char> sound = self.sound().get().as<const char>();
	if (eng::feedback_on()) eng::feedback_play(sound);
	if (const Window parent = parent_of(control)) parent.button_hovered(control.id().get(), 1u);
	if (control.tooltip()) {
		const int32_t delay = self.unknown_630().get();
		if (delay) {
			eng::timer_configure_method(control.hover_timer(), civ3::timer_method<&button_timer>(), 0u, self, u32(delay), 5u);
			eng::timer_start_window(control.hover_timer());
			refresh(control);
			return 0u;
		}
		button_timer_event(control, 0u);
	}
	refresh(control);
	return 0u;
}
// The pointer left: passed on (slot 0x6c) while it holds the press.
uint32_t civ3::ui::button_mouse_leave(Control self, int32_t x, int32_t y) {
	if (civ3::same_place(pointer_window(), self) && window_system().left_pressed().get() == 1) {
		self.form().window().mouse_move(u32(x), u32(y));
		return 0u;
	}
	if (self.hovered() == 1) leave(self);
	return 0u;
}
// The press: the window holding the input, then the first press told (and
// its repeat started), or a press again noted with its time, told, and its
// repeat started where the parent asks for one, and the press callback.
void civ3::ui::button_press(const civ3::Control self, uint32_t, uint32_t) {
	const auto input = window_system();
	if (!input.input_holder()) {
		input.input_holder() = self.form().window();
		input.secondary_input_holder() = nullptr;
	}
	eng::tooltip_hide();
	if (!self.pressed()) {
		self.pressed() = 1;
		tell_hook(self, hook_press);
		parent_of(self).button_pressed(self.id().get());
		refresh(self);
		if (self.repeat_delay() == -1) return;
		start_repeat(self, 1, self.repeat_delay(), true);
		return;
	}
	self.pressed_at() = platform::timer::milliseconds();
	civ3::ui::window_handling() = parent_of(self);
	if (!self.quiet()) {
		tell_hook(self, hook_repeat);
		const uint32_t again = parent_of(self).button_repeated(self.id().get());
		if (again && self.repeat_delay() != -1) start_repeat(self, 1, self.repeat_delay(), true);
	}
	if (const civ3::Code<void(int32_t)> press = self.press_callback(); press) press(self.id());
	return;
}
// The release: the input let go, the repeat stopped, the press held for its
// least time (the thread sleeps the rest), and the release told.
void civ3::ui::button_release(const civ3::Control self, uint32_t, uint32_t) {
	release_input(self);
	if (!parent_of(self)) return;
	eng::timer_stop(self.repeat_timer());
	const uint32_t held = platform::timer::milliseconds() - self.pressed_at();
	if (held < self.min_press()) platform::timer::sleep(self.min_press() - held);
	if (self.pressed() != 1) return;
	self.pressed() = 0;
	tell_hook(self, hook_release);
	parent_of(self).button_released(self.id().get());
	refresh(self);
	return;
}
// A virtual method that does nothing and returns 0, of two arguments.
uint32_t civ3::ui::control_ignore(uint32_t, uint32_t, uint32_t) {
		return 0;
}
// The pointer's message passed on (slot 0x6c) while the control holds the
// press.
uint32_t civ3::ui::button_forward_held(Control self, int32_t x, int32_t y) {
	if (civ3::same_place(pointer_window(), self) && window_system().left_pressed().get() == 1) {
		self.form().window().mouse_move(u32(x), u32(y));
		return 0u;
	}
	return 0u;
}
// The drag of a held press: leaving the control lets go of the press (and
// tells it), coming back presses it again (its repeat started) and moving
// within it passes the move on (slot 0x78) while the primary button is down.
uint32_t civ3::ui::button_drag(Control self, int32_t x, int32_t y) {
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	own_area(self, rect);
	if (!civ3::same_place(pointer_window(), self) || !window_system().left_pressed().get()) return 0u;
	const bool inside = contains(x, y, rect);
	if (!inside && self.pressed() == 1) {
		eng::timer_stop(self.repeat_timer());
		self.pressed() = 0;
		tell_hook(self, hook_release);
		parent_of(self).button_released(self.id().get());
		refresh(self);
		return 0u;
	}
	if (!inside) return 0u;
	if (self.pressed()) {
		if (eng::engine_primary_mouse_down())
			return self.form().window().left_button_down(x, y);
		return 0u;
	}
	if (self.repeat_delay() != -1) start_repeat(self, 1, self.repeat_delay(), false);
	self.pressed() = 1;
	tell_hook(self, hook_press);
	parent_of(self).button_pressed(self.id().get());
	refresh(self);
	return 0u;
}
// The tooltip shown now, for a control that has one.
uint32_t civ3::ui::button_show_tip_now(Control self, int32_t, int32_t) {
	if (self.tooltip()) button_timer_event(self, 0u);
	return 0u;
}
// The click: the input let go, then (unless quiet) the callbacks of the
// ids -1 and -2, the hook, the group's choice and the parent told; the
// click callback, and the press ended.
void civ3::ui::button_click(const civ3::Control self, uint32_t, uint32_t) {
	release_input(self);
	civ3::ui::window_handling() = parent_of(self);
	if (!self.quiet()) {
		const int32_t id = self.id();
		const Code<void()> hook = id == -1 ? ok_click_hook().get()
		                         : id == -2 ? cancel_click_hook().get() : Code<void()>(nullptr);
		if (hook) hook();
		tell_hook(self, hook_click);
		// The original first asks the button's radio group, where it has
		// one; nothing gives a button one.
		parent_of(self).invoke_button(self.id().get());
	}
	if (const civ3::Code<void(int32_t)> click = self.click_callback(); click) click(self.id());
	if (self.pressed() == 1) {
		self.pressed() = 0;
		refresh(self);
	}
	return;
}
// The refresh (slot 0x124), of one argument.
uint32_t civ3::ui::control_refresh1(Control self, uint32_t) { return self.form().window().refresh(); }
// The timers' callback (event, control).
uint32_t civ3::ui::button_timer(uint32_t event, Control receiver) {
	if (const Control self = receiver) return button_timer_event(self, event);
	return 0u;
}
// A timer's event: 0 shows the tooltip at the control's place on the
// screen, if it is shown; 1 starts the repeat; others repeat the press
// (slot 0x78 at 0, 0).
uint32_t civ3::ui::button_timer_event(Control self, uint32_t event) {
	civ3::storage_t<int32_t> y_storage = static_cast<int32_t>(event);
	if (event == 0) {
		eng::timer_stop(self.hover_timer());
		if (!eng::window_shown(self.form().window())) return 0u;
		if (!self.tooltip()) return 0u;
		// The point that window_to_screen moves: x a local, y the argument's
		// slot; the rectangle a local whose address the tooltip takes.

		civ3::storage_t<int32_t> x_storage{};
		const Local<int32_t> x = civ3::local_view<int32_t>(x_storage), y = civ3::local_view<int32_t>(y_storage);
		civ3::storage_t<UiRect> rect_storage{};
		const UiRect rect = civ3::local_view<UiRect>(rect_storage);
		const Window window = self.form().window();
		rect.left() = window.area_left();
		rect.top() = window.area_top();
		rect.right() = window.area_right();
		rect.bottom() = window.area_bottom();
		x.set(0);
		y.set(0);
		eng::window_to_screen(window, x.ptr(), y.ptr());
		const int32_t dx = x.get() - rect.left();
		const int32_t dy = y.get() - rect.top();
		rect.left() += dx;
		rect.top() += dy;
		rect.right() += dx;
		rect.bottom() += dy;
		eng::window_show_tip(window, self.tooltip().get().as<char>(), rect);
		return 0u;
	}
	if (event == 1) {
		start_repeat(self, 2, self.repeat_interval() > 0 ? self.repeat_interval() : self.repeat_delay(), false);
		return 0u;
	}
	return self.form().window().left_button_down(0, 0);
}
// The state (unknown_578), which a radio group sets: refreshed and the
// parent told when it changes.
void civ3::ui::control_set_state(const civ3::Control self, const int32_t value) {
	if (value == self.unknown_578()) return;
	self.unknown_578() = value;
	refresh(self);
	if (const Window parent = parent_of(self)) parent.button_state(self.id().get(), value);
	return;
}
// ------------------------------------------------------------ the draw

namespace {

// The button's frame: its locals as the original's frame has them (the
// rectangle at -0x2e0, a surface of its own at -0x2c4), and its calls
// below them.

enum FramePiece : uint32_t { left, right, top, bottom, top_left, top_right, bottom_left, bottom_right, centre };

struct Draw {
		const Button button;
	const civ3::Surface surface;
	const civ3::UiRect rect;

	int32_t width() const {
		const civ3::JglSurface drawing = civ3::drawing_surface(surface);
		return drawing ? static_cast<int32_t>(drawing.width()) : 0;
	}
	int32_t height() const {
		const civ3::JglSurface drawing = civ3::drawing_surface(surface);
		return drawing ? static_cast<int32_t>(drawing.height()) : 0;
	}
	civ3::Sprite sprite(FramePiece piece, uint32_t state) const { return *button.piece_sprites()[piece][state]; }
	static int32_t w_of(civ3::Sprite sprite) { return sprite.width(); }
	static int32_t h_of(civ3::Sprite sprite) { return sprite.height(); }
	void draw(civ3::Sprite sprite, int32_t x, int32_t y) {
		eng::sprite_draw(sprite, surface, u32(x), u32(y), civ3::Palette::none());
	}
	void tile(civ3::Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		eng::surface_tile_sprite(surface, sprite, 0u, 0u, u32(x), u32(y), u32(w), u32(h));
	}
	void frame(uint32_t light, uint32_t dark) {
		eng::surface_draw_frame_rect(surface, rect.as<civ3::Clip>(), light, dark);
	}
	void inset() {
		rect.left() += 1;
		rect.top() += 1;
		rect.right() -= 1;
		rect.bottom() -= 1;
	}
};

// The nine pieces of a framed button (its sprite tables by state, of
// corners, edges and the centre), as many as it has.
void draw_pieces(Draw& d, uint32_t st) {
	const auto s = [&](FramePiece part) { return d.sprite(part, st); };
	d.draw(s(top_left), 0, 0);
	int32_t pieces = 1;
	if (s(top_right)) {
		pieces = 2;
		d.draw(s(top_right), d.width() - Draw::w_of(s(top_right)), 0);
	}
	if (s(bottom_left)) {
		++pieces;
		d.draw(s(bottom_left), 0, d.height() - Draw::h_of(s(bottom_left)));
	}
	if (s(bottom_right)) {
		++pieces;
		const int32_t h = d.height();
		const int32_t w = d.width();
		d.draw(s(bottom_right), w - Draw::w_of(s(bottom_right)), h - Draw::h_of(s(bottom_right)));
	}
	if (s(left) && s(top_left) && s(bottom_left)) {
		++pieces;
		const int32_t h = d.height();
		d.tile(s(left), 0, Draw::h_of(s(top_left)), Draw::w_of(s(left)),
		       h - Draw::h_of(s(bottom_left)) - Draw::h_of(s(top_left)));
	}
	if (s(right) && s(top_right) && s(bottom_right)) {
		++pieces;
		const int32_t h = d.height();
		const int32_t w = d.width();
		d.tile(s(right), w - Draw::w_of(s(right)), Draw::h_of(s(top_right)), Draw::w_of(s(right)),
		       h - Draw::h_of(s(bottom_right)) - Draw::h_of(s(top_right)));
	}
	if (s(top) && s(top_left) && s(top_right)) {
		++pieces;
		const int32_t w = d.width();
		d.tile(s(top), Draw::w_of(s(top_left)), 0,
		       w - Draw::w_of(s(top_right)) - Draw::w_of(s(top_left)), Draw::h_of(s(top)));
	}
	if (s(bottom) && s(bottom_left) && s(bottom_right)) {
		++pieces;
		const int32_t w = d.width();
		const int32_t h = d.height();
		d.tile(s(bottom), Draw::w_of(s(bottom_left)), h - Draw::h_of(s(bottom)),
		       w - Draw::w_of(s(bottom_left)) - Draw::w_of(s(bottom_right)), Draw::h_of(s(bottom)));
	}
	if (s(centre) && pieces == 8) {
		const int32_t h = d.height();
		const int32_t w = d.width();
		// Its x is the right edge's width, as the original has it.
		d.tile(s(centre), Draw::w_of(s(right)), Draw::h_of(s(top)),
		       w - Draw::w_of(s(left)) - Draw::w_of(s(right)),
		       h - Draw::h_of(s(bottom)) - Draw::h_of(s(top)));
	}
}

} // namespace

// The draw: the background (a picture of the state, blended through the
// alpha sprite where it has one; a fill of the state's colour; the nine
// pieces of a frame; or frame lines), then the text, centred, cut with
// "..." where it does not fit, unless the parent draws it (its slot 0x14).
uint32_t civ3::ui::button_draw(Button button) {
	const Control self = button.control();
	const Window parent = parent_of(self);
	window_handling() = parent;
	if (!parent) return 0u;
	if (const JglObject graphics = *jgl_object_ptr()) graphics.set_sprite_scale(1u, 1u, 1u);

	civ3::storage_t<UiRect> d_storage{};
	Draw d{button, self.form().surface(), civ3::local_view<UiRect>(d_storage)};
	eng::surface_set_palette(d.surface, *button_palette());
	const eng::WindowSurface drawing = civ3::cast<eng::WindowSurface>(d.surface.jgl_surface().get());
	if (drawing) drawing.get_bounds(d.rect);
	const uint32_t clear = drawing ? civ3::cast<eng::WindowSurface>(d.surface.jgl_surface().get()).clear_colour() : 0xff;
	eng::form_clear(self.form(), clear);
	int32_t st = button.unknown_634();
	if (st < 0 || st >= 3) {
		if (self.pressed() || self.unknown_578()) st = 2;
		else st = self.hovered() != 0 ? 1 : 0;
	}
	const uint32_t s = static_cast<uint32_t>(st);
	if (const Sprite picture = *button.images()[s]) {
		const Sprite alpha(button.alpha());
		const Surface canvas(button.unknown_664());
		if (alpha && canvas) {
			// The background behind the button, copied into a surface of its
			// own, then the picture blended over it through the alpha.
			civ3::storage_t<Surface> local_storage{};
			const Surface local = civ3::local_view<Surface>(local_storage);
			eng::surface_construct(local);
			const int32_t h0 = d.height(), w0 = d.width();
			eng::surface_init(local, u32(w0), u32(h0), 0x10u, 1u, 0u, 0u);
			const int32_t h1 = d.height(), w1 = d.width(), h2 = d.height(), w2 = d.width();
			const Window window = self.form().window();
			eng::surface_copy_scaled(canvas, local, u32(window.area_left()), u32(window.area_top()), u32(w2), u32(h2), 0u, 0u, u32(w1), u32(h1));
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(picture);
			const int32_t w = d.width();
			eng::sprite_draw_for_hud(picture, alpha, local, d.surface, u32((w - Draw::w_of(picture)) / 2), u32((h - ph) / 2), Palette::none());
			eng::surface_destruct(local);
		} else {
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(picture);
			const int32_t w = d.width();
			d.draw(picture, (w - Draw::w_of(picture)) / 2, (h - ph) / 2);
		}
	} else if (const SurfaceFrame color = *button.state_fills()[s]) {
		eng::surface_draw_sprite_frame(d.surface, d.rect.as<Clip>(), color);
	} else if (d.sprite(top_left, s)) {
		draw_pieces(d, s);
	} else {
		int32_t drawn = 0;
		const uint32_t outline = u32(self.setting_60c());
		if (outline != 0xffffffff) {
			d.frame(outline, outline);
			d.inset();
			const uint32_t flags = parent.flags();
			if (!(flags & 0x1000) && eng::window_is_focused(self.form().window())) {
				d.frame(u32(self.setting_60c()), u32(self.setting_60c()));
				d.inset();
				drawn = 1;
			}
		}
		const bool pressed = self.pressed() != 0;
		for (; drawn < self.setting_608(); ++drawn) {
			const uint32_t light = u32(self.setting_600()), dark = u32(self.setting_604());
			d.frame(pressed ? dark : light, pressed ? light : dark);
			d.inset();
		}
		if (pressed) {
			const int32_t k = self.setting_608();
			d.rect.left() += k;
			d.rect.top() += k;
			d.rect.right() += k;
			d.rect.bottom() += k;
		}
	}
	const gaddr<const char> text = self.text().get().as<const char>();
	if (!text || !Bytes(text).at<uint8_t>(0).get()) return 0u;
	if (const int32_t style = button.unknown_63c()[s]; style >= 0)
		button_set_text_style0(self, u32(style), 0xffffffffu, 1, 1);
	const Window text_parent = parent_of(self);
	if (!text_parent) return 0u;
	if (text_parent.draw_button_text(self.form().window(), self.text().get().as<const char>(), self.id().get()))
		return 0u;
	if (s == 2) {
		const int32_t dx = static_cast<int32_t>(self.unknown_5ec()), dy = static_cast<int32_t>(self.unknown_5f0());
		d.rect.left() += dx;
		d.rect.top() += dy;
		d.rect.right() += dx;
		d.rect.bottom() += dy;
	}
	const int32_t height = static_cast<int32_t>(eng::surface_wrap(d.surface, self.text().get().as<const char>(), d.rect.right() - d.rect.left() - 6, gaddr<gaddr<const char>>(nullptr), gaddr<uint32_t>(nullptr)));
	const int32_t line = static_cast<int32_t>(eng::surface_line_height(d.surface));
	const int32_t base = static_cast<int32_t>(eng::surface_baseline_height(d.surface));
	const int32_t top = d.rect.top();
	const int32_t y = (d.rect.bottom() - top - (height - line + base)) / 2 + top;
	if (y >= 0) {
		bool fits = d.surface.lines() >= 2;
		if (!fits) {
			const int32_t room = d.rect.right() - d.rect.left() - 6;
			const int32_t width = static_cast<int32_t>(
				eng::surface_text_width(d.surface, self.text().get().as<const char>()));
			fits = width <= room;
		}
		if (fits) {
			const int32_t left = d.rect.left();
			return eng::surface_draw_text_fit(d.surface, self.text().get().as<const char>(), left + 3, y, d.rect.right() - left - 6);
		}
	}
	// Too long: the text cut at the room less "...", then "..." after it.
	d.rect.left() += 3;
	d.rect.right() -= 3;
	const gaddr<const char> ellipsis = source_literals::str_ellipsis.ptr();
	const int32_t dots = static_cast<int32_t>(eng::surface_text_width(d.surface, ellipsis));
	d.rect.right() = d.rect.right() - dots;
	const Clip clip = d.rect.as<Clip>();
	eng::surface_set_clip(d.surface, clip);
	if (const gaddr<const char> line_text = self.text().get().as<const char>(); line_text)
		eng::surface_draw_text_left_in_rect(d.surface, line_text, clip, static_cast<int32_t>(Bytes(line_text).str().size()));
	if (const JglSurface surface = drawing_surface(d.surface)) surface.reset_clip();
	const int32_t span = d.rect.right() - d.rect.left();
	d.rect.right() = d.rect.right() + span;
	d.rect.left() = d.rect.left() + span;
	return eng::surface_draw_text_left_in_rect(d.surface, ellipsis, clip, 3);
}
// The control's close (its window's slot 8, also the button's and the city
// screen's production button's: control_vtable, button_vtable and
// city_production_button_vtable hold it): its press let go unless it is of
// a radio group, then the window's close.
uint32_t civ3::ui::control_close(const civ3::Control control) {
	if (!control.group()) control.pressed() = 0;
	civ3::ui::window_close(control.form().window());
	return 0u;
}
