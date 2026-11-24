// The popup shown while the lobby connects to GameSpy
// (civ3/include/civ3/ui/gamespy_connecting.h).

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/libs/gamespy.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/gamespy_connecting.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gamespy_connect_failed, "***Error: Connect Failed\n");

} // namespace source_literals
} // namespace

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
#include "civ3/ui/game_popup.h"


namespace civ3::ui {

namespace {


uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { ::civ3::Bytes(c, to + static_cast<uint32_t>(::civ3::Bytes(c, to).str().size())).strcpy(::civ3::Bytes(c, text)); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(rc::Cpu& c, GamespyConnecting self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(rc::Cpu& c, GamespyConnecting self) {
	::civ3::Window(c, self.addr).close(c);
	::civ3::Window(c, self.addr).end_modal(c);
}

} // namespace

GamespyConnecting gamespy_connecting_construct(rc::Cpu& c, GamespyConnecting self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	direct<button_construct>(c, self.cancel_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                            ::civ3::code_of<&::civ3::engine::sprite_construct>().addr, ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	self.form().window().vtable() = CIV3_VTABLE(gamespy_connecting_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_connecting_surface_vtable).addr;
	return self;
}

void gamespy_connecting_destruct(rc::Cpu& c, GamespyConnecting self) {
	self.form().window().vtable() = CIV3_VTABLE(gamespy_connecting_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_connecting_surface_vtable).addr;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                           ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

void gamespy_connecting_setup(rc::Cpu& c, GamespyConnecting self) {
	// The surface the button's images are read into, where the original's
	// frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2d4;
	const uint32_t surface = Frame(c).local<Surface>(0x2c4).addr;
	constexpr int32_t width = 400, height = 200;
	const int32_t top = (civ3::the_scenario(c).screen_height() - height) / 2;
	const int32_t left = (civ3::the_scenario(c).screen_width() - width) / 2;
	const UiRect rect = self.rect();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + width;
	rect.bottom() = top + height;
	civ3::direct_at<civ3::engine::window_set_rect>(c, depth, self.form(), rect,
		0, 0x1000020, civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0),
		civ3::engine::WindowFrameMetrics(c, 0));
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	const gaddr<char> boxes = direct_at<paths::scenario_resolve>(
	    c, depth, civ3::the_scenario(c), gaddr<const char>(::civ3::source_literals::str_civilopedia_description_box.ptr().addr), true);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface), boxes.addr, 0, 0, 0x100, 1);
	for (uint32_t k = 0; k < 3; ++k)
		(civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, civ3::Sprite(c, self.cancel_sprites()[k].addr),
			civ3::Surface(c, surface), static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1), civ3::previous_result(c));
	civ3::direct_at<civ3::engine::surface_release>(c, depth, civ3::Surface(c, surface));
	// The button "Cancel", of its first image's size, centred below the
	// text.
	const Sprite image = self.cancel_sprites()[0];
	const int32_t w = image.width(), h = image.height();
	const Button button = self.cancel_button();
	const uint32_t text = label(c, depth, labels::cancel);
	direct_at<button_create>(c, depth, button, gaddr<const char>(text), 0, (width - w) / 2, 0xbe - h, w, h,
	                         gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = self.cancel_sprites()[k].addr;
	const uint32_t font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth,
		civ3::Surface(c, button.control().form().surface().addr), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	::civ3::Window(c, button.addr).refresh_at(c, depth);
	::civ3::Window(c, button.addr).close_at(c, depth);
	::civ3::Window(c, button.addr).open_at(c, depth, 0);
	self.seconds() = 0;
	self.started() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	self.connected() = 1;
	self.answered() = 0;
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
}

uint8_t gamespy_connecting_run(rc::Cpu& c, GamespyConnecting self, gaddr<const char> nick) {
	direct<gamespy_connecting_setup>(c, self);
	// peerConnect(peer, nick, profile ID, nick error callback, connect
	// callback, param, blocking), without blocking. The dropped SDK's
	// peerConnect never calls the nick error callback (civ3/libs/gamespy.cpp),
	// so it is passed none where the original passes its own (0x0053a580).
	civ3::direct<civ3::gamespy::peer_connect>(c, ::civ3::gamespy_peer(c).get(), nick.addr, 0, 0,
		::civ3::code_of<&::civ3::ui::gamespy_connecting_answer>(), 0, 0);
	if (!self.answered()) {
		direct<window_open>(c, Window(c, self.addr), 0u);
		::civ3::Window(c, self.addr).run(c, 0, 0, 0);
	}
	return self.connected();
}

void gamespy_connecting_answer(rc::Cpu& c, uint32_t peer, int32_t success, gaddr<void> param) {
	(void)peer;
	(void)param;
	const GamespyConnecting self = ::civ3::the_gamespy_connecting(c);
	self.success() = success;
	if (!success) platform::process::debug_output(c, ::source_literals::str_gamespy_connect_failed.ptr().addr);
	// Where the peer is connected, the original copies its nick
	// (peerGetNick) to the player's; the dropped SDK's peer never is
	// (civ3/libs/gamespy.cpp), and peerGetNick is left out with the SDK
	// (tools/tester/data/areas.toml).
	if (const uint32_t connecting = ::civ3::gamespy_peer(c).get())
		civ3::direct<civ3::gamespy::peer_is_connected>(c, connecting);
	self.answered() = 1;
	self.connected() = self.success() == 1;
	end(c, self);
}

void gamespy_connecting_draw(rc::Cpu& c, GamespyConnecting self) {
	// The first line is drawn from a copy in the frame, where the original
	// has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x168;
	const Text<0x104> line = Frame(c).local<char[0x104]>(0x104);
	const uint32_t surface = self.form().surface().addr;
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? engine::WindowSurface(c, jgl_surface).bounds_at(c, depth).addr : 0;
	civ3::direct_at<civ3::engine::surface_draw_sprite_frame>(c, depth, civ3::Surface(c, surface),
		civ3::Clip(c, rect), the_popup_frame(c));
	line.bytes()[0] = 0;
	::civ3::Bytes(c, line.addr).strcpy(::civ3::Bytes(c, label(c, depth, labels::connecting_to_gamespy)));
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), line.addr, 0xa, 0xa,
		0x17c);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const uint32_t temp = civ3::temp_str(c).addr;
	crt::write_decimal(c, temp, GamespyConnecting::timeout - self.seconds());
	append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth,
		civ3::Surface(c, surface))) * 2 + 0xe;
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), temp, 0xa, y, 0x17c);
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
	const uint32_t peer = ::civ3::gamespy_peer(c).get();
	if (peer) civ3::direct<civ3::gamespy::peer_think>(c, peer);
	if (seconds_since(c, self) != self.seconds()) {
		self.seconds() = seconds_since(c, self);
		::civ3::Window(c, self.addr).refresh(c);
	}
	const uint32_t connecting = ::civ3::gamespy_peer(c).get();
	if (connecting && civ3::direct<civ3::gamespy::peer_is_connected>(c, connecting)) {
		self.connected() = 1;
		end(c, self);
	} else if (self.seconds() >= GamespyConnecting::timeout) {
		self.connected() = 0;
		if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self.addr))) end(c, self);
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
uint32_t civ3::ui::gamespy_connecting_delete(rc::Cpu& c, GamespyConnecting self, uint32_t flags) {
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self.addr);
	return self.addr;
}
CIV3_ADAPTER(gamespy_connecting_delete, civ3::ui::gamespy_connecting_delete);

// The same from its surface's vtable (0x0066ccdc, slot 0xc).
uint32_t civ3::ui::gamespy_connecting_base_delete(rc::Cpu& c, Surface base, uint32_t flags) {
	const uint32_t self = Form::from_surface(base).addr;
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, civ3::GamespyConnecting(c, self));
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(gamespy_connecting_base_delete, civ3::ui::gamespy_connecting_base_delete);

// The static constructor of the global `gamespy_connecting` (in the C
// runtime's table of initialisers), and its destructor registered.
uint32_t civ3::ui::gamespy_connecting_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::gamespy_connecting_construct>(c, ::civ3::the_gamespy_connecting(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::gamespy_connecting_static_destroy>());
}
CIV3_ADAPTER(gamespy_connecting_static_initialize, civ3::ui::gamespy_connecting_static_initialize);

// That destructor, which exit calls.
void civ3::ui::gamespy_connecting_static_destroy(rc::Cpu& c) {
	civ3::direct<civ3::ui::gamespy_connecting_destruct>(c, ::civ3::the_gamespy_connecting(c));
	return;
}
CIV3_ADAPTER(gamespy_connecting_static_destroy, civ3::ui::gamespy_connecting_static_destroy);
