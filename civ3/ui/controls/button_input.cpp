#include "civ3/guest/global.h"
#include "civ3/engine/state.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "civ3/ui/window_defaults.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/ui/state.h"
#include "civ3/text.h"
#include <cstring>

namespace {

using civ3::Button;
using civ3::Control;
using civ3::Form;
using civ3::Window;
using civ3::engine::window_system;
namespace eng = civ3::engine;
namespace ui = civ3::ui;

CIV3_GLOBAL_INIT(control_defaults, control_defaults, uint32_t[2], {2, 2});
CIV3_GLOBAL(control_static_word, control_static_word, uint32_t);

namespace crt = civ3::crt;

civ3::Window* pointer_window() {
	const auto& state = window_system();
	civ3::Window* first = state.hovered_window;
	return first ? first : state.secondary_hovered_window;
}

Window* parent_of(Control* self) { return self->parent; }

// Original does not null-check parent.
void tell_hook(Control* self, uint32_t kind) {
	civ3::SoundProxy* hook = parent_of(self)->event_hooks[static_cast<int32_t>(kind)];
	if (hook) hook->play();
}
constexpr uint32_t hook_hover = 14, hook_repeat = 24, hook_release = 25, hook_press = 26, hook_click = 27;

void refresh(Control* self) { self->refresh(); }

void own_area(Control* self, civ3::UiRect* rect) {
	eng::WindowSurface* surface = static_cast<eng::WindowSurface*>(self->jgl_surface);
	if (surface) surface->get_bounds(rect);
	const int32_t left = rect->left, top = rect->top;
	rect->left = 0;
	rect->top = 0;
	rect->right = rect->right - left;
	rect->bottom = rect->bottom - top;
}

bool contains(int32_t x, int32_t y, civ3::UiRect* rect) {
	return ui::rect_contains(x, y, rect);
}

void leave(Control* self) {
	eng::timer_stop(&self->hover_timer);
	if (self->tooltip) eng::tooltip_hide();
	self->hovered = 0;
	if (Window* parent = parent_of(self)) parent->button_hovered(self->id, 0u);
	refresh(self);
}

void release_input(Control* self) {
	auto& state = window_system();
	if (state.input_holder == self) {
		state.input_holder = nullptr;
		self->released();
	}
	if (state.secondary_input_holder == self) state.secondary_input_holder = nullptr;
}

void start_repeat(Control* self, uint32_t event, int32_t delay, bool window) {
	const civ3::TimerMethod timer = &ui::button_timer;
	if (window)
		eng::timer_set_window(&self->repeat_timer, timer, event, self, static_cast<uint32_t>(delay), 5u);
	else
		eng::timer_set_method(&self->repeat_timer, timer, event, self, static_cast<uint32_t>(delay), 5u);
}

} // namespace

