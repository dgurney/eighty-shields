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
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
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

void append(char* to, const char* text) { cstr::append(to, cstr::view(text)); }
template <size_t N> void append(FixedString<N>& to, const char* text) { to.append(cstr::view(text)); }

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
	static_cast<::civ3::Window*>(self)->close();
	static_cast<::civ3::Window*>(self)->end_modal();
}

} // namespace

MpWaiting* mp_waiting_construct(MpWaiting* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	button_construct(&self->drop_button);
	crt::eh_vector_constructor_iterator(&self->drop_sprites[0], Sprite::size, 3, &::civ3::engine::sprite_construct, &::civ3::engine::sprite_destruct);
	new (self) civ3::MpWaiting;
	return self;
}

} // namespace civ3::ui

void civ3::MpWaiting::destruct() {
	MpWaiting* self = this;
	new (self) civ3::MpWaiting;
	crt::eh_vector_destructor_iterator(&self->drop_sprites[0], Sprite::size, 3, &::civ3::engine::sprite_destruct);
	ui::button_destruct(&self->drop_button);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

// The popup drawn (slot 0x58): its frame, whom it waits on, cut to its
// width with "..." where it is wider, and the seconds left.
void civ3::MpWaiting::paint() {
	MpWaiting* self = this;
	// Whom it waits on is written to a line in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	civ3::FixedString<0x104> line{};
	Surface* surface = self;
	engine::WindowSurface* jgl_surface = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	Clip* rect = jgl_surface ? jgl_surface->bounds_rect() : nullptr;
	civ3::engine::surface_draw_sprite_frame(surface, rect, &the_popup_frame());
	line[0] = 0;
	const int32_t player = self->player;
	if (player == -1) {
		line.assign(cstr::view((civ3::labels::get(labels::waiting_for_players))));
	} else {
		// The label's text is the format, as the original's sprintf takes it.
		char* const name = mp_player::record(static_cast<uint32_t>(player))->name.ptr();
		crt::sprintf_msvc(line.ptr(), civ3::labels::get(labels::waiting_on_player), player, name);
	}
	const auto width = [&](const char* text) {
		return static_cast<int32_t>(civ3::engine::surface_text_width(surface, text));
	};
	// Cut to its width, a character at a time, with "..." after it.
	if (width(line.ptr()) > MpWaiting::line_width) {
		int32_t room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr());
		while (width(line.ptr()) > room) {
			line.data()[static_cast<int32_t>(line.size()) - 1] = 0;
			room = MpWaiting::line_width - width(::civ3::source_literals::str_ellipsis.ptr());
		}
		ui::append(line.ptr(), ::civ3::source_literals::str_ellipsis.ptr());
	}
	civ3::engine::surface_draw_wrapped_at(surface, line.ptr(), 0xa, 0xa, MpWaiting::line_width);
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll whose seconds reach it.
	char* const temp = civ3::temp_str().ptr();
	crt::write_decimal(static_cast<char*>(temp), MpWaiting::timeout - self->seconds);
	ui::append(civ3::temp_str(), ::civ3::source_literals::str_space.ptr());
	ui::append(civ3::temp_str(), civ3::labels::get(labels::seconds));
	const int32_t y = static_cast<int32_t>(civ3::engine::surface_baseline_height(surface)) + 0xe;
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0xa, y, MpWaiting::line_width);
}

int32_t civ3::MpWaiting::on_key(int32_t unused, int32_t key) {
	MpWaiting* self = this;
		(void)self;
	(void)unused;
	(void)key;
	return 1;
}

void civ3::MpWaiting::on_button(int32_t id) {
	MpWaiting* self = this;
	if (id == 0) ui::drop(self);
	ui::end(self);
}

int32_t civ3::MpWaiting::poll() {
	MpWaiting* self = this;
	net::poll();
	if (ui::seconds_since(self) != self->seconds) {
		self->seconds = ui::seconds_since(self);
		static_cast<::civ3::Window*>(self)->refresh();
	}
	if (self->seconds == MpWaiting::offer && self->player != -1) {
		Button* button = &self->drop_button;
		if (!civ3::engine::window_shown(static_cast<civ3::Window*>(button))) static_cast<::civ3::Window*>(button)->open(0);
	}
	if (self->seconds == MpWaiting::timeout) {
		ui::drop(self);
		ui::end(self);
	}
	return 1;
}

// The deleting destructor (its vtable's slot 0): the destructor, and the
// memory freed where `flags` has 1. The same from its surface's vtable
// (0x00666e60, slot 0xc), the object 0x274 before the surface.
void civ3::MpWaiting::delete_instance(uint32_t flags) {
	destruct();
	if (flags & 1) crt::operator_delete(this);
}

void civ3::MpWaiting::delete_owned(uint32_t flags) {
	static_cast<MpWaiting*>(Form::from_surface(static_cast<Surface*>(this)))->MpWaiting::delete_instance(flags);
}

namespace civ3::ui {

int32_t mp_waiting_static_initialize() {
	mp_waiting_construct(&the_mp_waiting());
	return platform::lifetime::on_exit(&civ3::ui::mp_waiting_static_destroy);
}

void mp_waiting_static_destroy() { the_mp_waiting().destruct(); }

} // namespace civ3::ui

