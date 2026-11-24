// The popup shown while the lobby connects to GameSpy
// (civ3/include/civ3/ui/gamespy_connecting.h).

#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/ui/gamespy_connecting.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(gamespy_peer_think);
CIV3_HAND_WRITTEN(gamespy_peer_is_connected);
CIV3_HAND_WRITTEN(gamespy_peer_connect);
CIV3_HAND_WRITTEN(operator_delete);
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

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + static_cast<uint32_t>(std::strlen(ptr(c, to))), text); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(rc::Cpu& c, GamespyConnecting self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(rc::Cpu& c, GamespyConnecting self) {
	call_virtual(c, self.addr, Window::close_slot);
	call_virtual(c, self.addr, Window::end_modal_slot);
}

} // namespace

GamespyConnecting gamespy_connecting_construct(rc::Cpu& c, GamespyConnecting self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<button_construct>(c, self.cancel_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                            entries::sprite_construct, entries::sprite_destruct);
	self.form().window().vtable() = globals::gamespy_connecting_vtable;
	self.form().surface().vtable() = globals::gamespy_connecting_surface_vtable;
	return self;
}

void gamespy_connecting_destruct(rc::Cpu& c, GamespyConnecting self) {
	self.form().window().vtable() = globals::gamespy_connecting_vtable;
	self.form().surface().vtable() = globals::gamespy_connecting_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                           entries::sprite_destruct);
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	call_method(c, civ3_form_destruct, self.addr);
}

void gamespy_connecting_setup(rc::Cpu& c, GamespyConnecting self) {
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
	virtual_at(c, depth, button.addr, Window::refresh_slot);
	virtual_at(c, depth, button.addr, Window::close_slot);
	virtual_at(c, depth, button.addr, Window::open_slot, {0});
	self.seconds() = 0;
	self.started() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.connected() = 1;
	self.answered() = 0;
	method_at(c, depth, civ3_surface_destruct, surface);
}

uint8_t gamespy_connecting_run(rc::Cpu& c, GamespyConnecting self, gaddr<const char> nick) {
	direct<gamespy_connecting_setup>(c, self);
	// peerConnect(peer, nick, profile ID, nick error callback, connect
	// callback, param, blocking), without blocking. The dropped SDK's
	// peerConnect never calls the nick error callback (civ3/libs/gamespy.cpp),
	// so it is passed none where the original passes its own (0x0053a580).
	call(c, civ3_gamespy_peer_connect,
	     {rc::rd32(c.mem, globals::gamespy_peer), nick.addr, 0, 0, entries::gamespy_connecting_answer, 0, 0});
	if (!self.answered()) {
		direct<window_open>(c, Window(c, self.addr), 0u);
		call_virtual(c, self.addr, Window::run_slot, {0, 0, 0});
	}
	return self.connected();
}

void gamespy_connecting_answer(rc::Cpu& c, uint32_t peer, int32_t success, uint32_t param) {
	(void)peer;
	(void)param;
	const GamespyConnecting self(c, globals::gamespy_connecting);
	self.success() = success;
	if (!success) platform::process::debug_output(c, globals::str_gamespy_connect_failed);
	// Where the peer is connected, the original copies its nick
	// (peerGetNick) to the player's; the dropped SDK's peer never is
	// (civ3/libs/gamespy.cpp), and peerGetNick is left out with the SDK
	// (tools/tester/data/areas.toml).
	if (const uint32_t connecting = rc::rd32(c.mem, globals::gamespy_peer))
		call(c, civ3_gamespy_peer_is_connected, {connecting});
	self.answered() = 1;
	self.connected() = self.success() == 1;
	end(c, self);
}