civ3::Control* civ3::ui::control_construct(civ3::Control* self) {
	eng::form_construct(self);
	eng::timer_construct(&self->hover_timer);
	eng::timer_construct(&self->repeat_timer);
	new (self) civ3::Control;
	self->unknown_5ec = control_defaults()[0];
	self->unknown_5f0 = control_defaults()[1];
	self->unknown_574 = 0;
	self->hovered = 0;
	self->repeat_delay = -1;
	self->repeat_interval = -1;
	self->id = 0;
	self->pressed = 0;
	self->text = nullptr;
	self->tooltip = nullptr;
	self->group = 0;
	self->quiet = 0;
	self->click_callback = nullptr;
	self->press_callback = nullptr;
	self->setting_60c = civ3::the_control_setting_defaults().setting_60c;
	self->setting_5fc = civ3::the_control_settings().setting_5fc;
	self->setting_600 = civ3::the_control_settings().setting_600;
	self->setting_604 = civ3::the_control_settings().setting_604;
	self->setting_608 = civ3::the_control_settings().setting_608;
	self->setting_610 = civ3::the_control_setting_defaults().setting_610;
	self->pressed_at = 0;
	self->min_press = civ3::the_control_settings().min_press;
	return self;
}
void civ3::Control::reset() {
	civ3::Control* self = this;
	eng::form_reset(self);
	self->unknown_5ec = control_defaults()[0];
	self->unknown_5f0 = control_defaults()[1];
	self->unknown_574 = 0;
	self->hovered = 0;
	self->pressed = 0;
	self->id = 0;
	self->repeat_delay = -1;
	self->repeat_interval = -1;
	self->quiet = 0;
	self->click_callback = nullptr;
	self->press_callback = nullptr;
	self->setting_60c = civ3::the_control_setting_defaults().setting_60c;
	self->setting_5fc = civ3::the_control_settings().setting_5fc;
	self->setting_600 = civ3::the_control_settings().setting_600;
	self->setting_604 = civ3::the_control_settings().setting_604;
	self->setting_608 = civ3::the_control_settings().setting_608;
	self->setting_610 = civ3::the_control_setting_defaults().setting_610;
	self->pressed_at = 0;
	self->min_press = civ3::the_control_settings().min_press;
	if (self->text) {
		crt::free(static_cast<void*>(self->text));
		self->text = nullptr;
	}
	if (self->tooltip) {
		crt::free(static_cast<void*>(self->tooltip));
		self->tooltip = nullptr;
	}
	self->group = 0;
}
uint32_t civ3::Button::base_destruct() {
	civ3::Control* self = this;
	new (self) civ3::Control;
	self->Control::reset();
	eng::timer_destruct(&self->repeat_timer);
	eng::timer_destruct(&self->hover_timer);
	return eng::form_destruct(self);
}
void civ3::Control::delete_instance(uint32_t flags) {
	Control* self = this;
	static_cast<civ3::Button*>(self)->base_destruct();
	if (flags & 1) crt::operator_delete(self);
}
void civ3::Control::delete_owned(uint32_t flags) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<Control*>(Form::from_surface(surface))->Control::delete_instance(flags);
}

uint32_t civ3::Control::set_text_style0(uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	Control* self = this;
	if (!parent_of(self)) return 0;
	Surface* surface = self;
	eng::surface_set_palette(surface, engine::window_palette());
	eng::surface_set_style0(surface, colour, shadow, dx, dy);
	return 0u;
}
uint32_t civ3::Control::set_text_style1(uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	Control* self = this;
	if (!parent_of(self)) return 0;
	Surface* surface = self;
	eng::surface_set_palette(surface, engine::window_palette());
	eng::surface_set_style_braces(surface, colour, shadow, dx, dy);
	return 0u;
}
uint32_t civ3::Control::set_text_style2(uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	Control* self = this;
	if (!parent_of(self)) return 0;
	Surface* surface = self;
	eng::surface_set_palette(surface, engine::window_palette());
	eng::surface_set_style_brackets(surface, colour, shadow, dx, dy);
	return 0u;
}
int32_t civ3::ui::button_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	button_text_colors()[0] = color;
	button_shadow_colors()[0] = shadow;
	button_shadow_dx()[0] = dx;
	button_shadow_dy()[0] = dy;
	return dy;
}
uint32_t civ3::ui::button_set_default_fonts(DrawingFont* main, DrawingFont* hover, DrawingFont* pressed) {
	if (!main) return 3;
	if (main->jgl_font) button_fonts()[0] = main;
	button_fonts()[1] = hover;
	button_fonts()[2] = pressed;
	return 0;
}
uint32_t civ3::Button::set_text(const char* text) {
	Control* self = this;
	if (self->text) {
		crt::free(static_cast<void*>(self->text));
		self->text = nullptr;
	}
	if (!text) return 0;
	const char* const source = text;
	const uint32_t size = static_cast<uint32_t>(std::strlen(source)) + 1;
	self->text = static_cast<int8_t*>(crt::malloc(size));
	if (!self->text) return 4;
	std::memmove((reinterpret_cast<char*>(self->text)), source, size);
	return 0;
}

// Static initializer for an otherwise-unread global.
void civ3::ui::control_static_init() {
	control_static_word() = 0;
	return;
}

