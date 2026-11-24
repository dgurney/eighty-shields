// The popup that a network game shows while it waits for its players
// (civ3/include/civ3/ui/mp_waiting.h).

#include "civ3/crt/host.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/ui/mp_waiting.h"

#include <cstring>

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/labels.h"
#include "civ3/net/mp_player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/net/poll.h"
#include "civ3/net/senders.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { ::civ3::Bytes(c, to + static_cast<uint32_t>(::civ3::Bytes(c, to).str().size())).strcpy(::civ3::Bytes(c, text)); }

int32_t seconds_since(rc::Cpu& c, MpWaiting self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The player it waits on dropped: that one, or the screen's where it waits
// for all; then the popup ended.
void drop(rc::Cpu& c, MpWaiting self) {
	const int32_t player = self.player() == -1 ? civ3::the_main_screen(c).screen_player().get() : self.player();
	direct<net::send_drop_player>(c, civ3::the_mp_object(c), player);
}

void end(rc::Cpu& c, MpWaiting self) {
	::civ3::Window(c, self.addr).close(c);
	::civ3::Window(c, self.addr).end_modal(c);
}

} // namespace

MpWaiting mp_waiting_construct(rc::Cpu& c, MpWaiting self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	direct<button_construct>(c, self.drop_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.drop_sprites()[0].addr), Sprite::size, 3,
	                                            ::civ3::code_of<&::civ3::engine::sprite_construct>().addr, ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	self.form().window().vtable() = CIV3_VTABLE(mp_waiting_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_waiting_surface_vtable).addr;
	return self;
}

void mp_waiting_destruct(rc::Cpu& c, MpWaiting self) {
	self.form().window().vtable() = CIV3_VTABLE(mp_waiting_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(mp_waiting_surface_vtable).addr;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.drop_sprites()[0].addr), Sprite::size, 3,
	                                           ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	destruct_popup_button<Inline::once>(c, 0, self.drop_button());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

void mp_waiting_draw(rc::Cpu& c, MpWaiting self) {
	// Whom it waits on is written to a line in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x168;
	const Text<0x104> line = Frame(c).local<char[0x104]>(0x154);
	const uint32_t surface = self.form().surface().addr;
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? engine::WindowSurface(c, jgl_surface).bounds_at(c, depth).addr : 0;
	civ3::direct_at<civ3::engine::surface_draw_sprite_frame>(c, depth, civ3::Surface(c, surface),
		civ3::Clip(c, rect), the_popup_frame(c));
	line.bytes()[0] = 0;
	const int32_t player = self.player();
	if (player == -1) {
		::civ3::Bytes(c, line.addr).strcpy(::civ3::Bytes(c, label(c, depth, labels::waiting_for_players)));
	} else {
		// The label's text is the format, as the original's sprintf takes it.
		const uint32_t name = mp_player::record(c, u32(player)).name().addr;
		crt::sprintf_msvc(c, depth, line.addr, label(c, depth, labels::waiting_on_player), player, name);
	}
	const auto width = [&](uint32_t text) {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			civ3::Surface(c, surface), text));
	};
	// Cut to its width, a character at a time, with "..." after it.
	if (width(line.addr) > MpWaiting::line_width) {
		int32_t room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr().addr);
		while (width(line.addr) > room) {
			line.bytes()[u32(static_cast<int32_t>(Bytes(c, line.addr).str().size()) - 1)] = 0;
			room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr().addr);
		}
		append(c, line.addr, ::civ3::source_literals::str_ellipsis.ptr().addr);
	}
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), line.addr, 0xa, 0xa,
		MpWaiting::line_width);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll whose seconds reach it.
	const uint32_t temp = civ3::temp_str(c).addr;
	crt::write_decimal(c, temp, MpWaiting::timeout - self.seconds());
	append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_baseline_height>(c, depth,
		civ3::Surface(c, surface))) + 0xe;
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), temp, 0xa, y,
		MpWaiting::line_width);
}

int32_t mp_waiting_on_key(rc::Cpu& c, MpWaiting self, int32_t unused, int32_t key) {
	(void)c;
	(void)self;
	(void)unused;
	(void)key;
	return 1;
}

void mp_waiting_on_button(rc::Cpu& c, MpWaiting self, int32_t id) {
	if (id == 0) drop(c, self);
	end(c, self);
}

int32_t mp_waiting_poll(rc::Cpu& c, MpWaiting self) {
	direct<net::poll>(c);
	if (seconds_since(c, self) != self.seconds()) {
		self.seconds() = seconds_since(c, self);
		::civ3::Window(c, self.addr).refresh(c);
	}
	if (self.seconds() == MpWaiting::offer && self.player() != -1) {
		const Button button = self.drop_button();
		if (!civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, button.addr))) ::civ3::Window(c, button.addr).open(c, 0);
	}
	if (self.seconds() == MpWaiting::timeout) {
		drop(c, self);
		end(c, self);
	}
	return 1;
}

uint32_t mp_waiting_delete(rc::Cpu& c, MpWaiting self, int32_t flags) {
	direct<mp_waiting_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t mp_waiting_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<mp_waiting_delete>(c, MpWaiting(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

int32_t mp_waiting_static_initialize(rc::Cpu& c) {
	direct<mp_waiting_construct>(c, ::civ3::the_mp_waiting(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::mp_waiting_static_destroy>());
}

void mp_waiting_static_destroy(rc::Cpu& c) { direct<mp_waiting_destruct>(c, ::civ3::the_mp_waiting(c)); }

} // namespace civ3::ui

CIV3_ADAPTER(mp_waiting_construct, civ3::ui::mp_waiting_construct);
CIV3_ADAPTER(mp_waiting_destruct, civ3::ui::mp_waiting_destruct);
CIV3_ADAPTER(mp_waiting_draw, civ3::ui::mp_waiting_draw);
CIV3_ADAPTER(mp_waiting_on_key, civ3::ui::mp_waiting_on_key);
CIV3_ADAPTER(mp_waiting_on_button, civ3::ui::mp_waiting_on_button);
CIV3_ADAPTER(mp_waiting_poll, civ3::ui::mp_waiting_poll);
CIV3_ADAPTER(mp_waiting_delete, civ3::ui::mp_waiting_delete);
CIV3_ADAPTER(mp_waiting_delete_from_surface, civ3::ui::mp_waiting_delete_from_surface);
CIV3_ADAPTER(mp_waiting_static_initialize, civ3::ui::mp_waiting_static_initialize);
CIV3_ADAPTER(mp_waiting_static_destroy, civ3::ui::mp_waiting_static_destroy);
