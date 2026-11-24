// The popup that a join shows while it connects
// (civ3/include/civ3/ui/mp_joining.h).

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


uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { ::civ3::Bytes(c, to + static_cast<uint32_t>(::civ3::Bytes(c, to).str().size())).strcpy(::civ3::Bytes(c, text)); }

// The seconds since it was set up, as timeGetTime counts them.
int32_t seconds_since(rc::Cpu& c, MpJoining self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The popup ended: closed, and its modal loop left.
void end(rc::Cpu& c, MpJoining self) {
	::civ3::Window(c, self.addr).close(c);
	::civ3::Window(c, self.addr).end_modal(c);
}

// The popup opened and run to its end. Whether it connected.
void open_and_run(rc::Cpu& c, uint32_t depth, MpJoining self) {
	direct_at<window_open>(c, depth, Window(c, self.addr), 0u);
	::civ3::Window(c, self.addr).run_at(c, depth, 0, 0, 0);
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
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	direct<button_construct>(c, self.cancel_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                            ::civ3::code_of<&::civ3::engine::sprite_construct>().addr, ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	self.form().window().vtable() = CIV3_VTABLE(mp_joining_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_joining_surface_vtable).addr;
	self.attempts() = 0;
	return self;
}

void mp_joining_destruct(rc::Cpu& c, MpJoining self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_joining_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_joining_surface_vtable).addr;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.cancel_sprites()[0].addr), Sprite::size, 3,
	                                           ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	destruct_popup_button<Inline::once>(c, 0, self.cancel_button());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

void mp_joining_setup(rc::Cpu& c, MpJoining self) {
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
	self.cancelled() = 0;
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
}

uint8_t mp_joining_run_listed(rc::Cpu& c, MpJoining self, gaddr<const char> player, int32_t game) {
	direct<net::player_records_clear>(c, net::the_mp_session(c));
	self.connect() = static_cast<int32_t>(direct<civ3::net::join_found_host>(c, player, game, uint8_t{0}));
	direct<mp_joining_setup>(c, self);
	open_and_run(c, 0, self);
	return self.connected();
}

uint8_t mp_joining_run_address(rc::Cpu& c, MpJoining self, gaddr<const char> player, uint32_t ip) {
	direct<net::player_records_clear>(c, net::the_mp_session(c));
	self.connect() = static_cast<int32_t>(direct<civ3::net::connect_ip>(c, player, ip, uint8_t{0}, self.attempts().get()));
	++self.attempts();
	direct<mp_joining_setup>(c, self);
	open_and_run(c, 0, self);
	return settle(c, 0, self, [&] {
		return direct<mp_joining_run_address>(c, ::civ3::the_mp_joining(c), player, ip);
	});
}

void mp_joining_draw(rc::Cpu& c, MpJoining self) {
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
	::civ3::Bytes(c, line.addr).strcpy(::civ3::Bytes(c, label(c, depth, labels::connecting_to_game)));
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), line.addr, 0xa, 0xa,
		0x17c);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll after the seconds pass it.
	const uint32_t temp = civ3::temp_str(c).addr;
	crt::write_decimal(c, temp, MpJoining::timeout - self.seconds());
	append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth,
		civ3::Surface(c, surface))) * 2 + 0xe;
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), temp, 0xa, y, 0x17c);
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
		::civ3::Window(c, self.addr).refresh(c);
	}
	// The time up or the connect failed ends it unconnected, a connect
	// that succeeded connected; one that goes on is asked after.
	const bool timed_out = self.seconds() == MpJoining::timeout;
	if (timed_out || self.connect() <= 0) {
		if (timed_out || self.connect() < 0) self.connected() = 0;
		end(c, self);
	}
	if (self.connect() > 0) self.connect() = static_cast<int32_t>(direct<civ3::net::join_complete>(c));
	return 1;
}

uint32_t mp_joining_delete(rc::Cpu& c, MpJoining self, int32_t flags) {
	direct<mp_joining_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_joining_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_joining_delete>(c, MpJoining(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

int32_t mp_joining_static_initialize(rc::Cpu& c) {
	direct<mp_joining_construct>(c, ::civ3::the_mp_joining(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_joining_static_destroy>());
}

void mp_joining_static_destroy(rc::Cpu& c) { direct<mp_joining_destruct>(c, ::civ3::the_mp_joining(c)); }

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