void civ3::Button::mouse_move(uint32_t a0, uint32_t a1) {
	Button* self = this;
	int32_t x = static_cast<int32_t>(a0);
	int32_t y = static_cast<int32_t>(a1);
	Control* control = self;
	if (pointer_window() == self) { control->Control::mouse_move(x, y); return; }
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	own_area(control, rect);
	const bool inside = contains(x, y, rect);
	if (!inside) {
		if (control->hovered != 1) return;
		eng::window_set_cursor(control, 0x7f00u);
		leave(control);
		return;
	}
	if (control->hovered) return;
	if (const auto hook = engine::window_system().button_hover) hook();
	control->hovered = 1;
	tell_hook(control, hook_hover);
	const char* const sound = reinterpret_cast<const char*>(self->sound);
	if (eng::feedback_on()) eng::feedback_play(sound);
	if (Window* parent = parent_of(control)) parent->button_hovered(control->id, 1u);
	if (control->tooltip) {
		const int32_t delay = self->unknown_630;
		if (delay) {
			eng::timer_configure_method(&control->hover_timer, &ui::button_timer, 0u, self, static_cast<uint32_t>(delay), 5u);
			eng::timer_start_window(&control->hover_timer);
			::refresh(control);
			return;
		}
		static_cast<civ3::Button*>(control)->timer_event(0u);
	}
	::refresh(control);
}
void civ3::Button::input_leave(int32_t x, int32_t y) {
	Control* self = static_cast<civ3::Control*>(this);
	if (pointer_window() == self && window_system().left_pressed == 1) {
		self->mouse_move(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
		return;
	}
	if (self->hovered == 1) leave(self);
}
void civ3::Control::press(uint32_t, uint32_t) {
	civ3::Control* self = this;
	auto& input = window_system();
	if (!input.input_holder) {
		input.input_holder = self;
		input.secondary_input_holder = nullptr;
	}
	eng::tooltip_hide();
	if (!self->pressed) {
		self->pressed = 1;
		tell_hook(self, hook_press);
		parent_of(self)->button_pressed(self->id);
		::refresh(self);
		if (self->repeat_delay == -1) return;
		start_repeat(self, 1, self->repeat_delay, true);
		return;
	}
	self->pressed_at = platform::timer::milliseconds();
	civ3::engine::window_handling() = parent_of(self);
	if (!self->quiet) {
		tell_hook(self, hook_repeat);
		const uint32_t again = parent_of(self)->button_repeated(self->id);
		if (again && self->repeat_delay != -1) start_repeat(self, 1, self->repeat_delay, true);
	}
	if (const auto press = self->press_callback; press) press(self->id);
	return;
}
void civ3::Control::button_up(uint32_t, uint32_t) {
	civ3::Control* self = this;
	release_input(self);
	if (!parent_of(self)) return;
	eng::timer_stop(&self->repeat_timer);
	const uint32_t held = platform::timer::milliseconds() - self->pressed_at;
	if (held < self->min_press) platform::timer::sleep(self->min_press - held);
	if (self->pressed != 1) return;
	self->pressed = 0;
	tell_hook(self, hook_release);
	parent_of(self)->button_released(self->id);
	::refresh(self);
	return;
}
uint32_t civ3::ui::control_ignore(uint32_t, uint32_t, uint32_t) {
		return 0;
}
void civ3::Control::input_leave(int32_t x, int32_t y) {
	Control* self = this;
	if (pointer_window() == self && window_system().left_pressed == 1) {
		self->mouse_move(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
		return;
	}
}
void civ3::Control::mouse_move(uint32_t a0, uint32_t a1) {
	Control* self = this;
	int32_t x = static_cast<int32_t>(a0);
	int32_t y = static_cast<int32_t>(a1);
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	own_area(self, rect);
	if (pointer_window() != self || !window_system().left_pressed) return;
	const bool inside = contains(x, y, rect);
	if (!inside && self->pressed == 1) {
		eng::timer_stop(&self->repeat_timer);
		self->pressed = 0;
		tell_hook(self, hook_release);
		parent_of(self)->button_released(self->id);
		::refresh(self);
		return;
	}
	if (!inside) return;
	if (self->pressed) {
		if (eng::engine_primary_mouse_down())
			{ self->left_button_down(x, y); return; }
		return;
	}
	if (self->repeat_delay != -1) start_repeat(self, 1, self->repeat_delay, false);
	self->pressed = 1;
	tell_hook(self, hook_press);
	parent_of(self)->button_pressed(self->id);
	::refresh(self);
}
void civ3::Control::right_up(uint32_t, uint32_t) {
	Control* self = this;
	if (self->tooltip) static_cast<civ3::Button*>(self)->timer_event(0u);
}
void civ3::Control::click(uint32_t, uint32_t) {
	civ3::Control* self = this;
	release_input(self);
	civ3::engine::window_handling() = parent_of(self);
	if (!self->quiet) {
		const int32_t id = self->id;
		const auto hook = id == -1 ? engine::window_system().ok_click
		                         : id == -2 ? engine::window_system().cancel_click : nullptr;
		if (hook) hook();
		tell_hook(self, hook_click);
		// Original checks the button's radio group here, but nothing ever assigns one.
		parent_of(self)->invoke_button(self->id);
	}
	if (const auto click = self->click_callback; click) click(self->id);
	if (self->pressed == 1) {
		self->pressed = 0;
		::refresh(self);
	}
	return;
}
void civ3::Control::set_focus(uint32_t) {
	Control* self = this;
	self->refresh();
}
uint32_t civ3::ui::button_timer(Word event, Word receiver) {
	if (Control* self = receiver.pointer<Control>()) return static_cast<civ3::Button*>(self)->timer_event(event.integer());
	return 0u;
}
uint32_t civ3::Button::timer_event(uint32_t event) {
	Control* self = this;
	int32_t y_storage = static_cast<int32_t>(event);
	if (event == 0) {
		eng::timer_stop(&self->hover_timer);
		if (!eng::window_shown(self)) return 0u;
		if (!self->tooltip) return 0u;
		int32_t x_storage{};
		int32_t& x = x_storage, &y = y_storage;
		UiRect rect_storage{};
		UiRect* rect = &rect_storage;
		Window* window = self;
		rect->left = window->area_left;
		rect->top = window->area_top;
		rect->right = window->area_right;
		rect->bottom = window->area_bottom;
		x = 0;
		y = 0;
		eng::window_to_screen(window, &x, &y);
		const int32_t dx = x - rect->left;
		const int32_t dy = y - rect->top;
		rect->left += dx;
		rect->top += dy;
		rect->right += dx;
		rect->bottom += dy;
		eng::window_show_tip(window, reinterpret_cast<char*>(self->tooltip), rect);
		return 0u;
	}
	if (event == 1) {
		start_repeat(self, 2, self->repeat_interval > 0 ? self->repeat_interval : self->repeat_delay, false);
		return 0u;
	}
	return self->left_button_down(0, 0);
}
void civ3::Control::set_state(const int32_t value) {
	civ3::Control* self = this;
	if (value == self->unknown_578) return;
	self->unknown_578 = value;
	::refresh(self);
	if (Window* parent = parent_of(self)) parent->button_state(self->id, value);
	return;
}

namespace {

enum FramePiece : uint32_t { left, right, top, bottom, top_left, top_right, bottom_left, bottom_right, centre };

struct Draw {
	Button* button;
	civ3::Surface* surface;
	civ3::UiRect* rect;

	int32_t width() {
		civ3::JglSurface* drawing = civ3::drawing_surface(surface);
		return drawing ? static_cast<int32_t>(drawing->get_width()) : 0;
	}
	int32_t height() {
		civ3::JglSurface* drawing = civ3::drawing_surface(surface);
		return drawing ? static_cast<int32_t>(drawing->get_height()) : 0;
	}
	civ3::Sprite* sprite(FramePiece piece, uint32_t state) { return button->piece_sprites[piece][static_cast<int32_t>(state)]; }
	static int32_t w_of(civ3::Sprite* sprite) { return sprite->width; }
	static int32_t h_of(civ3::Sprite* sprite) { return sprite->height; }
	void draw(civ3::Sprite* sprite, int32_t x, int32_t y) {
		eng::sprite_draw(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
	}
	void tile(civ3::Sprite* sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		eng::surface_tile_sprite(surface, sprite, 0u, 0u, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	}
	void frame(uint32_t light, uint32_t dark) {
		eng::surface_draw_frame_rect(surface, static_cast<civ3::Clip*>(rect), light, dark);
	}
	void inset() {
		rect->left += 1;
		rect->top += 1;
		rect->right -= 1;
		rect->bottom -= 1;
	}
};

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
		// Original uses the right edge's width for the centre's x.
		d.tile(s(centre), Draw::w_of(s(right)), Draw::h_of(s(top)),
		       w - Draw::w_of(s(left)) - Draw::w_of(s(right)),
		       h - Draw::h_of(s(bottom)) - Draw::h_of(s(top)));
	}
}

} // namespace

void civ3::Button::paint() {
	Button* button = this;
	Control* self = button;
	Window* parent = parent_of(self);
	engine::window_handling() = parent;
	if (!parent) return;
	if (JglObject* graphics = the_jgl()) graphics->set_sprite_scale(1u, 1u, 1u);

	UiRect d_storage{};
	Draw d{button, self, &d_storage};
	eng::surface_set_palette(d.surface, engine::window_palette());
	eng::WindowSurface* drawing = static_cast<eng::WindowSurface*>(d.surface->jgl_surface);
	if (drawing) drawing->get_bounds(d.rect);
	const uint32_t clear = drawing ? static_cast<eng::WindowSurface*>(d.surface->jgl_surface)->get_clear_colour() : 0xff;
	eng::form_clear(self, clear);
	int32_t st = button->unknown_634;
	if (st < 0 || st >= 3) {
		if (self->pressed || self->unknown_578) st = 2;
		else st = self->hovered != 0 ? 1 : 0;
	}
	const uint32_t s = static_cast<uint32_t>(st);
	if (Sprite* picture = button->images[static_cast<int32_t>(s)]) {
		Sprite* alpha(button->alpha);
		Surface* canvas(button->unknown_664);
		if (alpha && canvas) {
			// Blend picture over parent background using the alpha sprite.
			Surface local_storage{};
			Surface* local = &local_storage;
			eng::surface_construct(local);
			const int32_t h0 = d.height(), w0 = d.width();
			eng::surface_init(local, static_cast<uint32_t>(w0), static_cast<uint32_t>(h0), 0x10u, 1u, 0u, 0u);
			const int32_t h1 = d.height(), w1 = d.width(), h2 = d.height(), w2 = d.width();
			Window* window = self;
			eng::surface_copy_scaled(canvas, local, static_cast<uint32_t>(window->area_left), static_cast<uint32_t>(window->area_top), static_cast<uint32_t>(w2), static_cast<uint32_t>(h2), 0u, 0u, static_cast<uint32_t>(w1), static_cast<uint32_t>(h1));
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(picture);
			const int32_t w = d.width();
			eng::sprite_draw_for_hud(picture, alpha, local, d.surface, static_cast<uint32_t>((w - Draw::w_of(picture)) / 2), static_cast<uint32_t>((h - ph) / 2), nullptr);
			eng::surface_destruct(local);
		} else {
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(picture);
			const int32_t w = d.width();
			d.draw(picture, (w - Draw::w_of(picture)) / 2, (h - ph) / 2);
		}
	} else if (SurfaceFrame* color = button->state_fills[static_cast<int32_t>(s)]) {
		eng::surface_draw_sprite_frame(d.surface, static_cast<Clip*>(d.rect), color);
	} else if (d.sprite(top_left, s)) {
		draw_pieces(d, s);
	} else {
		int32_t drawn = 0;
		const uint32_t outline = static_cast<uint32_t>(self->setting_60c);
		if (outline != 0xffffffff) {
			d.frame(outline, outline);
			d.inset();
			const uint32_t flags = parent->flags;
			if (!(flags & 0x1000) && eng::window_is_focused(self)) {
				d.frame(static_cast<uint32_t>(self->setting_60c), static_cast<uint32_t>(self->setting_60c));
				d.inset();
				drawn = 1;
			}
		}
		const bool pressed = self->pressed != 0;
		for (; drawn < self->setting_608; ++drawn) {
			const uint32_t light = static_cast<uint32_t>(self->setting_600), dark = static_cast<uint32_t>(self->setting_604);
			d.frame(pressed ? dark : light, pressed ? light : dark);
			d.inset();
		}
		if (pressed) {
			const int32_t k = self->setting_608;
			d.rect->left += k;
			d.rect->top += k;
			d.rect->right += k;
			d.rect->bottom += k;
		}
	}
	const char* const text = reinterpret_cast<const char*>(self->text);
	if (!text || !text[0]) return;
	if (const int32_t style = button->unknown_63c[static_cast<int32_t>(s)]; style >= 0)
		self->set_text_style0(static_cast<uint32_t>(style), 0xffffffffu, 1, 1);
	Window* text_parent = parent_of(self);
	if (!text_parent) return;
	if (text_parent->draw_button_text(self, reinterpret_cast<const char*>(self->text), self->id))
		return;
	if (s == 2) {
		const int32_t dx = static_cast<int32_t>(self->unknown_5ec), dy = static_cast<int32_t>(self->unknown_5f0);
		d.rect->left += dx;
		d.rect->top += dy;
		d.rect->right += dx;
		d.rect->bottom += dy;
	}
	const int32_t height = static_cast<int32_t>(eng::surface_wrap(d.surface, reinterpret_cast<const char*>(self->text), d.rect->right - d.rect->left - 6, static_cast<const char**>(nullptr), static_cast<uint32_t*>(nullptr)));
	const int32_t line = static_cast<int32_t>(eng::surface_line_height(d.surface));
	const int32_t base = static_cast<int32_t>(eng::surface_baseline_height(d.surface));
	const int32_t top = d.rect->top;
	const int32_t y = (d.rect->bottom - top - (height - line + base)) / 2 + top;
	if (y >= 0) {
		bool fits = d.surface->lines >= 2;
		if (!fits) {
			const int32_t room = d.rect->right - d.rect->left - 6;
			const int32_t width = static_cast<int32_t>(
				eng::surface_text_width(d.surface, reinterpret_cast<const char*>(self->text)));
			fits = width <= room;
		}
		if (fits) {
			const int32_t left = d.rect->left;
			{ eng::surface_draw_text_fit(d.surface, reinterpret_cast<const char*>(self->text), left + 3, y, d.rect->right - left - 6); return; }
		}
	}
	// Truncate text with "..." when it does not fit.
	d.rect->left += 3;
	d.rect->right -= 3;
	const char* const ellipsis = source_literals::str_ellipsis.ptr();
	const int32_t dots = static_cast<int32_t>(eng::surface_text_width(d.surface, ellipsis));
	d.rect->right = d.rect->right - dots;
	Clip* clip = static_cast<Clip*>(d.rect);
	eng::surface_set_clip(d.surface, clip);
	if (const char* const line_text = reinterpret_cast<const char*>(self->text); line_text)
		eng::surface_draw_text_left_in_rect(d.surface, line_text, clip, static_cast<int32_t>(std::strlen(line_text)));
	if (JglSurface* surface = drawing_surface(d.surface)) surface->reset_clip();
	const int32_t span = d.rect->right - d.rect->left;
	d.rect->right = d.rect->right + span;
	d.rect->left = d.rect->left + span;
	eng::surface_draw_text_left_in_rect(d.surface, ellipsis, clip, 3);
}

uint32_t civ3::Control::close() {
	civ3::Control* control = this;
	if (!control->group) control->pressed = 0;
	civ3::ui::window_close(control);
	return 0u;
}
