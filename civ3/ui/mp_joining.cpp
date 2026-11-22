// The popup that a join shows while it connects
// (civ3/include/civ3/ui/mp_joining.h).

#include "platform/timer.h"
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
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(atexit);
CIV3_RECOMPILED(mp_player_records_clear);
CIV3_RECOMPILED(mp_join_listed);
CIV3_RECOMPILED(mp_join_ip_number);
CIV3_RECOMPILED(mp_connect_poll);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + static_cast<uint32_t>(std::strlen(ptr(c, to))), text); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(rc::Cpu& c, MpJoining self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(rc::Cpu& c, MpJoining self) {
	call_virtual(c, self.addr, Window::close);
	call_virtual(c, self.addr, Window::end_modal);
}

// The popup opened and run to its end. Whether it connected.
void open_and_run(rc::Cpu& c, uint32_t depth, MpJoining self) {
	direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
	virtual_at(c, depth, self.addr, Window::run, {0, 0, 0});
}

// A join by address after its run: called off where the player cancelled
// it, and called off and tried again (on the global, as the originals call
// it, 0x0047b018 and 0x0047af62) where it neither connected nor was
// cancelled. Whether it connected.
template <class Again> uint8_t settle(rc::Cpu& c, uint32_t depth, MpJoining self, Again again) {
	if (!self.connected() && !self.cancelled()) {
		direct_at<net::cancel_connect>(c, depth);
		self.connected() = again();
		return self.connected();
	}
	if (self.cancelled()) direct_at<net::cancel_connect>(c, depth);
	return self.connected();
}

} // namespace

MpJoining mp_joining_construct(rc::Cpu& c, MpJoining self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<button_construct>(c, self.cancel_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                            entries::sprite_construct, entries::sprite_destruct);
	self.form().window().vtable() = globals::mp_joining_vtable;
	self.form().surface().vtable() = globals::mp_joining_surface_vtable;
	self.attempts() = 0;
	return self;
}

void mp_joining_destruct(rc::Cpu& c, MpJoining self) {
	self.form().window().vtable() = globals::mp_joining_vtable;
	self.form().surface().vtable() = globals::mp_joining_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                           entries::sprite_destruct);
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	call_method(c, civ3_form_destruct, self.addr);
}

void mp_joining_setup(rc::Cpu& c, MpJoining self) {
	// The surface the button's images are read into, where the original's
	// frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2d4;
	const uint32_t surface = c.esp - 0x2c4;
	constexpr int32_t width = 400, height = 200;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - height) / 2;
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - width) / 2;
	const UiRect rect = self.rect();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + width;
	rect.bottom() = top + height;
	method_at(c, depth, civ3_window_set_rect, self.addr, {rect.addr, 0, 0x1000020, globals::main_screen, 0, 0});
	method_at(c, depth, civ3_surface_construct, surface);
	const gaddr<char> boxes = direct_at<paths::scenario_resolve>(
	    c, depth, the_scenario(c), gaddr<const char>(globals::str_civilopedia_description_box), true);
	method_at(c, depth, civ3_pcx_read, surface, {boxes.addr, 0, 0, 0x100, 1});
	for (uint32_t k = 0; k < 3; ++k)
		method_at(c, depth, civ3_sprite_copy_surface, self.cancel_sprites()[k].addr, {surface, 1 + 0x67 * k, 1, 0x66, 0x11, 1, 1});
	method_at(c, depth, civ3_surface_release, surface);
	// The button "Cancel", of its first image's size, centred below the
	// text.
	const Sprite image = self.cancel_sprites()[0];
	const int32_t w = image.width(), h = image.height();
	const Button button = self.cancel_button();
	const uint32_t text = label(c, depth, labels::cancel);
	direct_at<button_create>(c, depth, button, gaddr<const char>(text), 0, (width - w) / 2, 0xbe - h, w, h,
	                         gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = self.cancel_sprites()[k].addr;
	const uint32_t font = call_at(c, depth, civ3_font_get, {0xe, 0, 0});
	method_at(c, depth, civ3_surface_set_font, button.control().form().surface().addr, {font, 0, 0, 0});
	virtual_at(c, depth, button.addr, Window::refresh);
	virtual_at(c, depth, button.addr, Window::close);
	virtual_at(c, depth, button.addr, Window::open, {0});
	self.seconds() = 0;
	self.started() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.connected() = 1;
	self.cancelled() = 0;
	method_at(c, depth, civ3_surface_destruct, surface);
}

uint8_t mp_joining_run_listed(rc::Cpu& c, MpJoining self, gaddr<const char> player, int32_t game) {
	call_method(c, civ3_mp_player_records_clear, globals::mp_session);
	self.connect() = static_cast<int32_t>(call(c, civ3_mp_join_listed, {player.addr, u32(game), 0}));
	direct<mp_joining_setup>(c, self);
	open_and_run(c, 0, self);
	return self.connected();
}

