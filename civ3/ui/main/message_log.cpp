#include "civ3/engine/window_graphics.h"
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
#include "civ3/engine/window.h"
// The interface's message log (civ3/include/civ3/ui/main_screen.h's
// MainGui): its messages and their places, the jump to them and its
// progress window.

#include "platform/timer.h"
#include "platform/cp1252.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

constexpr int32_t messages_kept = 12;

} // namespace

} // namespace civ3::ui

// (0x005540d0) A message at (x, y), unless the last one says the same: its
// text in the next slot, its place first among the places (the others
// moved down one), its colour and time; the jump starting again at the
// newest, and the interface refreshed. The last one's slot before slot 0 is
// the thirteenth, which no message is put in. The colour is RGB555's white:
// the original asks jgl's IsRGB565 (slot 0xb4), which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void civ3::MainGui::log_add(const char* text, int32_t x, int32_t y) {
	MainGui* self = this;
	const int32_t last = self->next_message - 1 < 0 ? 12 : self->next_message - 1;
	char* const previous = self->messages[last].ptr();
	for (uint32_t k = 0;; ++k) {
		const uint8_t a = (*reinterpret_cast<uint8_t*>((previous + static_cast<int32_t>(k))));
		if (a != (*reinterpret_cast<uint8_t*>(const_cast<char*>((text + static_cast<int32_t>(k)))))) break;
		if (!a) return;
	}
	for (uint32_t k = ui::messages_kept - 1; k > 0; --k) {
		self->message_x[static_cast<int32_t>(k)] = int32_t{self->message_x[static_cast<int32_t>(k - 1)]};
		self->message_y[static_cast<int32_t>(k)] = int32_t{self->message_y[static_cast<int32_t>(k - 1)]};
	}
	self->message_x[0] = x;
	const uint32_t slot = static_cast<uint32_t>(self->next_message);
	self->message_y[0] = y;
	platform::cp1252::copy_bounded(civ3::host_buffer(self->messages[static_cast<int32_t>(slot)].ptr()), civ3::host_text(text), 0x100);
	self->message_from[self->next_message] = static_cast<int32_t>(0x80007fffu);
	self->message_time[self->next_message] = platform::timer::milliseconds();
	self->next_message += 1;
	if (self->next_message >= ui::messages_kept) self->next_message = 0;
	self->jump_at = 0;
	static_cast<::civ3::Window*>(self)->refresh();
}

void civ3::MainGui::log_add_chat(const char* text, int32_t player) {
	MainGui* self = this;
	char* const to = self->messages[self->next_message].ptr();
	for (uint32_t k = 0;; ++k) {
		const uint8_t b = (*reinterpret_cast<uint8_t*>(const_cast<char*>((text + static_cast<int32_t>(k)))));
		(*reinterpret_cast<uint8_t*>((to + static_cast<int32_t>(k)))) = b;
		if (!b) break;
	}
	self->message_from[self->next_message] = player;
	self->message_time[self->next_message] = platform::timer::milliseconds();
	self->next_message += 1;
	if (self->next_message >= ui::messages_kept) self->next_message = 0;
	static_cast<::civ3::Window*>(self)->refresh();
}

// (0x005541f0) The main screen centred on the place of the message the jump
// is at, the newest again past the twelfth or a place off the map, and the
// jump on to the next.
void civ3::MainGui::log_jump() {
	MainGui* self = this;
	Map* map = &the_map();
	const auto on_map = [&] {
		const int32_t x = self->message_x[self->jump_at], y = self->message_y[self->jump_at];
		return x >= 0 && x < map->width && y >= 0 && y < map->height;
	};
	if (self->jump_at >= ui::messages_kept) self->jump_at = 0;
	if (!on_map()) self->jump_at = 0;
	if (on_map())
		the_main_screen().center_on(int32_t{self->message_x[self->jump_at]}, int32_t{self->message_y[self->jump_at]}, 0, 0, uint8_t{0});
	self->jump_at += 1;
}

// (0x00558700) Its progress window stepped (progress_window_step) where it
// shows.
void civ3::MainGui::log_progress(uint32_t step, const char* text) {
	MainGui* self = this;
	if (self->progress_open) civ3::engine::progress_window_step(&self->progress, step, text);
}

// (0x00558650) Its progress window opened (main_gui_open_progress) for
// `steps`: over the second of its `boxes` where `where` is 0, else (as all
// its callers pass 1) in the screen's middle, 200 by 24 pixels, its text
// in `font` (every caller passes none).
void civ3::MainGui::log_begin_progress(uint32_t steps, int32_t where, DrawingFont* font) {
	MainGui* self = this;
	UiRect box_storage{};
	UiRect* box = &box_storage;
	const auto at = [&](uint32_t k) { return int32_t{self->boxes[1][static_cast<int32_t>(k)]}; };
	const auto put = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
		box->left = left;
		box->top = top;
		box->right = right;
		box->bottom = bottom;
	};
	if (where == 0) {
		put(at(0), at(1), at(2) - at(0) + at(0), at(1) + 0x18);
	} else if (where == 1) {
		engine::WindowGraphics* jgl = engine::window_graphics();
		const auto height = static_cast<int32_t>(jgl->screen_height());
		const int32_t top = height / 2 - 0x18;
		const auto width = static_cast<int32_t>(jgl->screen_width());
		const int32_t left = width / 2 - 0x64;
		put(left, top, left + 0xc8, top + 0x18);
	}
	self->open_progress(static_cast<int32_t>(steps), box, font);
}

