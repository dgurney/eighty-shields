#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/window.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/text.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
#include "platform/timer.h"
#include "civ3/net/layer.h"
#include "civ3/ui/mp_joining.h"

#include <cstring>

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/net/mp_connect.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/net/setup_resets.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

template <size_t N> void append(FixedString<N>& to, const char* text) { to.append(cstr::view(text)); }

int32_t seconds_since(MpJoining* self) {
	return static_cast<int32_t>((platform::timer::milliseconds() - self->started) / 1000);
}

void end(MpJoining* self) {
	static_cast<::civ3::Window*>(self)->close();
	static_cast<::civ3::Window*>(self)->end_modal();
}

void open_and_run(MpJoining* self) {
	window_open(static_cast<Window*>(self), 0u);
	static_cast<::civ3::Window*>(self)->run(0, 0, 0);
}

// Retry on timeout (via the global, 0x0047b018 / 0x0047af62); cancel otherwise.
template <class Again> uint8_t settle(MpJoining* self, Again again) {
	if (!self->connected && !self->cancelled) {
		net::cancel_connect();
		self->connected = again();
		return self->connected;
	}
	if (self->cancelled) net::cancel_connect();
	return self->connected;
}

} // namespace

MpJoining* mp_joining_construct(MpJoining* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	button_construct(&self->cancel_button);
	crt::eh_vector_constructor_iterator(&self->cancel_sprites[0], Sprite::size, 3, &::civ3::engine::sprite_construct, &::civ3::engine::sprite_destruct);
	new (self) civ3::MpJoining;
	self->attempts = 0;
	return self;
}

} // namespace civ3::ui

void civ3::MpJoining::destruct() {
	MpJoining* self = this;
	new (self) civ3::MpJoining;
	crt::eh_vector_destructor_iterator(&self->cancel_sprites[0], Sprite::size, 3, &::civ3::engine::sprite_destruct);
	ui::button_destruct(&self->cancel_button);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::MpJoining::setup() {
	MpJoining* self = this;
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	constexpr int32_t width = 400, height = 200;
	const int32_t top = (civ3::the_scenario().screen_height - height) / 2;
	const int32_t left = (civ3::the_scenario().screen_width - width) / 2;
	UiRect* rect = &self->rect;
	rect->left = left;
	rect->top = top;
	rect->right = left + width;
	rect->bottom = top + height;
	civ3::engine::window_set_rect(self, rect, nullptr, 0x1000020, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	civ3::engine::surface_construct(surface);
	char* const boxes = civ3::the_scenario().resolve(::civ3::source_literals::str_civilopedia_description_box.ptr(), true);
	civ3::engine::pcx_read(surface, boxes, nullptr, 0, 0x100, 1);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::engine::sprite_copy_surface(&self->cancel_sprites[k], surface, static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1);
	civ3::engine::surface_release(surface);
	Sprite* image = &self->cancel_sprites[0];
	const int32_t w = image->width, h = image->height;
	Button* button = &self->cancel_button;
	char* const text = civ3::labels::get(labels::cancel);
	button->create_button(static_cast<const char*>(text), 0, (width - w) / 2, 0xbe - h, w, h, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) button->images[k] = &self->cancel_sprites[k];
	DrawingFont* font = civ3::ui::font_get(0xe, 0);
	civ3::engine::surface_set_font(button, font, nullptr, nullptr, nullptr);
	static_cast<::civ3::Window*>(button)->refresh();
	static_cast<::civ3::Window*>(button)->close();
	static_cast<::civ3::Window*>(button)->open(0);
	self->seconds = 0;
	self->started = platform::timer::milliseconds();
	self->connected = 1;
	self->cancelled = 0;
	civ3::engine::surface_destruct(surface);
}

uint8_t civ3::MpJoining::run_listed(const char* player, int32_t game) {
	MpJoining* self = this;
	the_mp_session().clear_player_records();
	self->connect = static_cast<int32_t>(civ3::net::join_found_host(player, game, uint8_t{0}));
	self->setup();
	ui::open_and_run(self);
	return self->connected;
}

uint8_t civ3::MpJoining::run_address(const char* player, uint32_t ip) {
	MpJoining* self = this;
	the_mp_session().clear_player_records();
	self->connect = static_cast<int32_t>(civ3::net::connect_ip(player, ip, uint8_t{0}, self->attempts));
	++self->attempts;
	self->setup();
	ui::open_and_run(self);
	return ui::settle(self, [&] {
		return ::civ3::the_mp_joining().run_address(player, ip);
	});
}

// The popup drawn (slot 0x58): its frame, its text and the seconds left.
void civ3::MpJoining::paint() {
	MpJoining* self = this;
	civ3::FixedString<0x104> line{};
	Surface* surface = self;
	engine::WindowSurface* jgl_surface = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	Clip* rect = jgl_surface ? jgl_surface->bounds_rect() : nullptr;
	civ3::engine::surface_draw_sprite_frame(surface, rect, &the_popup_frame());
	line[0] = 0;
	line.assign(cstr::view((civ3::labels::get(labels::connecting_to_game))));
	civ3::engine::surface_draw_wrapped_at(surface, line.ptr(), 0xa, 0xa, 0x17c);
	// May be negative until the next poll expires the timeout.
	char* const temp = civ3::temp_str().ptr();
	crt::write_decimal(static_cast<char*>(temp), MpJoining::timeout - self->seconds);
	ui::append(civ3::temp_str(), ::civ3::source_literals::str_space.ptr());
	ui::append(civ3::temp_str(), civ3::labels::get(labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::engine::surface_baseline_height(surface)) * 2 + 0xe;
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0xa, y, 0x17c);
}

int32_t civ3::MpJoining::on_key(int32_t unused, int32_t key) {
	MpJoining* self = this;
	(void)unused;
	if (key == 0x1b) {
		self->connected = 0;
		self->cancelled = 1;
		ui::end(self);
	}
	return 1;
}

void civ3::MpJoining::on_button(int32_t id) {
	MpJoining* self = this;
	if (id == 0) {
		self->connected = 0;
		self->cancelled = 1;
	}
	ui::end(self);
}

int32_t civ3::MpJoining::poll() {
	MpJoining* self = this;
	if (ui::seconds_since(self) != self->seconds) {
		self->seconds = ui::seconds_since(self);
		static_cast<::civ3::Window*>(self)->refresh();
	}
	const bool timed_out = self->seconds == MpJoining::timeout;
	if (timed_out || self->connect <= 0) {
		if (timed_out || self->connect < 0) self->connected = 0;
		ui::end(self);
	}
	if (self->connect > 0) self->connect = static_cast<int32_t>(civ3::net::join_complete());
	return 1;
}

// The deleting destructor (its vtable's slot 0): the destructor, and the
// memory freed where `flags` has 1. The same from its surface's vtable
// (0x00666b3c, slot 0xc), the object 0x274 before the surface.
void civ3::MpJoining::delete_instance(uint32_t flags) {
	destruct();
	if (flags & 1) crt::operator_delete(this);
}

void civ3::MpJoining::delete_owned(uint32_t flags) {
	static_cast<MpJoining*>(Form::from_surface(static_cast<Surface*>(this)))->MpJoining::delete_instance(flags);
}

namespace civ3::ui {

int32_t mp_joining_static_initialize() {
	mp_joining_construct(&::civ3::the_mp_joining());
	return platform::lifetime::on_exit(&civ3::ui::mp_joining_static_destroy);
}

void mp_joining_static_destroy() { ::civ3::the_mp_joining().destruct(); }

} // namespace civ3::ui