uint8_t mp_joining_run_address(rc::Cpu& c, MpJoining self, gaddr<const char> player, uint32_t ip) {
	call_method(c, civ3_mp_player_records_clear, globals::mp_session);
	self.connect() = static_cast<int32_t>(call(c, civ3_mp_join_ip_number, {player.addr, ip, 0, u32(self.attempts())}));
	++self.attempts();
	direct<mp_joining_setup>(c, self);
	open_and_run(c, 0, self);
	return settle(c, 0, self, [&] {
		return direct<mp_joining_run_address>(c, MpJoining(c, globals::mp_connecting), player, ip);
	});
}

void mp_joining_draw(rc::Cpu& c, MpJoining self) {
	// The first line is drawn from a copy in the frame, where the original
	// has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x168;
	const uint32_t line = c.esp - 0x104;
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? virtual_at(c, depth, jgl_surface, jgl_surface::bounds) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, surface, {rect, globals::popup_frame});
	rc::wr8(c.mem, line, 0);
	copy_str(c, line, label(c, depth, labels::connecting_to_game));
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {line, 0xa, 0xa, 0x17c});
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const uint32_t temp = globals::temp_str;
	crt::write_decimal(c, temp, MpJoining::timeout - self.seconds());
	append(c, temp, globals::str_space);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(method_at(c, depth, civ3_surface_baseline_height, surface)) * 2 + 0xe;
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {temp, 0xa, u32(y), 0x17c});
}

int32_t mp_joining_on_key(rc::Cpu& c, MpJoining self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b) {
		self.connected() = 0;
		self.cancelled() = 1;
		end(c, self);
	}
	return 1;
}

void mp_joining_on_button(rc::Cpu& c, MpJoining self, int32_t id) {
	if (id == 0) {
		self.connected() = 0;
		self.cancelled() = 1;
	}
	end(c, self);
}

int32_t mp_joining_poll(rc::Cpu& c, MpJoining self) {
	if (seconds_since(c, self) != self.seconds()) {
		self.seconds() = seconds_since(c, self);
		call_virtual(c, self.addr, Window::refresh);
	}
	// The time up or the connect failed ends it unconnected, a connect
	// that succeeded connected; one that goes on is asked after.
	const bool timed_out = self.seconds() == MpJoining::timeout;
	if (timed_out || self.connect() <= 0) {
		if (timed_out || self.connect() < 0) self.connected() = 0;
		end(c, self);
	}
	if (self.connect() > 0) self.connect() = static_cast<int32_t>(call(c, civ3_mp_connect_poll));
	return 1;
}

uint32_t mp_joining_delete(rc::Cpu& c, MpJoining self, int32_t flags) {
	direct<mp_joining_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_joining_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_joining_delete>(c, MpJoining(c, surface - Form::surface_at), flags);
}

int32_t mp_joining_static_initialize(rc::Cpu& c) {
	direct<mp_joining_construct>(c, MpJoining(c, globals::mp_connecting));
	return static_cast<int32_t>(call(c, civ3_atexit, {entries::mp_joining_static_destroy}));
}

void mp_joining_static_destroy(rc::Cpu& c) { direct<mp_joining_destruct>(c, MpJoining(c, globals::mp_connecting)); }

} // namespace civ3::ui

CIV3_ADAPTER(mp_joining_construct, civ3::ui::mp_joining_construct);
CIV3_ADAPTER(mp_joining_destruct, civ3::ui::mp_joining_destruct);
CIV3_ADAPTER(mp_joining_setup, civ3::ui::mp_joining_setup);
CIV3_ADAPTER(mp_joining_run_listed, civ3::ui::mp_joining_run_listed);
CIV3_ADAPTER(mp_joining_run_address, civ3::ui::mp_joining_run_address);
CIV3_ADAPTER(mp_joining_draw, civ3::ui::mp_joining_draw);
CIV3_ADAPTER(mp_joining_on_key, civ3::ui::mp_joining_on_key);
CIV3_ADAPTER(mp_joining_on_button, civ3::ui::mp_joining_on_button);
CIV3_ADAPTER(mp_joining_poll, civ3::ui::mp_joining_poll);
CIV3_ADAPTER(mp_joining_delete, civ3::ui::mp_joining_delete);
CIV3_ADAPTER(mp_joining_delete_from_surface, civ3::ui::mp_joining_delete_from_surface);
CIV3_ADAPTER(mp_joining_static_initialize, civ3::ui::mp_joining_static_initialize);
CIV3_ADAPTER(mp_joining_static_destroy, civ3::ui::mp_joining_static_destroy);
