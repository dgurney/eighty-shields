// The popup that a network game shows while it waits for its players
// (civ3/include/civ3/ui/mp_waiting.h).

#include "platform/timer.h"
#include "civ3/ui/mp_waiting.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/labels.h"
#include "civ3/net/mp_player.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(atexit);
CIV3_RECOMPILED(mp_poll);
CIV3_RECOMPILED(mp_send_drop_player);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + static_cast<uint32_t>(std::strlen(ptr(c, to))), text); }

int32_t seconds_since(rc::Cpu& c, MpWaiting self) {
	return static_cast<int32_t>((platform::timer::milliseconds(c) - self.started()) / 1000);
}

// The player it waits on dropped: that one, or the screen's where it waits
// for all; then the popup ended.
void drop(rc::Cpu& c, MpWaiting self) {
	const int32_t player = self.player() == -1 ? Field<int32_t>(c.mem, globals::screen_player).get() : self.player();
	call_method(c, civ3_mp_send_drop_player, globals::mp_object, {u32(player)});
}

void end(rc::Cpu& c, MpWaiting self) {
	call_virtual(c, self.addr, Window::close);
	call_virtual(c, self.addr, Window::end_modal);
}

} // namespace

MpWaiting mp_waiting_construct(rc::Cpu& c, MpWaiting self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<button_construct>(c, self.drop_button());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.drop_sprites()[0].addr), Sprite::size, 3,
	                                            entries::sprite_construct, entries::sprite_destruct);
	self.form().window().vtable() = globals::mp_waiting_vtable;
	self.form().surface().vtable() = globals::mp_waiting_surface_vtable;
	return self;
}

void mp_waiting_destruct(rc::Cpu& c, MpWaiting self) {
	self.form().window().vtable() = globals::mp_waiting_vtable;
	self.form().surface().vtable() = globals::mp_waiting_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.drop_sprites()[0].addr), Sprite::size, 3,
	                                           entries::sprite_destruct);
	destruct_popup_button<Inline::once>(c, 0, self.drop_button());
	call_method(c, civ3_form_destruct, self.addr);
}

void mp_waiting_draw(rc::Cpu& c, MpWaiting self) {
	// Whom it waits on is written to a line in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x168;
	const uint32_t line = c.esp - 0x154;
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t jgl_surface = Surface(c, surface).jgl_surface();
	const uint32_t rect = jgl_surface ? virtual_at(c, depth, jgl_surface, jgl_surface::bounds) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, surface, {rect, globals::popup_frame});
	rc::wr8(c.mem, line, 0);
	const int32_t player = self.player();
	if (player == -1) {
		copy_str(c, line, label(c, depth, labels::waiting_for_players));
	} else {
		// The label's text is the format, as the original's sprintf takes it.
		const uint32_t name = globals::mp_player_records + u32(player) * mp_player::size;
		call_at(c, depth, civ3_sprintf, {line, label(c, depth, labels::waiting_on_player), u32(player), name});
	}
	const auto width = [&](uint32_t text) {
		return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {text}));
	};
	// Cut to its width, a character at a time, with "..." after it.
	if (width(line) > MpWaiting::line_width) {
		int32_t room = MpWaiting::line_width - width(globals::str_ellipsis);
		while (width(line) > room) {
			rc::wr8(c.mem, line + u32(static_cast<int32_t>(std::strlen(ptr(c, line))) - 1), 0);
			room = MpWaiting::line_width - width(globals::str_ellipsis);
		}
		append(c, line, globals::str_ellipsis);
	}
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {line, 0xa, 0xa, u32(MpWaiting::line_width)});
	// The seconds left, which may be fewer than none: the time runs out at
	// the poll whose seconds reach it.
	const uint32_t temp = globals::temp_str;
	crt::write_decimal(c, temp, MpWaiting::timeout - self.seconds());
	append(c, temp, globals::str_space);
	append(c, temp, label(c, depth, labels::seconds));
	const int32_t y = static_cast<int32_t>(method_at(c, depth, civ3_surface_baseline_height, surface)) + 0xe;
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {temp, 0xa, u32(y), u32(MpWaiting::line_width)});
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
	call(c, civ3_mp_poll);
	if (seconds_since(c, self) != self.seconds()) {
		self.seconds() = seconds_since(c, self);
		call_virtual(c, self.addr, Window::refresh);
	}
	if (self.seconds() == MpWaiting::offer && self.player() != -1) {
		const Button button = self.drop_button();
		if (!call_method(c, civ3_window_shown, button.addr)) call_virtual(c, button.addr, Window::open, {0});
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
	return direct<mp_waiting_delete>(c, MpWaiting(c, surface - Form::surface_at), flags);
}

int32_t mp_waiting_static_initialize(rc::Cpu& c) {
	direct<mp_waiting_construct>(c, MpWaiting(c, globals::mp_waiting_popup));
	return static_cast<int32_t>(call(c, civ3_atexit, {entries::mp_waiting_static_destroy}));
}

void mp_waiting_static_destroy(rc::Cpu& c) { direct<mp_waiting_destruct>(c, MpWaiting(c, globals::mp_waiting_popup)); }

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
