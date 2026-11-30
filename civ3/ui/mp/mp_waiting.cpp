// The popup that a network game shows while it waits for its players
// (civ3/include/civ3/ui/mp_waiting.h).

#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/window.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/text.h"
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
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

void append(gaddr<char> to, gaddr<const char> text) { cstr::append(chars(to), cstr::view(chars(text))); }
template <size_t N> void append(FixedString<N>& to, gaddr<const char> text) { to.append(cstr::view(chars(text))); }

int32_t seconds_since(MpWaiting* self) {
	return static_cast<int32_t>((platform::timer::milliseconds() - self->started) / 1000);
}

// The player it waits on dropped: that one, or the screen's where it waits
// for all; then the popup ended.
void drop(MpWaiting* self) {
	const int32_t player = self->player == -1 ? civ3::the_main_screen().screen_player : self->player;
	net::send_drop_player(&civ3::the_mp_object(), player);
}

void end(MpWaiting* self) {
	civ3::cast<::civ3::Window*>(self)->close();
	civ3::cast<::civ3::Window*>(self)->end_modal();
}

} // namespace

MpWaiting* mp_waiting_construct(MpWaiting* self) {
	civ3::engine::form_construct(civ3::cast<civ3::Form*>(self));
	button_construct(&self->drop_button);
	crt::eh_vector_constructor_iterator(&self->drop_sprites[0], Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(), ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self->form.window.vtable = CIV3_VTABLE(mp_waiting_vtable);
	self->form.surface.vtable = CIV3_VTABLE(mp_waiting_surface_vtable);
	return self;
}

void mp_waiting_destruct(MpWaiting* self) {
	self->form.window.vtable = CIV3_VTABLE(mp_waiting_vtable);
	self->form.surface.vtable = CIV3_VTABLE(mp_waiting_surface_vtable);
	crt::eh_vector_destructor_iterator(&self->drop_sprites[0], Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	button_destruct(&self->drop_button);
	civ3::engine::form_destruct(civ3::cast<civ3::Form*>(self));
}

void mp_waiting_draw(MpWaiting* self) {
	// Whom it waits on is written to a line in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	civ3::FixedString<0x104> line{};
	Surface* surface = &self->form.surface;
	engine::WindowSurface* jgl_surface = civ3::cast<engine::WindowSurface*>(surface->jgl_surface);
	Clip* rect = jgl_surface ? civ3::cast<Clip*>(jgl_surface->bounds()) : nullptr;
	civ3::engine::surface_draw_sprite_frame(surface, rect, &the_popup_frame());
	line[0] = 0;
	const int32_t player = self->player;
	if (player == -1) {
		line.assign(cstr::view(chars(civ3::labels::get(labels::waiting_for_players))));
	} else {
		// The label's text is the format, as the original's sprintf takes it.
		const gaddr<char> name = mp_player::record(static_cast<uint32_t>(player))->name.ptr();
		crt::sprintf_msvc(line.ptr(), civ3::labels::get(labels::waiting_on_player), player, name);
	}
	const auto width = [&](gaddr<const char> text) {
		return static_cast<int32_t>(civ3::engine::surface_text_width(surface, text));
	};
	// Cut to its width, a character at a time, with "..." after it.
	if (width(line.ptr()) > MpWaiting::line_width) {
		int32_t room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr());
		while (width(line.ptr()) > room) {
			line.data()[static_cast<int32_t>(line.size()) - 1] = 0;
			room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr());
		}
		append(line.ptr(), ::civ3::source_literals::str_ellipsis.ptr());
	}
	civ3::engine::surface_draw_wrapped_at(surface, line.ptr(), 0xa, 0xa, MpWaiting::line_width);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll whose seconds reach it.
	const gaddr<char> temp = civ3::temp_str().ptr();
	crt::write_decimal(temp.as<char>(), MpWaiting::timeout - self->seconds);
	append(civ3::temp_str(), ::civ3::source_literals::str_space.ptr());
	append(civ3::temp_str(), civ3::labels::get(labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::engine::surface_baseline_height(surface)) + 0xe;
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0xa, y, MpWaiting::line_width);
}

int32_t mp_waiting_on_key(MpWaiting* self, int32_t unused, int32_t key) {
		(void)self;
	(void)unused;
	(void)key;
	return 1;
}

void mp_waiting_on_button(MpWaiting* self, int32_t id) {
	if (id == 0) drop(self);
	end(self);
}

int32_t mp_waiting_poll(MpWaiting* self) {
	net::poll();
	if (seconds_since(self) != self->seconds) {
		self->seconds = seconds_since(self);
		civ3::cast<::civ3::Window*>(self)->refresh();
	}
	if (self->seconds == MpWaiting::offer && self->player != -1) {
		Button* button = &self->drop_button;
		if (!civ3::engine::window_shown(civ3::cast<civ3::Window*>(button))) civ3::cast<::civ3::Window*>(button)->open(0);
	}
	if (self->seconds == MpWaiting::timeout) {
		drop(self);
		end(self);
	}
	return 1;
}

MpWaiting* mp_waiting_delete(MpWaiting* self, int32_t flags) {
	mp_waiting_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

MpWaiting* mp_waiting_delete_from_surface(Surface* surface, int32_t flags) {
	return mp_waiting_delete(civ3::cast<MpWaiting*>(Form::from_surface(surface)), flags);
}

int32_t mp_waiting_static_initialize() {
	mp_waiting_construct(&the_mp_waiting());
	return platform::lifetime::on_exit(&civ3::ui::mp_waiting_static_destroy);
}

void mp_waiting_static_destroy() { mp_waiting_destruct(&the_mp_waiting()); }

} // namespace civ3::ui