void gamespy_connecting_draw(rc::Cpu& c, GamespyConnecting self) {
	// The first line is drawn from a copy in the frame, where the original
	// has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x168;
	const uint32_t line = c.esp - 0x104;
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? virtual_at(c, depth, jgl_surface, jgl_surface::bounds) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, surface, {rect, globals::popup_frame});
	rc::wr8(c.mem, line, 0);
	copy_str(c, line, label(c, depth, labels::connecting_to_gamespy));
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {line, 0xa, 0xa, 0x17c});
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const uint32_t temp = globals::temp_str;
	crt::write_decimal(c, temp, GamespyConnecting::timeout - self.seconds());
	append(c, temp, globals::str_space);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(method_at(c, depth, civ3_surface_baseline_height, surface)) * 2 + 0xe;
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {temp, 0xa, u32(y), 0x17c});
}

int32_t gamespy_connecting_on_key(rc::Cpu& c, GamespyConnecting self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b) {
		self.connected() = 0;
		end(c, self);
	}
	return 1;
}

void gamespy_connecting_on_button(rc::Cpu& c, GamespyConnecting self, int32_t id) {
	if (id == 0) self.connected() = 0;
	end(c, self);
}

int32_t gamespy_connecting_poll(rc::Cpu& c, GamespyConnecting self) {
	const uint32_t peer = rc::rd32(c.mem, globals::gamespy_peer);
	if (peer) call(c, civ3_gamespy_peer_think, {peer});
	if (seconds_since(c, self) != self.seconds()) {
		self.seconds() = seconds_since(c, self);
		call_virtual(c, self.addr, Window::refresh_slot);
	}
	const uint32_t connecting = rc::rd32(c.mem, globals::gamespy_peer);
	if (connecting && call(c, civ3_gamespy_peer_is_connected, {connecting})) {
		self.connected() = 1;
		end(c, self);
	} else if (self.seconds() >= GamespyConnecting::timeout) {
		self.connected() = 0;
		if (call_method(c, civ3_window_shown, self.addr)) end(c, self);
	}
	return 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(gamespy_connecting_construct, civ3::ui::gamespy_connecting_construct);
CIV3_ADAPTER(gamespy_connecting_destruct, civ3::ui::gamespy_connecting_destruct);
CIV3_ADAPTER(gamespy_connecting_setup, civ3::ui::gamespy_connecting_setup);
CIV3_ADAPTER(gamespy_connecting_run, civ3::ui::gamespy_connecting_run);
CIV3_ADAPTER(gamespy_connecting_answer, civ3::ui::gamespy_connecting_answer);
CIV3_ADAPTER(gamespy_connecting_draw, civ3::ui::gamespy_connecting_draw);
CIV3_ADAPTER(gamespy_connecting_on_key, civ3::ui::gamespy_connecting_on_key);
CIV3_ADAPTER(gamespy_connecting_on_button, civ3::ui::gamespy_connecting_on_button);
CIV3_ADAPTER(gamespy_connecting_poll, civ3::ui::gamespy_connecting_poll);

// The deleting destructor (the vtable's slot 0).
CIV3_THISCALL(gamespy_connecting_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, civ3::GamespyConnecting(c, self));
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The same from its surface's vtable (0x0066ccdc, slot 0xc).
CIV3_THISCALL(gamespy_connecting_base_delete, 1) {
	const uint32_t flags = A(0);
	c.ecx -= civ3::Form::surface_at;
	const uint32_t self = c.ecx;
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, civ3::GamespyConnecting(c, self));
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The static constructor of the global `gamespy_connecting` (in the C
// runtime's table of initialisers), and its destructor registered.
CIV3_CDECL(gamespy_connecting_static_initialize) {
	civ3::direct<civ3::ui::gamespy_connecting_construct>(c, civ3::GamespyConnecting(c, civ3::globals::gamespy_connecting));
	return civ3::call(c, civ3_atexit, {civ3::entries::gamespy_connecting_static_destroy});
}

// That destructor, which exit calls.
CIV3_CDECL(gamespy_connecting_static_destroy) {
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, civ3::GamespyConnecting(c, civ3::globals::gamespy_connecting));
	return c.eax;
}
