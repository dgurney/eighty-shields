// The popup that a join shows while it connects
// (civ3/include/civ3/ui/mp_joining.h).

#include "platform/lifetime.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/form.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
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

namespace civ3::ui {

namespace {

gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
}

void append(gaddr<char> to, gaddr<const char> text) { ::civ3::Bytes(to + static_cast<uint32_t>(::civ3::Bytes(to).str().size())).strcpy(::civ3::Bytes(text)); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(MpJoining self) {
	return static_cast<int32_t>((platform::timer::milliseconds() - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(MpJoining self) {
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

// The popup opened and run to its end. Whether it connected.
void open_and_run(MpJoining self) {
	window_open(self.as<Window>(), 0u);
	self.as<::civ3::Window>().run(0, 0, 0);
}

// A join by address after its run: called off where the player cancelled
// it, and called off and tried again (on the global, as the originals call
// it, 0x0047b018 and 0x0047af62) where it neither connected nor was
// cancelled. Whether it connected.
template <class Again> uint8_t settle(MpJoining self, Again again) {
	if (!self.connected() && !self.cancelled()) {
		net::cancel_connect();
		self.connected() = again();
		return self.connected();
	}
	if (self.cancelled()) net::cancel_connect();
	return self.connected();
}

} // namespace

MpJoining mp_joining_construct(MpJoining self) {
	civ3::engine::form_construct(self.as<civ3::Form>());
	button_construct(self.cancel_button());
	crt::eh_vector_constructor_iterator(self.cancel_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.form().window().vtable() = CIV3_VTABLE(mp_joining_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_joining_surface_vtable);
	self.attempts() = 0;
	return self;
}

void mp_joining_destruct(MpJoining self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_joining_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(mp_joining_surface_vtable);
	crt::eh_vector_destructor_iterator(self.cancel_sprites()[0].ptr(), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	destruct_popup_button<Inline::once>(self.cancel_button());
	civ3::engine::form_destruct(self.as<civ3::Form>());
}

void mp_joining_setup(MpJoining self) {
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
	civ3::engine::window_set_rect(self.form(), rect, nullptr, 0x1000020, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), civ3::engine::WindowFrameMetrics::none());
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
	civ3::engine::surface_set_font(button.control().form().surface(), font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	button.as<::civ3::Window>().refresh();
	button.as<::civ3::Window>().close();
	button.as<::civ3::Window>().open(0);
	self.seconds() = 0;
	self.started() = platform::timer::milliseconds();
	self.connected() = 1;
	self.cancelled() = 0;
	civ3::engine::surface_destruct(surface);
}

uint8_t mp_joining_run_listed(MpJoining self, gaddr<const char> player, int32_t game) {
	net::player_records_clear(net::the_mp_session());
	self.connect() = static_cast<int32_t>(civ3::net::join_found_host(player, game, uint8_t{0}));
	mp_joining_setup(self);
	open_and_run(self);
	return self.connected();
}

uint8_t mp_joining_run_address(MpJoining self, gaddr<const char> player, uint32_t ip) {
	net::player_records_clear(net::the_mp_session());
	self.connect() = static_cast<int32_t>(civ3::net::connect_ip(player, ip, uint8_t{0}, self.attempts().get()));
	++self.attempts();
	mp_joining_setup(self);
	open_and_run(self);
	return settle(self, [&] {
		return mp_joining_run_address(::civ3::the_mp_joining(), player, ip);
	});
}

void mp_joining_draw(MpJoining self) {
	// The first line is drawn from a copy in the frame, where the original
	// has it, as its address is passed on; the calls go below it.
	civ3::storage_t<char[0x104]> line_storage{};
	const Text<0x104> line = civ3::local_view<char[0x104]>(line_storage);
	const Surface surface = self.form().surface();
	const engine::WindowSurface jgl_surface = surface.jgl_surface()->as<engine::WindowSurface>();
	const Clip rect = jgl_surface ? jgl_surface.bounds().as<Clip>() : Clip::none();
	civ3::engine::surface_draw_sprite_frame(surface, rect, the_popup_frame());
	line.bytes()[0] = 0;
	civ3::bytes_of(line).strcpy(::civ3::Bytes(label(labels::connecting_to_game)));
	civ3::engine::surface_draw_wrapped_at(surface, line.ptr(), 0xa, 0xa, 0x17c);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const gaddr<char> temp = civ3::temp_str().ptr();
	crt::write_decimal(temp.as<char>(), MpJoining::timeout - self.seconds());
	append(temp, ::civ3::source_literals::str_space.ptr());
	append(temp, label(labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::engine::surface_baseline_height(surface)) * 2 + 0xe;
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0xa, y, 0x17c);
}

int32_t mp_joining_on_key(MpJoining self, int32_t unused, int32_t key) {
	(void)unused;
	if (key == 0x1b) {
		self.connected() = 0;
		self.cancelled() = 1;
		end(self);
	}
	return 1;
}

void mp_joining_on_button(MpJoining self, int32_t id) {
	if (id == 0) {
		self.connected() = 0;
		self.cancelled() = 1;
	}
	end(self);
}

int32_t mp_joining_poll(MpJoining self) {
	if (seconds_since(self) != self.seconds()) {
		self.seconds() = seconds_since(self);
		self.as<::civ3::Window>().refresh();
	}
	// The time up or the connect failed ends it unconnected, a connect
	// that succeeded connected; one that goes on is asked after.
	const bool timed_out = self.seconds() == MpJoining::timeout;
	if (timed_out || self.connect() <= 0) {
		if (timed_out || self.connect() < 0) self.connected() = 0;
		end(self);
	}
	if (self.connect() > 0) self.connect() = static_cast<int32_t>(civ3::net::join_complete());
	return 1;
}

MpJoining mp_joining_delete(MpJoining self, int32_t flags) {
	mp_joining_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

MpJoining mp_joining_delete_from_surface(Surface surface, int32_t flags) {
	return mp_joining_delete(Form::from_surface(surface).as<MpJoining>(), flags);
}

int32_t mp_joining_static_initialize() {
	mp_joining_construct(::civ3::the_mp_joining());
	return platform::lifetime::on_exit(&civ3::ui::mp_joining_static_destroy);
}

void mp_joining_static_destroy() { mp_joining_destruct(::civ3::the_mp_joining()); }

} // namespace civ3::ui

