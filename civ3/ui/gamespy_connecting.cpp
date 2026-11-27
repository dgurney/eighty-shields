// The popup shown while the lobby connects to GameSpy
// (civ3/include/civ3/ui/gamespy_connecting.h).

#include "platform/lifetime.h"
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

gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
}

void append(gaddr<char> to, gaddr<const char> text) { ::civ3::Bytes(to + static_cast<uint32_t>(::civ3::Bytes(to).str().size())).strcpy(::civ3::Bytes(text)); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(GamespyConnecting self) {
	return static_cast<int32_t>((platform::timer::milliseconds() - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(GamespyConnecting self) {
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

} // namespace

GamespyConnecting gamespy_connecting_construct(GamespyConnecting self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	button_construct(self.cancel_button());
	crt::eh_vector_constructor_iterator(self.cancel_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.form().window().vtable() = CIV3_VTABLE(gamespy_connecting_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_connecting_surface_vtable);
	return self;
}

void gamespy_connecting_destruct(GamespyConnecting self) {
	self.form().window().vtable() = CIV3_VTABLE(gamespy_connecting_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_connecting_surface_vtable);
	crt::eh_vector_destructor_iterator(self.cancel_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	destruct_popup_button<Inline::once>(self.cancel_button());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

void gamespy_connecting_setup(GamespyConnecting self) {
	// The surface the button's images are read into, where the original's
	// frame has it; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	constexpr int32_t width = 400, height = 200;
	const int32_t top = (civ3::the_scenario().screen_height() - height) / 2;
	const int32_t left = (civ3::the_scenario().screen_width() - width) / 2;
	const UiRect rect = self.rect();
	rect.left() = left;
	rect.top() = top;
	rect.right() = left + width;
	rect.bottom() = top + height;
	civ3::engine::window_set_rect(self.form(), rect, nullptr, 0x1000020, civ3::the_main_screen().as<civ3::Window>(), civ3::Window(0), civ3::engine::WindowFrameMetrics(0));
	civ3::engine::surface_construct(surface);
	const gaddr<char> boxes = paths::scenario_resolve(civ3::the_scenario(), ::civ3::source_literals::str_civilopedia_description_box.ptr().as<const char>(), true);
	civ3::engine::pcx_read(surface, boxes, civ3::Palette::none(), 0, 0x100, 1);
	for (uint32_t k = 0; k < 3; ++k)
		civ3::engine::sprite_copy_surface(self.cancel_sprites()[k], surface, static_cast<int32_t>(1 + 0x67 * k), 1, 0x66, 0x11, 1, 1);
	civ3::engine::surface_release(surface);
	// The button "Cancel", of its first image's size, centred below the
	// text.
	const Sprite image = self.cancel_sprites()[0];
	const int32_t w = image.width(), h = image.height();
	const Button button = self.cancel_button();
	const gaddr<char> text = label(labels::cancel);
	button_create(button, gaddr<const char>(text), 0, (width - w) / 2, 0xbe - h, w, h, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = self.cancel_sprites()[k];
	const DrawingFont font = civ3::ui::font_get(0xe, 0);
	civ3::engine::surface_set_font(button.control().form().surface(), font, civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
	button.as<::civ3::Window>().refresh();
	button.as<::civ3::Window>().close();
	button.as<::civ3::Window>().open(0);
	self.seconds() = 0;
	self.started() = platform::timer::milliseconds();
	self.connected() = 1;
	self.answered() = 0;
	civ3::engine::surface_destruct(surface);
}

uint8_t gamespy_connecting_run(GamespyConnecting self, gaddr<const char> nick) {
	gamespy_connecting_setup(self);
	// peerConnect(peer, nick, profile ID, nick error callback, connect
	// callback, param, blocking), without blocking. The dropped SDK's
	// peerConnect never calls the nick error callback (civ3/libs/gamespy.cpp),
	// so it is passed none where the original passes its own (0x0053a580).
	civ3::gamespy::peer_connect(::civ3::gamespy_peer().get(), nick, 0, 0, ::civ3::code_of<&::civ3::ui::gamespy_connecting_answer>(), nullptr, 0);
	if (!self.answered()) {
		window_open(self.as<Window>(), 0u);
		self.as<::civ3::Window>().run(0, 0, 0);
	}
	return self.connected();
}

void gamespy_connecting_answer(uint32_t peer, int32_t success, gaddr<void> param) {
	(void)peer;
	(void)param;
	const GamespyConnecting self = ::civ3::the_gamespy_connecting();
	self.success() = success;
	if (!success) platform::process::debug_output(civ3::host_text(::source_literals::str_gamespy_connect_failed.ptr()));
	// Where the peer is connected, the original copies its nick
	// (peerGetNick) to the player's; the dropped SDK's peer never is
	// (civ3/libs/gamespy.cpp), and peerGetNick is left out with the SDK
	// (tools/tester/data/areas.toml).
	if (const uint32_t connecting = ::civ3::gamespy_peer().get())
		civ3::gamespy::peer_is_connected(connecting);
	self.answered() = 1;
	self.connected() = self.success() == 1;
	end(self);
}

void gamespy_connecting_draw(GamespyConnecting self) {
	// The first line is drawn from a copy in the frame, where the original
	// has it, as its address is passed on; the calls go below it.
	civ3::storage_t<char[0x104]> line_storage{};
	const Text<0x104> line = civ3::local_view<char[0x104]>(line_storage);
	const Surface surface = self.form().surface();
	const engine::WindowSurface jgl_surface = surface.jgl_surface()->as<engine::WindowSurface>();
	const Clip rect = jgl_surface ? jgl_surface.bounds().as<Clip>() : Clip::none();
	civ3::engine::surface_draw_sprite_frame(surface, rect, the_popup_frame());
	line.bytes()[0] = 0;
	civ3::bytes_of(line).strcpy(::civ3::Bytes(label(labels::connecting_to_gamespy)));
	civ3::engine::surface_draw_wrapped_at(surface, line.ptr(), 0xa, 0xa, 0x17c);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const gaddr<char> temp = civ3::temp_str().ptr();
	crt::write_decimal(temp.as<char>(), GamespyConnecting::timeout - self.seconds());
	append(temp, ::civ3::source_literals::str_space.ptr());
	append(temp, label(labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::engine::surface_baseline_height(surface)) * 2 + 0xe;
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0xa, y, 0x17c);
}

int32_t gamespy_connecting_on_key(GamespyConnecting self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b) {
		self.connected() = 0;
		end(self);
	}
	return 1;
}

void gamespy_connecting_on_button(GamespyConnecting self, int32_t id) {
	if (id == 0) self.connected() = 0;
	end(self);
}

int32_t gamespy_connecting_poll(GamespyConnecting self) {
	const uint32_t peer = ::civ3::gamespy_peer().get();
	if (peer) civ3::gamespy::peer_think(peer);
	if (seconds_since(self) != self.seconds()) {
		self.seconds() = seconds_since(self);
		self.as<::civ3::Window>().refresh();
	}
	const uint32_t connecting = ::civ3::gamespy_peer().get();
	if (connecting && civ3::gamespy::peer_is_connected(connecting)) {
		self.connected() = 1;
		end(self);
	} else if (self.seconds() >= GamespyConnecting::timeout) {
		self.connected() = 0;
		if (civ3::engine::window_shown(self.as<civ3::Window>())) end(self);
	}
	return 1;
}

} // namespace civ3::ui

// The deleting destructor (the vtable's slot 0).
civ3::GamespyConnecting civ3::ui::gamespy_connecting_delete(GamespyConnecting self, uint32_t flags) {
	civ3::ui::gamespy_connecting_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The same from its surface's vtable (0x0066ccdc, slot 0xc).
civ3::GamespyConnecting civ3::ui::gamespy_connecting_base_delete(Surface base, uint32_t flags) {
	const civ3::GamespyConnecting self = Form::from_surface(base).as<civ3::GamespyConnecting>();
	civ3::ui::gamespy_connecting_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The static constructor of the global `gamespy_connecting` (in the C
// runtime's table of initialisers), and its destructor registered.
uint32_t civ3::ui::gamespy_connecting_static_initialize() {
	civ3::ui::gamespy_connecting_construct(::civ3::the_gamespy_connecting());
	return platform::lifetime::on_exit(&civ3::ui::gamespy_connecting_static_destroy);
}
// That destructor, which exit calls.
void civ3::ui::gamespy_connecting_static_destroy() {
	civ3::ui::gamespy_connecting_destruct(::civ3::the_gamespy_connecting());
	return;
}
